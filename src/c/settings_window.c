#include "settings_window.h"
#include "app_context.h"
#include "scheduler.h"
#include "storage.h"
#include "comm.h"
#include "theme.h"
#include "button_map.h"
#include <pebble.h>
#include <stdio.h>

enum {
  SEC_WATCH = 0,
  SEC_PHONE = 1,
  SEC_COUNT = 2
};

enum {
  ROW_THEME = 0,
  ROW_ALARM,
  ROW_AUTO_SNOOZE,
  ROW_SNOOZE_LEN,
  ROW_PRIVACY,
  WATCH_ROW_COUNT
};

enum {
  PHONE_ROW_BUTTONS = 0,
  PHONE_ROW_MEDS,
  PHONE_ROW_VERSION,
  PHONE_ROW_COUNT
};

static Window *s_window;
static MenuLayer *s_menu;

static uint16_t get_num_sections(MenuLayer *menu, void *data) {
  (void)menu; (void)data;
  return SEC_COUNT;
}

static uint16_t get_num_rows(MenuLayer *menu, uint16_t section, void *data) {
  (void)menu; (void)data;
  return (section == SEC_WATCH) ? WATCH_ROW_COUNT : PHONE_ROW_COUNT;
}

static int16_t get_header_height(MenuLayer *menu, uint16_t section, void *data) {
  (void)menu; (void)section; (void)data;
  return PBL_IF_ROUND_ELSE(0, MENU_CELL_BASIC_HEADER_HEIGHT);
}

static void draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  (void)data;
  GRect b = layer_get_bounds(cell);
  const char *title = (section == SEC_WATCH) ? "Watch Settings" : "Phone Settings";
  graphics_context_set_fill_color(ctx, theme_bg());
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_text_color(ctx, theme_header_fg());
  int16_t x = PBL_IF_ROUND_ELSE(0, 6);
  graphics_draw_text(
    ctx, title, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
    GRect(x, -2, b.size.w - x * 2, b.size.h + 2),
    GTextOverflowModeTrailingEllipsis,
    PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft), NULL
  );
  graphics_context_set_stroke_color(ctx, theme_secondary());
  graphics_draw_line(ctx, GPoint(0, b.size.h - 1), GPoint(b.size.w, b.size.h - 1));
}

static int16_t get_cell_height(MenuLayer *menu, MenuIndex *index, void *data) {
  (void)index; (void)data;
  GRect b = layer_get_bounds(menu_layer_get_layer(menu));
  return (b.size.w >= 190) ? 48 : 42;
}

static void draw_row(GContext *ctx, const Layer *cell, MenuIndex *index, void *data) {
  (void)data;
  AppSettings *st = &app_get_state()->settings;
  GRect b = layer_get_bounds(cell);
  bool selected = menu_cell_layer_is_highlighted(cell);
  bool large = (b.size.w >= 190);
  const char *title = "";
  char sub[40];
  sub[0] = '\0';

  if (index->section == SEC_WATCH) {
    switch (index->row) {
      case ROW_THEME:
        title = "Theme";
        snprintf(sub, sizeof(sub), "%s", st->dark_mode ? "Dark" : "Light");
        break;
      case ROW_ALARM:
        title = "Alarm Type";
        snprintf(sub, sizeof(sub), "%s", st->alarm_type == ALARM_SINGLE ? "Single buzz" : "Repeating (14s)");
        break;
      case ROW_AUTO_SNOOZE:
        title = "Auto-Snooze";
        snprintf(sub, sizeof(sub), "%s", st->auto_snooze ? "On" : "Off");
        break;
      case ROW_SNOOZE_LEN:
        title = "Snooze Length";
        snprintf(sub, sizeof(sub), "%u min", (unsigned)(st->snooze_minutes ? st->snooze_minutes : DEFAULT_SNOOZE_MINS));
        break;
      case ROW_PRIVACY:
      default:
        title = "Privacy Mode";
        snprintf(sub, sizeof(sub), "%s", st->privacy_mode ? "On" : "Off");
        break;
    }
  } else {
    switch (index->row) {
      case PHONE_ROW_BUTTONS:
        title = "Alert Buttons";
        snprintf(sub, sizeof(sub), "Top:%s Mid:%s Bot:%s",
                 button_map_action_short(settings_action_for_button(st, 0)),
                 button_map_action_short(settings_action_for_button(st, 1)),
                 button_map_action_short(settings_action_for_button(st, 2)));
        break;
      case PHONE_ROW_MEDS:
        title = "Meds & People";
        snprintf(sub, sizeof(sub), "Configure in phone app");
        break;
      case PHONE_ROW_VERSION:
      default:
        title = "Version";
        snprintf(sub, sizeof(sub), "v%s", PILLPULSE_VERSION);
        break;
    }
  }

  int16_t x = PBL_IF_ROUND_ELSE(16, 6);
  int16_t w = b.size.w - x * 2;
  GTextAlignment align = PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft);
  graphics_context_set_fill_color(ctx, selected ? theme_highlight_bg() : theme_bg());
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_text_color(ctx, selected ? theme_highlight_fg() : theme_fg());
  graphics_draw_text(ctx, title,
    fonts_get_system_font(large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
    GRect(x, -3, w, large ? 28 : 22), GTextOverflowModeTrailingEllipsis, align, NULL);
  graphics_context_set_text_color(ctx, selected ? theme_highlight_fg() : theme_secondary());
  graphics_draw_text(ctx, sub,
    fonts_get_system_font(large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
    GRect(x, large ? 24 : 19, w, 22), GTextOverflowModeTrailingEllipsis, align, NULL);
}

static void apply_theme_live(void) {
  theme_apply_window(s_window);
  if (s_menu) {
    theme_apply_menu(s_menu);
    layer_mark_dirty(menu_layer_get_layer(s_menu));
  }
}

static void select_click(MenuLayer *menu, MenuIndex *index, void *data) {
  (void)data;
  if (index->section != SEC_WATCH) {
    return; /* Phone Settings rows are read-only on the watch */
  }
  AppState *state = app_get_state();
  AppSettings *st = &state->settings;

  switch (index->row) {
    case ROW_THEME:
      st->dark_mode = st->dark_mode ? 0 : 1;
      break;
    case ROW_ALARM:
      st->alarm_type = (st->alarm_type == ALARM_SINGLE) ? ALARM_REPEATING : ALARM_SINGLE;
      break;
    case ROW_AUTO_SNOOZE:
      st->auto_snooze = st->auto_snooze ? 0 : 1;
      break;
    case ROW_SNOOZE_LEN:
      st->snooze_minutes = next_snooze_minutes(st->snooze_minutes);
      break;
    case ROW_PRIVACY:
      st->privacy_mode = st->privacy_mode ? 0 : 1;
      break;
    default:
      return;
  }

  storage_save(state);
  comm_send_watch_settings(state);
  app_on_state_changed(false);
  apply_theme_live();
  menu_layer_reload_data(menu);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks) {
    .get_num_sections = get_num_sections,
    .get_num_rows = get_num_rows,
    .get_header_height = get_header_height,
    .get_cell_height = get_cell_height,
    .draw_header = draw_header,
    .draw_row = draw_row,
    .select_click = select_click
  });
  theme_apply_menu(s_menu);
  menu_layer_set_click_config_onto_window(s_menu, window);
  layer_add_child(root, menu_layer_get_layer(s_menu));
}

static void window_appear(Window *window) {
  theme_apply_window(window);
  if (s_menu) {
    theme_apply_menu(s_menu);
    menu_layer_reload_data(s_menu);
  }
}

static void window_unload(Window *window) {
  (void)window;
  if (s_menu) {
    menu_layer_destroy(s_menu);
    s_menu = NULL;
  }
  window_destroy(s_window);
  s_window = NULL;
}

void settings_window_push(void) {
  if (s_window) return;
  s_window = window_create();
  if (!s_window) return;
  theme_apply_window(s_window);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload
  });
  window_stack_push(s_window, true);
}
