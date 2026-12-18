#include "alert_window.h"
#include "app_context.h"
#include "scheduler.h"
#include "storage.h"
#include "wakeup_mgr.h"
#include "pill_draw.h"
#include "theme.h"
#include "button_map.h"
#include <pebble.h>
#include <stdio.h>
#include <string.h>

/* Repeating alarm: 7 bursts every 2000ms (~14 seconds total) */
#define ALARM_BURST_INTERVAL_MS 2000
#define ALARM_TOTAL_BURSTS 7
/* Auto-snooze / miss timeout: 18 seconds (14s alarm + 4s grace) */
#define ALERT_TIMEOUT_MS 18000

static const uint32_t s_alarm_segments[] = { 300, 150, 300, 150, 300 };
static const VibePattern s_alarm_pattern = {
  .durations = s_alarm_segments,
  .num_segments = ARRAY_LENGTH(s_alarm_segments)
};

typedef struct {
  Window *window;
  Layer *content_layer;
  ActionBarLayer *action_bar;
  GBitmap *icon_snooze;
  GBitmap *icon_skip;
  GBitmap *icon_taken;
  AppTimer *vibe_timer;
  AppTimer *timeout_timer;
  uint8_t med_index;
  bool is_test;
  bool from_wakeup;
  bool chain_on_close;
  uint8_t bursts_remaining;
  bool handled;
  char status_msg[32];
  Medication test_med;
} AlertCtx;

static AlertCtx *s_ctx = NULL;
/* Bitmask of med indices whose alert was shown during the current alert session.
   Used so chaining never re-opens a dose that was already shown (e.g. an expired
   snooze older than the fresh window), without persisting anything. */
static uint16_t s_shown_mask = 0;

static void start_alarm_and_timeout(AlertCtx *ctx);

static void stop_all_timers_and_vibes(AlertCtx *ctx) {
  if (!ctx) return;
  if (ctx->vibe_timer) {
    app_timer_cancel(ctx->vibe_timer);
    ctx->vibe_timer = NULL;
  }
  if (ctx->timeout_timer) {
    app_timer_cancel(ctx->timeout_timer);
    ctx->timeout_timer = NULL;
  }
  vibes_cancel();
}

static const Medication *get_alert_med(const AlertCtx *ctx) {
  if (!ctx) return NULL;
  if (ctx->is_test) {
    return &ctx->test_med;
  }
  AppState *state = app_get_state();
  if (ctx->med_index < state->num_meds) {
    return &state->meds[ctx->med_index];
  }
  return NULL;
}

static void close_alert(AlertCtx *ctx, bool allow_chain) {
  if (!ctx) return;
  stop_all_timers_and_vibes(ctx);

  /* Chain directly into any remaining co-scheduled due medication */
  if (allow_chain && !ctx->is_test) {
    int next_idx = find_due_med_index(app_get_state(), time(NULL), 0);
    if (next_idx >= 0 && next_idx != (int)ctx->med_index &&
        !(s_shown_mask & (uint16_t)(1U << next_idx))) {
      ctx->med_index = (uint8_t)next_idx;
      ctx->handled = false;
      ctx->chain_on_close = true;
      ctx->status_msg[0] = '\0';
      if (ctx->content_layer) {
        layer_mark_dirty(ctx->content_layer);
      }
      start_alarm_and_timeout(ctx);
      return;
    }
  }

  if (ctx->from_wakeup && app_was_launched_by_wakeup()) {
    window_stack_pop_all(true);
  } else {
    window_stack_remove(ctx->window, true);
  }
}

static void finish_after_toast(void *data) {
  AlertCtx *ctx = (AlertCtx *)data;
  if (!ctx) return;
  ctx->timeout_timer = NULL;
  close_alert(ctx, ctx->chain_on_close);
}

static void show_feedback_and_close(AlertCtx *ctx, const char *msg, bool chain_next) {
  if (!ctx || ctx->handled) return;
  ctx->handled = true;
  ctx->chain_on_close = chain_next;
  stop_all_timers_and_vibes(ctx);
  snprintf(ctx->status_msg, sizeof(ctx->status_msg), "%s", msg);
  if (ctx->content_layer) {
    layer_mark_dirty(ctx->content_layer);
  }
  /* Brief 650ms confirmation before closing */
  ctx->timeout_timer = app_timer_register(650, finish_after_toast, ctx);
}

static void alert_do_snooze(AlertCtx *ctx) {
  AppState *state = app_get_state();
  uint8_t mins = state->settings.snooze_minutes ? state->settings.snooze_minutes : DEFAULT_SNOOZE_MINS;
  if (!ctx->is_test && ctx->med_index < state->num_meds) {
    med_snooze_manual(&state->meds[ctx->med_index], time(NULL), mins);
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    app_on_state_changed(true);
  }
  char buf[32];
  snprintf(buf, sizeof(buf), "Snoozed %um", (unsigned)mins);
  show_feedback_and_close(ctx, buf, true);
}

static void alert_do_skip(AlertCtx *ctx) {
  AppState *state = app_get_state();
  if (!ctx->is_test && ctx->med_index < state->num_meds) {
    med_mark_skipped(&state->meds[ctx->med_index], time(NULL));
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    app_on_state_changed(true);
  }
  show_feedback_and_close(ctx, "Skipped", true);
}

static void alert_do_taken(AlertCtx *ctx) {
  AppState *state = app_get_state();
  if (!ctx->is_test && ctx->med_index < state->num_meds) {
    med_mark_taken(&state->meds[ctx->med_index], time(NULL));
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    app_on_state_changed(true);
  }
  show_feedback_and_close(ctx, "Taken!", true);
}

/* Dispatch according to the user-configured mapping (default: UP=Snooze, SELECT=Skip, DOWN=Taken) */
static void alert_dispatch(AlertCtx *ctx, uint8_t slot) {
  if (!ctx || ctx->handled) return;
  switch (settings_action_for_button(&app_get_state()->settings, slot)) {
    case BTN_ACTION_SKIP:  alert_do_skip(ctx); break;
    case BTN_ACTION_TAKEN: alert_do_taken(ctx); break;
    case BTN_ACTION_SNOOZE:
    default:               alert_do_snooze(ctx); break;
  }
}

static void up_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  alert_dispatch((AlertCtx *)context, 0);
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  alert_dispatch((AlertCtx *)context, 1);
}

static void down_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  alert_dispatch((AlertCtx *)context, 2);
}

static void back_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  AlertCtx *ctx = (AlertCtx *)context;
  if (!ctx) return;
  if (ctx->handled) {
    close_alert(ctx, false);
    return;
  }
  stop_all_timers_and_vibes(ctx);

  AppState *state = app_get_state();
  if (!ctx->is_test && ctx->med_index < state->num_meds) {
    bool did_snooze = med_auto_snooze(&state->meds[ctx->med_index], time(NULL), &state->settings);
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    app_on_state_changed(true);
    if (did_snooze) {
      uint8_t mins = state->settings.snooze_minutes ? state->settings.snooze_minutes : DEFAULT_SNOOZE_MINS;
      char buf[32];
      snprintf(buf, sizeof(buf), "Snoozed %um", (unsigned)mins);
      show_feedback_and_close(ctx, buf, false);
      return;
    }
    /* Auto-Snooze OFF or capped: mark this dose as alerted & dismissed so it is not
       re-alerted; co-scheduled meds that have not alerted yet still fire. */
    med_mark_alert_dismissed(&state->meds[ctx->med_index], time(NULL));
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    wakeup_mgr_reschedule(state);
    ctx->handled = true;
  }
  close_alert(ctx, false);
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click_handler);
  window_single_click_subscribe(BUTTON_ID_BACK, back_click_handler);
  (void)context;
}

static void vibe_timer_callback(void *data) {
  AlertCtx *ctx = (AlertCtx *)data;
  if (!ctx || ctx->handled) return;
  ctx->vibe_timer = NULL;

  if (ctx->bursts_remaining > 0) {
    vibes_enqueue_custom_pattern(s_alarm_pattern);
    ctx->bursts_remaining--;
    if (ctx->bursts_remaining > 0) {
      ctx->vibe_timer = app_timer_register(ALARM_BURST_INTERVAL_MS, vibe_timer_callback, ctx);
    }
  }
}

static void timeout_timer_callback(void *data) {
  AlertCtx *ctx = (AlertCtx *)data;
  if (!ctx || ctx->handled) return;
  ctx->timeout_timer = NULL;
  stop_all_timers_and_vibes(ctx);

  AppState *state = app_get_state();
  uint8_t mins = state->settings.snooze_minutes ? state->settings.snooze_minutes : DEFAULT_SNOOZE_MINS;
  if (!ctx->is_test && ctx->med_index < state->num_meds) {
    bool did_snooze = med_auto_snooze(&state->meds[ctx->med_index], time(NULL), &state->settings);
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    app_on_state_changed(true);
    if (did_snooze) {
      char buf[32];
      snprintf(buf, sizeof(buf), "Auto-snooze %um", (unsigned)mins);
      show_feedback_and_close(ctx, buf, true);
      return;
    }
    /* Timed out with Auto-Snooze OFF or capped: mark as alerted & dismissed so the
       dose is not re-clamped into now + 60s and re-alerted. */
    med_mark_alert_dismissed(&state->meds[ctx->med_index], time(NULL));
    storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
    app_on_state_changed(true);
    ctx->handled = true;
  } else if (ctx->is_test && state->settings.auto_snooze) {
    char buf[32];
    snprintf(buf, sizeof(buf), "Auto-snooze %um", (unsigned)mins);
    show_feedback_and_close(ctx, buf, false);
    return;
  }

  close_alert(ctx, true);
}

static void start_alarm_and_timeout(AlertCtx *ctx) {
  if (!ctx) return;
  if (!ctx->is_test && ctx->med_index < MAX_MEDS) {
    s_shown_mask |= (uint16_t)(1U << ctx->med_index);
    AppState *st = app_get_state();
    if (ctx->med_index < st->num_meds) {
      uint8_t before = st->meds[ctx->med_index].auto_snooze_count;
      med_begin_alert(&st->meds[ctx->med_index], time(NULL));
      if (st->meds[ctx->med_index].auto_snooze_count != before) {
        storage_save_med(ctx->med_index, &st->meds[ctx->med_index]);
      }
    }
  }
  light_enable_interaction();

  AppState *state = app_get_state();
  if (state->settings.alarm_type == ALARM_SINGLE) {
    vibes_double_pulse();
  } else {
    ctx->bursts_remaining = ALARM_TOTAL_BURSTS;
    vibe_timer_callback(ctx);
  }

  ctx->timeout_timer = app_timer_register(ALERT_TIMEOUT_MS, timeout_timer_callback, ctx);
}

static void content_update_proc(Layer *layer, GContext *ctx) {
  if (!s_ctx) return;
  GRect bounds = layer_get_bounds(layer);
  int16_t content_w = bounds.size.w - ACTION_BAR_WIDTH;
  if (content_w < 80) content_w = bounds.size.w;

  AppState *state = app_get_state();
  const Medication *med = get_alert_med(s_ctx);
  bool is_large = (bounds.size.w >= 190);
  int16_t x_pad = PBL_IF_ROUND_ELSE(is_large ? 24 : 18, is_large ? 10 : 6);
  int16_t text_w = content_w - (x_pad * 2);

  /* Background (themed) */
  bool dark = theme_is_dark();
  graphics_context_set_fill_color(ctx, theme_bg());
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
#ifdef PBL_COLOR
  GColor banner_bg = s_ctx->handled ? GColorIslamicGreen :
                     (s_ctx->is_test ? GColorCobaltBlue : GColorDarkCandyAppleRed);
#else
  /* B&W: dark theme uses a white banner with black text; light theme inverse */
  GColor banner_bg = dark ? GColorWhite : GColorBlack;
#endif
  (void)dark;

  /* Top banner */
  int16_t banner_h = is_large ? 30 : 24;
  graphics_context_set_fill_color(ctx, banner_bg);
  graphics_fill_rect(ctx, GRect(0, 0, content_w, banner_h), 0, GCornerNone);

  const char *banner_text = s_ctx->handled ? s_ctx->status_msg :
                            (s_ctx->is_test ? "TEST ALERT" :
                            (med && med->snooze_until > 0 ? "SNOOZED" : "DOSE DUE"));
#ifdef PBL_COLOR
  graphics_context_set_text_color(ctx, GColorWhite);
#else
  graphics_context_set_text_color(ctx, dark ? GColorBlack : GColorWhite);
#endif
  graphics_draw_text(
    ctx,
    banner_text,
    fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_18_BOLD : FONT_KEY_GOTHIC_14_BOLD),
    GRect(x_pad, is_large ? 3 : 2, text_w, banner_h),
    GTextOverflowModeTrailingEllipsis,
    GTextAlignmentCenter,
    NULL
  );

  /* Drawn Pill Icon */
  int16_t icon_size = is_large ? 52 : PBL_IF_ROUND_ELSE(34, 38);
  int16_t icon_y = banner_h + (is_large ? 14 : PBL_IF_ROUND_ELSE(6, 8));
  GRect icon_rect = GRect((content_w - icon_size) / 2, icon_y, icon_size, icon_size);
  if (med) {
    pill_draw_icon(ctx, icon_rect, med->shape, med->color, false);
  }

  /* Medication name (respects Privacy Mode) */
  char name_buf[32];
  format_med_display_name(state, med, name_buf, sizeof(name_buf));
  int16_t name_y = icon_y + icon_size + (is_large ? 8 : 4);
  int16_t name_h = is_large ? 56 : PBL_IF_ROUND_ELSE(38, 44);

  graphics_context_set_text_color(ctx, theme_fg());
  graphics_draw_text(
    ctx,
    name_buf,
    fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
    GRect(x_pad, name_y, text_w, name_h),
    GTextOverflowModeWordWrap,
    GTextAlignmentCenter,
    NULL
  );

  /* Subtitle: time + optional taker name (ONLY when multi-user & not privacy mode) */
  char sub_buf[48];
  time_t now = time(NULL);
  struct tm *lt = localtime(&now);
  char time_str[16];
  if (lt) {
    strftime(time_str, sizeof(time_str), clock_is_24h_style() ? "%H:%M" : "%I:%M %p", lt);
  } else {
    snprintf(time_str, sizeof(time_str), "Now");
  }

  if (med && should_show_taker_name(state)) {
    const char *taker = state_get_taker_name(state, med->taker_id);
    if (taker && taker[0] != '\0') {
      snprintf(sub_buf, sizeof(sub_buf), "%s - %s", taker, time_str);
    } else {
      snprintf(sub_buf, sizeof(sub_buf), "%s", time_str);
    }
  } else {
    snprintf(sub_buf, sizeof(sub_buf), "%s", time_str);
  }

  int16_t sub_y = name_y + (is_large ? 50 : PBL_IF_ROUND_ELSE(34, 38));
  graphics_context_set_text_color(ctx, theme_secondary());
  graphics_draw_text(
    ctx,
    sub_buf,
    fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
    GRect(x_pad, sub_y, text_w, 22),
    GTextOverflowModeTrailingEllipsis,
    GTextAlignmentCenter,
    NULL
  );

  /* Bottom button legend, sized & positioned for rectangular and round displays */
  char hint_buf[48];
  const AppSettings *hs = &state->settings;
  const char *a0 = button_map_action_short(settings_action_for_button(hs, 0));
  const char *a1 = button_map_action_short(settings_action_for_button(hs, 1));
  const char *a2 = button_map_action_short(settings_action_for_button(hs, 2));
  if (is_large) {
    snprintf(hint_buf, sizeof(hint_buf), "Top:%s Mid:%s Bot:%s", a0, a1, a2);
  } else {
    snprintf(hint_buf, sizeof(hint_buf), "U:%s M:%s D:%s", a0, a1, a2);
  }

  int16_t hint_x = PBL_IF_ROUND_ELSE(is_large ? 34 : 22, 2);
  int16_t hint_y = bounds.size.h - PBL_IF_ROUND_ELSE(is_large ? 44 : 36, is_large ? 26 : 20);
  int16_t hint_w = content_w - hint_x - PBL_IF_ROUND_ELSE(4, 2);
  graphics_draw_text(
    ctx,
    hint_buf,
    fonts_get_system_font(FONT_KEY_GOTHIC_14),
    GRect(hint_x, hint_y, hint_w, 18),
    GTextOverflowModeTrailingEllipsis,
    GTextAlignmentCenter,
    NULL
  );
}

static void window_load(Window *window) {
  AlertCtx *ctx = (AlertCtx *)window_get_user_data(window);
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  ctx->content_layer = layer_create(bounds);
  layer_set_update_proc(ctx->content_layer, content_update_proc);
  layer_add_child(root, ctx->content_layer);

  const AppSettings *bs = &app_get_state()->settings;
  ctx->icon_snooze = button_map_icon_for_action(settings_action_for_button(bs, 0)); /* UP icon */
  ctx->icon_skip = button_map_icon_for_action(settings_action_for_button(bs, 1));   /* SELECT icon */
  ctx->icon_taken = button_map_icon_for_action(settings_action_for_button(bs, 2));  /* DOWN icon */

  ctx->action_bar = action_bar_layer_create();
  action_bar_layer_add_to_window(ctx->action_bar, window);
  action_bar_layer_set_context(ctx->action_bar, ctx);
  action_bar_layer_set_click_config_provider(ctx->action_bar, click_config_provider);
  action_bar_layer_set_background_color(ctx->action_bar, theme_action_bar_bg());
  action_bar_layer_set_icon(ctx->action_bar, BUTTON_ID_UP, ctx->icon_snooze);
  action_bar_layer_set_icon(ctx->action_bar, BUTTON_ID_SELECT, ctx->icon_skip);
  action_bar_layer_set_icon(ctx->action_bar, BUTTON_ID_DOWN, ctx->icon_taken);

  start_alarm_and_timeout(ctx);
}

static void window_unload(Window *window) {
  AlertCtx *ctx = (AlertCtx *)window_get_user_data(window);
  if (ctx) {
    stop_all_timers_and_vibes(ctx);
    /* Safety net: never exit a real wakeup alert with wakeups unscheduled */
    if (!ctx->is_test && !ctx->handled) {
      AppState *state = app_get_state();
      uint8_t cap = state->settings.max_auto_snooze ? state->settings.max_auto_snooze : DEFAULT_MAX_AUTO_SNOOZE;
      /* Only treat as dismissed when it would not auto-snooze (OFF or capped) */
      if (ctx->med_index < state->num_meds &&
          (!state->settings.auto_snooze || state->meds[ctx->med_index].auto_snooze_count >= cap)) {
        med_mark_alert_dismissed(&state->meds[ctx->med_index], time(NULL));
        storage_save_med(ctx->med_index, &state->meds[ctx->med_index]);
      }
      wakeup_mgr_reschedule(state);
    }
    if (s_ctx == ctx) s_shown_mask = 0;
    if (ctx->action_bar) action_bar_layer_destroy(ctx->action_bar);
    if (ctx->icon_snooze) gbitmap_destroy(ctx->icon_snooze);
    if (ctx->icon_skip) gbitmap_destroy(ctx->icon_skip);
    if (ctx->icon_taken) gbitmap_destroy(ctx->icon_taken);
    if (ctx->content_layer) layer_destroy(ctx->content_layer);
    if (s_ctx == ctx) s_ctx = NULL;
    free(ctx);
  }
  window_destroy(window);
}

static void push_alert_internal(uint8_t med_index, bool is_test, bool from_wakeup) {
  if (s_ctx) {
    /* Already showing an alert */
    return;
  }
  AlertCtx *ctx = calloc(1, sizeof(AlertCtx));
  if (!ctx) return;

  ctx->med_index = med_index;
  ctx->is_test = is_test;
  ctx->from_wakeup = from_wakeup;
  ctx->chain_on_close = true;

  if (is_test) {
    ctx->test_med.id = 99;
    ctx->test_med.active = 1;
    snprintf(ctx->test_med.name, MED_NAME_LEN, "Vitamin D");
    ctx->test_med.taker_id = 0;
    ctx->test_med.shape = SHAPE_OBLONG;
    ctx->test_med.color = PILL_COLOR_TEAL;
  }

  ctx->window = window_create();
  if (!ctx->window) {
    free(ctx);
    return;
  }
  s_ctx = ctx;
  window_set_user_data(ctx->window, ctx);
  theme_apply_window(ctx->window);
  window_set_window_handlers(ctx->window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload
  });
  window_stack_push(ctx->window, true);
}

void alert_window_push(uint8_t med_index, bool from_wakeup) {
  push_alert_internal(med_index, false, from_wakeup);
}

void alert_window_push_test(void) {
  push_alert_internal(0, true, false);
}
