#pragma once

#include <pebble.h>

/* Theme follows AppSettings.dark_mode (default 1 = Dark). */
bool theme_is_dark(void);

GColor theme_bg(void);            /* window / cell background */
GColor theme_fg(void);            /* primary text */
GColor theme_secondary(void);     /* secondary text */
GColor theme_overdue(void);       /* overdue emphasis */
GColor theme_highlight_bg(void);  /* selected menu row background */
GColor theme_highlight_fg(void);  /* selected menu row text */
GColor theme_header_fg(void);     /* section header text */
GColor theme_action_bar_bg(void); /* action bar background */

/* Apply theme to a window (background) */
void theme_apply_window(Window *window);
/* Apply menu background + highlight colors for the current theme */
void theme_apply_menu(MenuLayer *menu);
