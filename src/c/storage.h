#pragma once

#include "model.h"

void storage_load(AppState *state);
void storage_save(const AppState *state);
void storage_save_med(uint8_t index, const Medication *med);
