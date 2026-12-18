#include "detail_window.h"
#include "app_context.h"
#include "scheduler.h"
#include "storage.h"
#include "pill_draw.h"
#include "theme.h"
#include "button_map.h"
#include <pebble.h>
#include <stdio.h>
#include <string.h>

typedef struct {
  Window *window;
  Layer *content_layer;
  ActionBarLayer *action_bar;
  GBitmap *icon_snooze;
  GBitmap *icon_skip;
  GBitmap *icon_taken;
  uint8_t med_index;
} DetailCtx;

static void format_time_short(time_t ts, char *out, size_t len) {
  if (ts <= 0) {
    snprintf(out, len, "None");
    return;
  }
  struct tm *lt = localtime(&ts);
  if (!lt) {
    snprintf(out, len, "--:--");
    return;
  }
  strftime(out, len, clock_is_24h_style() ? "%H:%M" : "%I:%M %p", lt);
}

static void detail_apply(DetailCtx *ctx, uint8_t slot) {
  AppState *state = app_get_state();
  if (ctx->med_index < state->num_meds) {
    Medication *m = &state->meds[ctx->med_index];
    switch (settings_action_for_button(&state->settings, slot)) {
      case BTN_ACTION_SKIP:
        med_mark_skipped(m, time(NULL));
        break;
      case BTN_ACTION_TAKEN:
        med_mark_taken(m, time(NULL));
        break;
      case BTN_ACTION_SNOOZE:
      default: {
        uint8_t mins = state->settings.snooze_minutes ? state->settings.snooze_minutes : DEFAULT_SNOOZE_MINS;
        med_snooze_manual(m, time(NULL), mins);
        break;
      }
    }
    storage_save_med(ctx->med_index, m);
    app_on_state_changed(true);
    vibes_short_pulse();
  }
  window_stack_remove(ctx->window, true);
}

/* Mapping is user-configurable (default: Top=Snooze, Middle=Skip, Bottom=Taken) */
static void up_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  detail_apply((DetailCtx *)context, 0);
}

static void select_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  detail_apply((DetailCtx *)context, 1);
}

static void down_click_handler(ClickRecognizerRef recognizer, void *context) {
  (void)recognizer;
  detail_apply((DetailCtx *)context, 2);
}

static void click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click_handler);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click_handler);
  (void)context;
}

static void content_update_proc(Layer *layer, GContext *ctx) {
  Window *window = layer_get_window(layer);
  DetailCtx *dctx = (DetailCtx *)window_get_user_data(window);
  if (!dctx) return;

  AppState *state = app_get_state();
  if (dctx->med_index >= state->num_meds) return;
  const Medication *med = &state->meds[dctx->med_index];

  GRect bounds = layer_get_bounds(layer);
  int16_t content_w = bounds.size.w - ACTION_BAR_WIDTH;
  bool is_large = (bounds.size.w >= 190);
  int16_t pad = PBL_IF_ROUND_ELSE(is_large ? 24 : 18, is_large ? 10 : 6);
  int16_t text_w = content_w - pad * 2;

  graphics_context_set_fill_color(ctx, theme_bg());
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);

  /* Pill icon */
  int16_t icon_sz = is_large ? 40 : 30;
  int16_t y = is_large ? PBL_IF_ROUND_ELSE(20, 12) : PBL_IF_ROUND_ELSE(12, 8);
  pill_draw_icon(ctx, GRect((content_w - icon_sz) / 2, y, icon_sz, icon_sz), med->shape, med->color, false);
  y += icon_sz + 4;

  /* Name */
  char name_buf[32];
  format_med_display_name(state, med, name_buf, sizeof(name_buf));
  graphics_context_set_text_color(ctx, theme_fg());
  graphics_draw_text(
    ctx,
    name_buf,
    fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
    GRect(pad, y, text_w, is_large ? 32 : 24),
    GTextOverflowModeTrailingEllipsis,
    GTextAlignmentCenter,
    NULL
  );
  y += is_large ? 32 : 24;

  /* Optional taker line (ONLY when multi-user & not privacy mode) */
  if (should_show_taker_name(state)) {
    const char *taker = state_get_taker_name(state, med->taker_id);
    if (taker && taker[0] != '\0') {
      graphics_context_set_text_color(ctx, theme_fg());
      graphics_draw_text(
        ctx,
        taker,
        fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
        GRect(pad, y, text_w, 18),
        GTextOverflowModeTrailingEllipsis,
        GTextAlignmentCenter,
        NULL
      );
      y += 18;
    }
  }

  /* Schedule summary */
  char sched_buf[48];
  if (med->schedule_type == SCHED_INTERVAL) {
    unsigned hrs = med->interval_minutes / 60;
    unsigned mins = med->interval_minutes % 60;
    if (mins == 0) {
      snprintf(sched_buf, sizeof(sched_buf), "Every %uh", hrs);
    } else {
      snprintf(sched_buf, sizeof(sched_buf), "Every %uh %um", hrs, mins);
    }
  } else {
    snprintf(sched_buf, sizeof(sched_buf), "Daily (%u/day)", (unsigned)med->num_times);
  }

  char next_str[16];
  time_t next_due = calc_next_due_time(med, time(NULL));
  format_time_short(next_due, next_str, sizeof(next_str));

  char taken_str[16];
  format_time_short((time_t)med->last_taken, taken_str, sizeof(taken_str));

  char info_buf[96];
  snprintf(info_buf, sizeof(info_buf), "%s\nNext: %s\nLast: %s", sched_buf, next_str, taken_str);

  graphics_context_set_text_color(ctx, theme_secondary());
  graphics_draw_text(
    ctx,
    info_buf,
    fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
    GRect(pad, y + 4, text_w, is_large ? 76 : 56),
    GTextOverflowModeWordWrap,
    GTextAlignmentCenter,
    NULL
  );

  /* Button hint, sized & positioned cleanly for rectangular and round displays */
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
  int16_t hint_y = bounds.size.h - PBL_IF_ROUND_ELSE(is_large ? 44 : 36, is_large ? 24 : 20);
  int16_t hint_w = content_w - hint_x - PBL_IF_ROUND_ELSE(4, 2);
  graphics_context_set_text_color(ctx, theme_secondary());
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
  DetailCtx *ctx = (DetailCtx *)window_get_user_data(window);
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
}

static void window_unload(Window *window) {
  DetailCtx *ctx = (DetailCtx *)window_get_user_data(window);
  if (ctx) {
    if (ctx->action_bar) action_bar_layer_destroy(ctx->action_bar);
    if (ctx->icon_snooze) gbitmap_destroy(ctx->icon_snooze);
    if (ctx->icon_skip) gbitmap_destroy(ctx->icon_skip);
    if (ctx->icon_taken) gbitmap_destroy(ctx->icon_taken);
    if (ctx->content_layer) layer_destroy(ctx->content_layer);
    free(ctx);
  }
  window_destroy(window);
}

void detail_window_push(uint8_t med_index) {
  DetailCtx *ctx = calloc(1, sizeof(DetailCtx));
  if (!ctx) return;
  ctx->med_index = med_index;
  ctx->window = window_create();
  if (!ctx->window) {
    free(ctx);
    return;
  }
  window_set_user_data(ctx->window, ctx);
  theme_apply_window(ctx->window);
  window_set_window_handlers(ctx->window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload
  });
  window_stack_push(ctx->window, true);
}
