#pragma once

#include <pebble.h>
#include "model.h"

/* Icon bitmap for a ButtonAction (snooze / skip / taken). Caller owns nothing;
   the returned bitmap must be destroyed by the caller. */
GBitmap *button_map_icon_for_action(uint8_t action);
/* Short labels */
const char *button_map_action_short(uint8_t action);  /* "Snz" / "Skp" / "Tkn" */
const char *button_map_action_label(uint8_t action);  /* "Snooze" / "Skip" / "Taken" */
