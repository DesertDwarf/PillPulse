#pragma once

#include "model.h"

void state_init_defaults(AppState *state);

/* Button mapping: ensures {btn_up, btn_select, btn_down} is a permutation of
   {SNOOZE, SKIP, TAKEN}; otherwise resets to the default. */
void settings_sanitize_buttons(AppSettings *s);
/* Next snooze preset after current: 5,10,15,20,30,60 -> wraps to 5.
   Values not in the list advance to the next larger preset (or 5 if above 60). */
uint8_t next_snooze_minutes(uint8_t current);
/* Returns the ButtonAction configured for a button (0 = UP, 1 = SELECT, 2 = DOWN). */
uint8_t settings_action_for_button(const AppSettings *s, uint8_t button_slot);

/* Multi-user & privacy helpers */
bool state_is_multi_user(const AppState *state);
bool should_show_taker_name(const AppState *state);
const char *state_get_taker_name(const AppState *state, uint8_t taker_id);
void format_med_display_name(const AppState *state, const Medication *med, char *out, size_t out_size);
void format_due_label(const Medication *med, time_t due, time_t now, bool is_24h, char *out, size_t len);

/* Schedule & due time calculations */
void med_sort_daily_times(Medication *med);
void med_ensure_interval_anchor(Medication *med, time_t now);
time_t calc_next_due_time(const Medication *med, time_t now);
bool med_is_overdue(const Medication *med, time_t now);

/* Action state transitions */
void med_mark_taken(Medication *med, time_t now);
void med_mark_skipped(Medication *med, time_t now);
void med_snooze_manual(Medication *med, time_t now, uint8_t snooze_minutes);
bool med_auto_snooze(Medication *med, time_t now, const AppSettings *settings);
/* Mark the med's current due dose as already alerted and left unhandled (timed out or
   BACK-dismissed while Auto-Snooze is OFF or capped) so it is not re-alerted. */
void med_mark_alert_dismissed(Medication *med, time_t now);
/* True if the med's current due dose is the one marked dismissed above. */
bool med_alert_dismissed(const Medication *med, time_t now);
/* Call when a real alert for this med starts: resets auto_snooze_count when a new interval
   grid occurrence begins after an earlier interval dose was dismissed. */
void med_begin_alert(Medication *med, time_t now);

/* Wakeup planning & sorting */
size_t plan_wakeup_slots(const AppState *state, time_t now, WakeupSlot *out_slots, size_t max_slots);
size_t get_sorted_med_indices(const AppState *state, time_t now, uint8_t *out_indices, time_t *out_due_times);
int find_due_med_index(const AppState *state, time_t now, int32_t preferred_cookie);
