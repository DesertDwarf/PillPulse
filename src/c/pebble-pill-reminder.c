#include <pebble.h>
#include "app_context.h"
#include "model.h"
#include "scheduler.h"
#include "storage.h"
#include "wakeup_mgr.h"
#include "comm.h"
#include "main_window.h"
#include "alert_window.h"

static AppState s_state;
static bool s_launched_by_wakeup = false;

AppState *app_get_state(void) {
  return &s_state;
}

bool app_was_launched_by_wakeup(void) {
  return s_launched_by_wakeup;
}

void app_on_state_changed(bool reschedule_wakeups) {
  if (reschedule_wakeups) {
    wakeup_mgr_reschedule(&s_state);
  }
  main_window_reload();
}

static void wakeup_handler(WakeupId wakeup_id, int32_t cookie) {
  (void)wakeup_id;
  int idx = find_due_med_index(&s_state, time(NULL), cookie);
  if (idx >= 0) {
    alert_window_push((uint8_t)idx, false);
  }
}

static void init(void) {
  storage_load(&s_state);
  comm_init();
  wakeup_service_subscribe(wakeup_handler);

  if (launch_reason() == APP_LAUNCH_WAKEUP) {
    s_launched_by_wakeup = true;
    WakeupId wakeup_id = 0;
    int32_t cookie = 0;
    wakeup_get_launch_event(&wakeup_id, &cookie);

    int idx = find_due_med_index(&s_state, time(NULL), cookie);
    if (idx >= 0) {
      alert_window_push((uint8_t)idx, true);
      return;
    }
  }

  /* Normal launch: reschedule wakeups & show main menu */
  wakeup_mgr_reschedule(&s_state);
  main_window_push();
}

static void deinit(void) {
  comm_deinit();
}

int main(void) {
  init();
  app_event_loop();
  deinit();
  return 0;
}
