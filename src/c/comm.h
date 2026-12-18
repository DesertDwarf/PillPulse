#pragma once

#include "model.h"

void comm_init(void);
void comm_deinit(void);
void comm_send_watch_settings(const AppState *state);
