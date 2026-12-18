#include "wakeup_mgr.h"
#include "scheduler.h"
#include <pebble.h>

void wakeup_mgr_reschedule(const AppState *state) {
  wakeup_cancel_all();
  if (!state || state->num_meds == 0) {
    return;
  }

  WakeupSlot slots[MAX_WAKEUP_SLOTS];
  time_t now = time(NULL);
  size_t count = plan_wakeup_slots(state, now, slots, MAX_WAKEUP_SLOTS);

  for (size_t i = 0; i < count; i++) {
    time_t ts = slots[i].timestamp;
    int32_t cookie = slots[i].cookie;
    WakeupId id = wakeup_schedule(ts, cookie, true);

    /* Handle collision (E_RANGE) or near-now invalid timestamp (E_INVALID_ARGUMENT) by nudging +60s */
    int retries = 0;
    while ((id == E_RANGE || id == E_INVALID_ARGUMENT) && retries < 3) {
      ts += 60;
      id = wakeup_schedule(ts, cookie, true);
      retries++;
    }
  }
}
