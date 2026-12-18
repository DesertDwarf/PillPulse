#include "button_map.h"

GBitmap *button_map_icon_for_action(uint8_t action) {
  switch (action) {
    case BTN_ACTION_SKIP:  return gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ICON_SKIP);
    case BTN_ACTION_TAKEN: return gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ICON_TAKEN);
    case BTN_ACTION_SNOOZE:
    default:               return gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ICON_SNOOZE);
  }
}

const char *button_map_action_short(uint8_t action) {
  switch (action) {
    case BTN_ACTION_SKIP:  return "Skp";
    case BTN_ACTION_TAKEN: return "Tkn";
    default:               return "Snz";
  }
}

const char *button_map_action_label(uint8_t action) {
  switch (action) {
    case BTN_ACTION_SKIP:  return "Skip";
    case BTN_ACTION_TAKEN: return "Taken";
    default:               return "Snooze";
  }
}
