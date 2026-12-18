#include "theme.h"
#include "app_context.h"

bool theme_is_dark(void) {
  return app_get_state()->settings.dark_mode != 0;
}

GColor theme_bg(void) {
  return theme_is_dark() ? GColorBlack : GColorWhite;
}

GColor theme_fg(void) {
  return theme_is_dark() ? GColorWhite : GColorBlack;
}

GColor theme_secondary(void) {
  if (!theme_is_dark()) {
#ifdef PBL_COLOR
    return GColorDarkGray;
#else
    return GColorBlack;
#endif
  }
#ifdef PBL_COLOR
  return GColorLightGray;
#else
  return GColorWhite;
#endif
}

GColor theme_overdue(void) {
#ifdef PBL_COLOR
  return theme_is_dark() ? GColorRed : GColorDarkCandyAppleRed;
#else
  return theme_fg();
#endif
}

GColor theme_highlight_bg(void) {
#ifdef PBL_COLOR
  return theme_is_dark() ? GColorCobaltBlue : GColorCobaltBlue;
#else
  return theme_is_dark() ? GColorWhite : GColorBlack;
#endif
}

GColor theme_highlight_fg(void) {
#ifdef PBL_COLOR
  return GColorWhite;
#else
  return theme_is_dark() ? GColorBlack : GColorWhite;
#endif
}

GColor theme_header_fg(void) {
#ifdef PBL_COLOR
  return theme_is_dark() ? GColorVividCerulean : GColorCobaltBlue;
#else
  return theme_fg();
#endif
}

GColor theme_action_bar_bg(void) {
  /* ActionBarLayer icon bitmaps are 1-bit: Pebble draws white ("set") pixels
     as white and black pixels as transparent... on color platforms the icon is
     drawn with its own palette. A dark bar keeps white icon glyphs visible in
     both themes. */
  return GColorBlack;
}

void theme_apply_window(Window *window) {
  if (window) window_set_background_color(window, theme_bg());
}

void theme_apply_menu(MenuLayer *menu) {
  if (!menu) return;
  menu_layer_set_normal_colors(menu, theme_bg(), theme_fg());
  menu_layer_set_highlight_colors(menu, theme_highlight_bg(), theme_highlight_fg());
}
