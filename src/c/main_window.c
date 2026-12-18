#include "main_window.h"
#include "app_context.h"
#include "scheduler.h"
#include "pill_draw.h"
#include "alert_window.h"
#include "detail_window.h"
#include "theme.h"
#include "settings_window.h"
#include <pebble.h>
#include <stdio.h>
#include <string.h>

static Window *s_window = NULL;
static MenuLayer *s_menu_layer = NULL;
static uint8_t s_sorted_indices[MAX_MEDS];
static time_t s_sorted_dues[MAX_MEDS];
static size_t s_sorted_count = 0;

static void refresh_sorted_list(void) {
  AppState *state = app_get_state();
  s_sorted_count = get_sorted_med_indices(state, time(NULL), s_sorted_indices, s_sorted_dues);
}

static uint16_t get_num_sections_callback(MenuLayer *menu_layer, void *data) {
  (void)menu_layer;
  (void)data;
  return 2;
}

static uint16_t get_num_rows_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  (void)menu_layer;
  (void)data;
  if (section_index == 0) {
    return (s_sorted_count > 0) ? (uint16_t)s_sorted_count : 1;
  }
  return 2; /* Test Alert + Settings */
}

static int16_t get_header_height_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  (void)menu_layer;
  (void)section_index;
  (void)data;
  return PBL_IF_ROUND_ELSE(0, MENU_CELL_BASIC_HEADER_HEIGHT);
}

static int16_t get_cell_height_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  (void)data;
  GRect bounds = layer_get_bounds(menu_layer_get_layer(menu_layer));
  bool is_large = (bounds.size.w >= 190);
  if (cell_index->section == 0 && s_sorted_count > 0) {
    AppState *state = app_get_state();
    if (should_show_taker_name(state)) {
      return is_large ? 64 : 54;
    }
    return is_large ? 54 : 46;
  }
  return is_large ? 48 : 42;
}

static void draw_header_callback(GContext *ctx, const Layer *cell_layer, uint16_t section_index, void *data) {
  (void)data;
  GRect bounds = layer_get_bounds(cell_layer);
  const char *title = (section_index == 0) ? "Upcoming Doses" : "Tools & Settings";
  graphics_context_set_fill_color(ctx, theme_bg());
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  graphics_context_set_text_color(ctx, theme_header_fg());
  int16_t x = PBL_IF_ROUND_ELSE(0, 6);
  graphics_draw_text(
    ctx, title, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
    GRect(x, -2, bounds.size.w - x * 2, bounds.size.h + 2),
    GTextOverflowModeTrailingEllipsis,
    PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft), NULL
  );
  graphics_context_set_stroke_color(ctx, theme_secondary());
  graphics_draw_line(ctx, GPoint(0, bounds.size.h - 1), GPoint(bounds.size.w, bounds.size.h - 1));
}

/* Themed replacement for menu_cell_basic_draw (title + subtitle). */
static void draw_basic_themed(GContext *ctx, const Layer *cell_layer, const char *title, const char *subtitle) {
  GRect bounds = layer_get_bounds(cell_layer);
  bool selected = menu_cell_layer_is_highlighted(cell_layer);
  bool is_large = (bounds.size.w >= 190);
  int16_t x = PBL_IF_ROUND_ELSE(14, 6);
  int16_t w = bounds.size.w - x * 2;
  graphics_context_set_fill_color(ctx, selected ? theme_highlight_bg() : theme_bg());
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  graphics_context_set_text_color(ctx, selected ? theme_highlight_fg() : theme_fg());
  graphics_draw_text(ctx, title,
    fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
    GRect(x, -2, w, is_large ? 28 : 22),
    GTextOverflowModeTrailingEllipsis, PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft), NULL);
  if (subtitle) {
    GColor sub = selected ? theme_highlight_fg() : theme_secondary();
    graphics_context_set_text_color(ctx, sub);
    graphics_draw_text(ctx, subtitle,
      fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
      GRect(x, is_large ? 25 : 20, w, 22),
      GTextOverflowModeTrailingEllipsis, PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft), NULL);
  }
}

static void draw_row_callback(GContext *ctx, const Layer *cell_layer, MenuIndex *cell_index, void *data) {
  (void)data;
  AppState *state = app_get_state();
  GRect bounds = layer_get_bounds(cell_layer);
  bool selected = menu_cell_layer_is_highlighted(cell_layer);
  bool is_large = (bounds.size.w >= 190);

  if (cell_index->section == 0) {
    if (s_sorted_count == 0) {
      draw_basic_themed(ctx, cell_layer, "No meds yet", "Open Settings in phone app");
      return;
    }

    uint8_t idx = s_sorted_indices[cell_index->row];
    const Medication *med = &state->meds[idx];
    time_t due = s_sorted_dues[cell_index->row];
    time_t now = time(NULL);

    /* Custom row with drawn colorful pill icon on the left */
    int16_t icon_sz = is_large ? 30 : 24;
    int16_t left_pad = PBL_IF_ROUND_ELSE(22, is_large ? 8 : 6);
    int16_t icon_y = (bounds.size.h - icon_sz) / 2;
    GRect icon_rect = GRect(left_pad, icon_y, icon_sz, icon_sz);
    graphics_context_set_fill_color(ctx, selected ? theme_highlight_bg() : theme_bg());
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);
    pill_draw_icon(ctx, icon_rect, med->shape, med->color, selected);

    int16_t text_x = left_pad + icon_sz + (is_large ? 8 : 5);
    int16_t text_w = bounds.size.w - text_x - PBL_IF_ROUND_ELSE(22, 6);

    char title_buf[32];
    format_med_display_name(state, med, title_buf, sizeof(title_buf));

    char sub_buf[48];
    format_due_label(med, due, now, clock_is_24h_style(), sub_buf, sizeof(sub_buf));

    graphics_context_set_text_color(ctx, selected ? theme_highlight_fg() : theme_fg());
    graphics_draw_text(
      ctx,
      title_buf,
      fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
      GRect(text_x, is_large ? 2 : 1, text_w, is_large ? 28 : 22),
      GTextOverflowModeTrailingEllipsis,
      GTextAlignmentLeft,
      NULL
    );

    bool overdue = (due > 0 && due <= now);
    GColor sub_color = selected ? theme_highlight_fg() : (overdue ? theme_overdue() : theme_secondary());
    graphics_context_set_text_color(ctx, sub_color);

    if (should_show_taker_name(state)) {
      const char *taker = state_get_taker_name(state, med->taker_id);
      char line2[64];
      if (taker && taker[0] != '\0') {
        snprintf(line2, sizeof(line2), "%s | %s", sub_buf, taker);
      } else {
        snprintf(line2, sizeof(line2), "%s", sub_buf);
      }
      graphics_draw_text(
        ctx,
        line2,
        fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
        GRect(text_x, is_large ? 30 : 24, text_w, 24),
        GTextOverflowModeTrailingEllipsis,
        GTextAlignmentLeft,
        NULL
      );
    } else {
      graphics_draw_text(
        ctx,
        sub_buf,
        fonts_get_system_font(is_large ? FONT_KEY_GOTHIC_18 : FONT_KEY_GOTHIC_14),
        GRect(text_x, is_large ? 28 : 22, text_w, 22),
        GTextOverflowModeTrailingEllipsis,
        GTextAlignmentLeft,
        NULL
      );
    }
    return;
  }

  /* Section 1: Tools & Settings */
  if (cell_index->row == 0) {
    draw_basic_themed(ctx, cell_layer, "Test Alert", "Try alarm & buttons");
  } else {
    const char *cfg_sub = state->settings.privacy_mode ? "Alarm, theme & privacy (On)" : "Alarm, theme & privacy";
    draw_basic_themed(
      ctx,
      cell_layer,
      state->settings.privacy_mode ? "Settings (Privacy)" : "Settings",
      cfg_sub
    );
  }
}

static void select_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  (void)menu_layer;
  (void)data;
  if (cell_index->section == 0) {
    if (s_sorted_count > 0 && cell_index->row < s_sorted_count) {
      detail_window_push(s_sorted_indices[cell_index->row]);
    }
    return;
  }
  if (cell_index->row == 0) {
    alert_window_push_test();
  } else if (cell_index->row == 1) {
    settings_window_push();
  }
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  refresh_sorted_list();

  s_menu_layer = menu_layer_create(bounds);
  menu_layer_set_callbacks(s_menu_layer, NULL, (MenuLayerCallbacks) {
    .get_num_sections = get_num_sections_callback,
    .get_num_rows = get_num_rows_callback,
    .get_header_height = get_header_height_callback,
    .get_cell_height = get_cell_height_callback,
    .draw_header = draw_header_callback,
    .draw_row = draw_row_callback,
    .select_click = select_callback
  });

  theme_apply_menu(s_menu_layer);

  menu_layer_set_click_config_onto_window(s_menu_layer, window);
  layer_add_child(root, menu_layer_get_layer(s_menu_layer));
}

static void window_appear(Window *window) {
  theme_apply_window(window);
  if (s_menu_layer) {
    theme_apply_menu(s_menu_layer);
    layer_mark_dirty(menu_layer_get_layer(s_menu_layer));
  }
  main_window_reload();
}

static void window_unload(Window *window) {
  if (s_menu_layer) {
    menu_layer_destroy(s_menu_layer);
    s_menu_layer = NULL;
  }
  window_destroy(window);
  s_window = NULL;
}

void main_window_push(void) {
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

void main_window_reload(void) {
  if (!s_menu_layer) return;
  theme_apply_window(s_window);
  theme_apply_menu(s_menu_layer);
  refresh_sorted_list();
  menu_layer_reload_data(s_menu_layer);
}
