#pragma once

#include <pebble.h>
#include "model.h"

GColor pill_get_gcolor(uint8_t color_idx);
/* on_highlight: icon sits on a highlighted (selected) menu row.
   Outline/contrast adapt to the current theme background. */
void pill_draw_icon(GContext *ctx, GRect bounds, uint8_t shape, uint8_t color_idx, bool on_highlight);
