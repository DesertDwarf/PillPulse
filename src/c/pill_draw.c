#include "pill_draw.h"
#include "theme.h"

GColor pill_get_gcolor(uint8_t color_idx) {
#ifdef PBL_COLOR
  switch (color_idx) {
    case PILL_COLOR_RED:    return GColorRed;
    case PILL_COLOR_ORANGE: return GColorOrange;
    case PILL_COLOR_YELLOW: return GColorChromeYellow;
    case PILL_COLOR_GREEN:  return GColorIslamicGreen;
    case PILL_COLOR_TEAL:   return GColorTiffanyBlue;
    case PILL_COLOR_BLUE:   return GColorCobaltBlue;
    case PILL_COLOR_PURPLE: return GColorPurple;
    case PILL_COLOR_WHITE:  return GColorLightGray;
    default:                return GColorCobaltBlue;
  }
#else
  (void)color_idx;
  return GColorBlack;
#endif
}

void pill_draw_icon(GContext *ctx, GRect bounds, uint8_t shape, uint8_t color_idx, bool on_highlight) {
  bool dark_bg;
  if (on_highlight) {
#ifdef PBL_COLOR
    dark_bg = true; /* CobaltBlue highlight */
#else
    dark_bg = !theme_is_dark(); /* B&W: dark=white highlight, light=black highlight */
#endif
  } else {
    dark_bg = theme_is_dark();
  }

  GColor fill = pill_get_gcolor(color_idx);
  GColor outline = dark_bg ? GColorWhite : GColorBlack;
  GColor secondary;
  GColor capsule_other;
  GColor capsule_seam = outline;

#ifdef PBL_BW
  /* Monochrome: filled silhouette that contrasts with its background,
     with details cut out in the background color. */
  fill = dark_bg ? GColorWhite : GColorBlack;
  secondary = dark_bg ? GColorBlack : GColorWhite;
  capsule_other = secondary;
  capsule_seam = outline;
#else
  if (color_idx == PILL_COLOR_WHITE) {
    fill = dark_bg ? GColorWhite : GColorLightGray;
    capsule_other = dark_bg ? GColorLightGray : GColorWhite;
    capsule_seam = GColorBlack;
  } else {
    capsule_other = GColorWhite;
  }
  /* Detail lines: dark on light fills, light on dark fills */
  switch (color_idx) {
    case PILL_COLOR_WHITE:
    case PILL_COLOR_YELLOW:
    case PILL_COLOR_ORANGE:
    case PILL_COLOR_TEAL:
      secondary = GColorBlack;
      break;
    default:
      secondary = GColorWhite;
      break;
  }
#endif

  int16_t cx = bounds.origin.x + bounds.size.w / 2;
  int16_t cy = bounds.origin.y + bounds.size.h / 2;
  int16_t size = (bounds.size.w < bounds.size.h) ? bounds.size.w : bounds.size.h;
  int16_t r = (size / 2) - 2;
  if (r < 4) r = 4;

  graphics_context_set_stroke_width(ctx, 2);

  switch (shape) {
    case SHAPE_ROUND: {
      graphics_context_set_fill_color(ctx, fill);
      graphics_fill_circle(ctx, GPoint(cx, cy), r);
      graphics_context_set_stroke_color(ctx, outline);
      graphics_draw_circle(ctx, GPoint(cx, cy), r);
      /* Tablet score line */
      graphics_context_set_stroke_width(ctx, 1);
      graphics_context_set_stroke_color(ctx, secondary);
      graphics_draw_line(ctx, GPoint(cx - r + 4, cy - 2), GPoint(cx + r - 4, cy + 2));
      break;
    }

    case SHAPE_OVAL: {
      int16_t w = size - 2;
      int16_t h = ((size * 2) / 3) & ~1;
      if (h < 8) h = 8;
      if (w < h) w = h;
      GRect oval = GRect(cx - w / 2, cy - h / 2, w, h);
      uint16_t corner = (uint16_t)(h / 2);
      graphics_context_set_fill_color(ctx, fill);
      graphics_fill_rect(ctx, oval, corner, GCornersAll);
      graphics_context_set_stroke_color(ctx, outline);
      graphics_draw_round_rect(ctx, oval, corner);
      /* Score line */
      graphics_context_set_stroke_width(ctx, 1);
      graphics_context_set_stroke_color(ctx, secondary);
      graphics_draw_line(ctx, GPoint(cx, oval.origin.y + 3), GPoint(cx, oval.origin.y + oval.size.h - 4));
      break;
    }

    case SHAPE_OBLONG: {
      /* Two-tone capsule.
         Avoid GCornersLeft with width < 2*corner, which faults on Pebble OS 4.3 (basalt/chalk). */
      int16_t w = size - 2;
      int16_t h = ((size * 5) / 9) & ~1;
      if (h < 8) h = 8;
      if (w < h) w = h;
      GRect cap = GRect(cx - w / 2, cy - h / 2, w, h);
      uint16_t corner = (uint16_t)(h / 2);
      /* Full capsule in secondary half color */
      graphics_context_set_fill_color(ctx, capsule_other);
      graphics_fill_rect(ctx, cap, corner, GCornersAll);
      /* Left half in primary fill: rounded cap (h x h, GCornersAll) + inner flat rect */
      graphics_context_set_fill_color(ctx, fill);
      GRect left_cap = GRect(cap.origin.x, cap.origin.y, h, h);
      graphics_fill_rect(ctx, left_cap, corner, GCornersAll);
      int16_t mid_w = cx - (cap.origin.x + (int16_t)corner);
      if (mid_w > 0) {
        graphics_fill_rect(ctx, GRect(cap.origin.x + (int16_t)corner, cap.origin.y, mid_w, h), 0, GCornerNone);
      }
      /* Cleanly clip left cap at center seam when h > w/2 */
      int16_t right_mid_w = (cap.origin.x + w - (int16_t)corner) - cx;
      if (right_mid_w > 0) {
        graphics_context_set_fill_color(ctx, capsule_other);
        graphics_fill_rect(ctx, GRect(cx, cap.origin.y, right_mid_w, h), 0, GCornerNone);
      }
      /* Center seam and outer outline */
      graphics_context_set_stroke_color(ctx, capsule_seam);
      graphics_draw_line(ctx, GPoint(cx, cap.origin.y), GPoint(cx, cap.origin.y + h - 1));
      graphics_context_set_stroke_color(ctx, outline);
      graphics_draw_round_rect(ctx, cap, corner);
      break;
    }

    case SHAPE_DROP: {
      /* Liquid drop: circle bottom + pointed top, bottom arc only so no seam crosses interior */
      int16_t dr = (r * 3) / 4;
      if (dr < 4) dr = 4;
      int16_t base_y = cy + r / 4;
      GPoint tip = GPoint(cx, cy - r);
      GPoint pts[3] = {
        tip,
        GPoint(cx - dr, base_y),
        GPoint(cx + dr, base_y)
      };
      GPathInfo path_info = { .num_points = 3, .points = pts };
      GPath *tri = gpath_create(&path_info);

      graphics_context_set_fill_color(ctx, fill);
      graphics_fill_circle(ctx, GPoint(cx, base_y), dr);
      if (tri) {
        gpath_draw_filled(ctx, tri);
      }

      graphics_context_set_stroke_color(ctx, outline);
      graphics_draw_arc(ctx,
                        GRect(cx - dr, base_y - dr, dr * 2 + 1, dr * 2 + 1),
                        GOvalScaleModeFitCircle,
                        DEG_TO_TRIGANGLE(90),
                        DEG_TO_TRIGANGLE(270));
      graphics_draw_line(ctx, tip, GPoint(cx - dr, base_y));
      graphics_draw_line(ctx, tip, GPoint(cx + dr, base_y));

      if (tri) {
        gpath_destroy(tri);
      }
      break;
    }

    case SHAPE_SHIELD:
    default: {
      /* Shield tablet polygon */
      GPoint pts[5] = {
        GPoint(cx - r + 1, cy - r + 2),
        GPoint(cx + r - 1, cy - r + 2),
        GPoint(cx + r - 1, cy + 1),
        GPoint(cx, cy + r),
        GPoint(cx - r + 1, cy + 1)
      };
      GPathInfo path_info = { .num_points = 5, .points = pts };
      GPath *shield = gpath_create(&path_info);
      if (shield) {
        graphics_context_set_fill_color(ctx, fill);
        gpath_draw_filled(ctx, shield);
        graphics_context_set_stroke_color(ctx, outline);
        gpath_draw_outline(ctx, shield);
        gpath_destroy(shield);
      }
      break;
    }
  }
}
