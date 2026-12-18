#pragma once

#include "model.h"

AppState *app_get_state(void);
void app_on_state_changed(bool reschedule_wakeups);
bool app_was_launched_by_wakeup(void);
