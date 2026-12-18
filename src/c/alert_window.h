#pragma once

#include <stdbool.h>
#include <stdint.h>

void alert_window_push(uint8_t med_index, bool from_wakeup);
void alert_window_push_test(void);
