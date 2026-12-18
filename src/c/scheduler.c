#include "scheduler.h"
#include <string.h>
#include <stdio.h>

/* Early-take tolerance: if taken/skipped within 30m before a daily occurrence, count it handled */
#define EARLY_HANDLE_TOLERANCE_SEC 1800
/* Overdue window for unhandled daily occurrences */
#define OVERDUE_WINDOW_SEC 3600
/* Fresh wakeup grace window when last_handled == 0 */
#define FRESH_WAKEUP_WINDOW_SEC 300
/* Minimum gap between two separate Pebble wakeup slots */
#define WAKEUP_GROUP_GAP_SEC 60

static time_t max_time(time_t a, time_t b) {
  return (a > b) ? a : b;
}

void state_init_defaults(AppState *state) {
  if (!state) return;
  memset(state, 0, sizeof(*state));
  state->version = PILLPULSE_STORAGE_VERSION;
  state->settings.alarm_type = ALARM_REPEATING;
  state->settings.auto_snooze = 1;
  state->settings.snooze_minutes = DEFAULT_SNOOZE_MINS;
  state->settings.privacy_mode = 0;
  state->settings.max_auto_snooze = DEFAULT_MAX_AUTO_SNOOZE;
  state->settings.dark_mode = 1;
  state->settings.btn_up = BTN_ACTION_SNOOZE;
  state->settings.btn_select = BTN_ACTION_SKIP;
  state->settings.btn_down = BTN_ACTION_TAKEN;

  state->num_takers = 1;
  state->takers[0].id = 0;
  state->takers[0].active = 1;
  strncpy(state->takers[0].name, "Me", TAKER_NAME_LEN - 1);
  state->takers[0].name[TAKER_NAME_LEN - 1] = '\0';
  state->num_meds = 0;
}

bool state_is_multi_user(const AppState *state) {
  if (!state) return false;
  uint8_t active_count = 0;
  uint8_t limit = state->num_takers;
  if (limit > MAX_TAKERS) limit = MAX_TAKERS;
  for (uint8_t i = 0; i < limit; i++) {
    if (state->takers[i].active) {
      active_count++;
    }
  }
  return active_count > 1;
}

bool should_show_taker_name(const AppState *state) {
  if (!state) return false;
  if (state->settings.privacy_mode) return false;
  return state_is_multi_user(state);
}

const char *state_get_taker_name(const AppState *state, uint8_t taker_id) {
  if (!state) return "";
  uint8_t limit = state->num_takers;
  if (limit > MAX_TAKERS) limit = MAX_TAKERS;
  for (uint8_t i = 0; i < limit; i++) {
    if (state->takers[i].active && state->takers[i].id == taker_id) {
      return state->takers[i].name;
    }
  }
  if (taker_id < limit && state->takers[taker_id].active) {
    return state->takers[taker_id].name;
  }
  return "";
}

void format_med_display_name(const AppState *state, const Medication *med, char *out, size_t out_size) {
  if (!out || out_size == 0) return;
  if (state && state->settings.privacy_mode) {
    snprintf(out, out_size, "Medication Due");
  } else if (med && med->name[0] != '\0') {
    snprintf(out, out_size, "%s", med->name);
  } else {
    snprintf(out, out_size, "Medication");
  }
}

static int calendar_day_diff(time_t now, time_t due) {
  struct tm *lt_now = localtime(&now);
  if (!lt_now) return 0;
  struct tm t_now = *lt_now;
  t_now.tm_hour = 12;
  t_now.tm_min = 0;
  t_now.tm_sec = 0;
  t_now.tm_isdst = -1;
  time_t now_noon = mktime(&t_now);

  struct tm *lt_due = localtime(&due);
  if (!lt_due) return 0;
  struct tm t_due = *lt_due;
  t_due.tm_hour = 12;
  t_due.tm_min = 0;
  t_due.tm_sec = 0;
  t_due.tm_isdst = -1;
  time_t due_noon = mktime(&t_due);

  if (due_noon <= now_noon) return 0;
  return (int)((due_noon - now_noon + 43200) / 86400);
}

void format_due_label(const Medication *med, time_t due, time_t now, bool is_24h, char *out, size_t len) {
  if (!out || len == 0) return;
  if (due <= 0) {
    snprintf(out, len, "Unscheduled");
    return;
  }

  struct tm *lt = localtime(&due);
  char time_str[16];
  if (lt) {
    strftime(time_str, sizeof(time_str), is_24h ? "%H:%M" : "%I:%M %p", lt);
  } else {
    snprintf(time_str, sizeof(time_str), "--:--");
  }

  if (due <= now) {
    if (med && med->snooze_until > 0) {
      snprintf(out, len, "Overdue (%s)", time_str);
    } else {
      snprintf(out, len, "Due now (%s)", time_str);
    }
  } else if (med && med->snooze_until > 0) {
    snprintf(out, len, "Snoozed %s", time_str);
  } else {
    int days = calendar_day_diff(now, due);
    if (days == 1) {
      snprintf(out, len, "Tmrw %s", time_str);
    } else if (days >= 2) {
      snprintf(out, len, "In %dd %s", days, time_str);
    } else {
      snprintf(out, len, "%s", time_str);
    }
  }
}

void med_sort_daily_times(Medication *med) {
  if (!med) return;
  uint8_t n = med->num_times;
  if (n > MAX_TIMES_PER_MED) {
    n = MAX_TIMES_PER_MED;
    med->num_times = n;
  }
  for (uint8_t i = 0; i < n; i++) {
    if (med->daily_minutes[i] >= 1440) {
      med->daily_minutes[i] = 1439;
    }
  }
  /* Simple insertion sort */
  for (uint8_t i = 1; i < n; i++) {
    uint16_t key = med->daily_minutes[i];
    int j = (int)i - 1;
    while (j >= 0 && med->daily_minutes[j] > key) {
      med->daily_minutes[j + 1] = med->daily_minutes[j];
      j--;
    }
    med->daily_minutes[j + 1] = key;
  }
}

void med_ensure_interval_anchor(Medication *med, time_t now) {
  if (!med) return;
  if (med->schedule_type == SCHED_INTERVAL &&
      med->last_taken <= 0 &&
      med->last_skipped <= 0 &&
      med->anchor_time <= 0 &&
      now > 0) {
    med->anchor_time = (int32_t)now;
  }
}

static time_t make_day_time(const struct tm *base_tm, int day_offset, uint16_t minutes_since_midnight) {
  struct tm t = *base_tm;
  t.tm_mday += day_offset;
  t.tm_hour = (int)(minutes_since_midnight / 60);
  t.tm_min = (int)(minutes_since_midnight % 60);
  t.tm_sec = 0;
  t.tm_isdst = -1;
  return mktime(&t);
}

static time_t calc_next_future_daily_occurrence(const Medication *med, time_t now) {
  if (!med || !med->active || med->schedule_type != SCHED_DAILY || med->num_times == 0) {
    return 0;
  }
  uint8_t n = med->num_times;
  if (n > MAX_TIMES_PER_MED) n = MAX_TIMES_PER_MED;

  struct tm *lt = localtime(&now);
  if (!lt) return 0;
  struct tm now_tm = *lt;
  time_t last_handled = max_time((time_t)med->last_taken, (time_t)med->last_skipped);

  for (uint8_t i = 0; i < n; i++) {
    time_t occ = make_day_time(&now_tm, 0, med->daily_minutes[i]);
    if (occ < now + WAKEUP_GROUP_GAP_SEC) continue;
    if (last_handled > 0 && last_handled >= occ - EARLY_HANDLE_TOLERANCE_SEC) continue;
    return occ;
  }

  return make_day_time(&now_tm, 1, med->daily_minutes[0]);
}

time_t calc_next_due_time(const Medication *med, time_t now) {
  if (!med || !med->active) return 0;

  /* Active snooze always takes priority */
  if (med->snooze_until > 0) {
    return (time_t)med->snooze_until;
  }

  time_t last_handled = max_time((time_t)med->last_taken, (time_t)med->last_skipped);

  if (med->schedule_type == SCHED_INTERVAL) {
    uint32_t interval_sec = (uint32_t)med->interval_minutes * 60U;
    if (interval_sec < 60U) {
      interval_sec = 3600U; /* Fallback 1h */
    }
    time_t base = (last_handled > 0) ? last_handled : (time_t)med->anchor_time;
    if (base <= 0) {
      return now + (time_t)interval_sec;
    }
    return base + (time_t)interval_sec;
  }

  /* SCHED_DAILY */
  if (med->num_times == 0) return 0;
  uint8_t n = med->num_times;
  if (n > MAX_TIMES_PER_MED) n = MAX_TIMES_PER_MED;

  struct tm *lt = localtime(&now);
  if (!lt) return 0;
  struct tm now_tm = *lt;

  /* Check today's scheduled occurrences in chronological order */
  for (uint8_t i = 0; i < n; i++) {
    time_t occ = make_day_time(&now_tm, 0, med->daily_minutes[i]);
    if (occ <= 0) continue;

    /* Already taken or skipped for this occurrence? */
    if (last_handled > 0 && last_handled >= occ - EARLY_HANDLE_TOLERANCE_SEC) {
      continue;
    }

    if (occ >= now) {
      return occ;
    }

    /* Slightly past due: treat as currently due if within window */
    time_t elapsed = now - occ;
    if (elapsed <= FRESH_WAKEUP_WINDOW_SEC) {
      return occ;
    }
    if (last_handled > 0 && elapsed <= OVERDUE_WINDOW_SEC) {
      return occ;
    }
  }

  /* Midnight rollover: earliest occurrence tomorrow */
  return make_day_time(&now_tm, 1, med->daily_minutes[0]);
}

bool med_is_overdue(const Medication *med, time_t now) {
  time_t due = calc_next_due_time(med, now);
  return (due > 0 && due <= now);
}

void med_mark_taken(Medication *med, time_t now) {
  if (!med) return;
  med->last_taken = (int32_t)now;
  med->snooze_until = 0;
  med->dismissed_due = 0;
  med->auto_snooze_count = 0;
}

void med_mark_skipped(Medication *med, time_t now) {
  if (!med) return;
  med->last_skipped = (int32_t)now;
  med->snooze_until = 0;
  med->dismissed_due = 0;
  med->auto_snooze_count = 0;
}

void med_snooze_manual(Medication *med, time_t now, uint8_t snooze_minutes) {
  if (!med) return;
  uint8_t mins = snooze_minutes ? snooze_minutes : DEFAULT_SNOOZE_MINS;
  med->snooze_until = (int32_t)(now + (time_t)mins * 60);
  med->auto_snooze_count = 0;
  med->dismissed_due = 0;
}

static uint32_t interval_seconds(const Medication *med) {
  uint32_t iv = (uint32_t)med->interval_minutes * 60U;
  return (iv < 60U) ? 3600U : iv;
}

/* For an interval med, calc_next_due_time() stays pinned at the first missed due time
   (base + interval) until Taken/Skipped. The *active* occurrence is the latest grid point
   base_due + k * interval that is <= now (k >= 0), so each new grid point is a new dose. */
static time_t interval_active_occurrence(const Medication *med, time_t now) {
  time_t due = calc_next_due_time(med, now);
  if (due <= 0 || med->schedule_type != SCHED_INTERVAL || med->snooze_until > 0) return due;
  if (now <= due) return due;
  time_t iv = (time_t)interval_seconds(med);
  return due + ((now - due) / iv) * iv;
}

static bool interval_occurrence_is_new(const Medication *med, time_t now) {
  /* A dismissed interval dose belongs to an earlier grid point than the active one */
  return med->schedule_type == SCHED_INTERVAL && med->snooze_until == 0 &&
         med->dismissed_due > 0 &&
         interval_active_occurrence(med, now) > (time_t)med->dismissed_due;
}

void med_mark_alert_dismissed(Medication *med, time_t now) {
  if (!med) return;
  time_t due = interval_active_occurrence(med, now);
  med->snooze_until = 0;
  med->dismissed_due = (due > 0) ? (int32_t)due : 0;
}

bool med_alert_dismissed(const Medication *med, time_t now) {
  if (!med || med->dismissed_due <= 0 || med->snooze_until > 0) return false;
  return interval_active_occurrence(med, now) == (time_t)med->dismissed_due;
}

void med_begin_alert(Medication *med, time_t now) {
  if (!med) return;
  /* New interval grid occurrence after an earlier one was dismissed (e.g. capped at 08:00):
     start its auto-snooze budget fresh so it can auto-snooze normally. */
  if (interval_occurrence_is_new(med, now)) {
    med->auto_snooze_count = 0;
  }
}

/* Next interval-grid occurrence strictly after the missed due time and >= now + 60s. */
static time_t calc_next_interval_occurrence(const Medication *med, time_t due, time_t now) {
  uint32_t interval_sec = (uint32_t)med->interval_minutes * 60U;
  if (interval_sec < 60U) interval_sec = 3600U;
  time_t earliest = now + WAKEUP_GROUP_GAP_SEC;
  time_t next = due + (time_t)interval_sec;
  if (next < earliest) {
    time_t steps = (earliest - next + (time_t)interval_sec - 1) / (time_t)interval_sec;
    next += steps * (time_t)interval_sec;
  }
  return next;
}

bool med_auto_snooze(Medication *med, time_t now, const AppSettings *settings) {
  if (!med || !settings) return false;
  if (!settings->auto_snooze) {
    med->snooze_until = 0;
    return false;
  }
  uint8_t cap = settings->max_auto_snooze ? settings->max_auto_snooze : DEFAULT_MAX_AUTO_SNOOZE;
  if (med->auto_snooze_count >= cap) {
    /* Safety cap reached: stop auto-snoozing */
    med->snooze_until = 0;
    return false;
  }
  uint8_t mins = settings->snooze_minutes ? settings->snooze_minutes : DEFAULT_SNOOZE_MINS;
  med->auto_snooze_count++;
  med->snooze_until = (int32_t)(now + (time_t)mins * 60);
  return true;
}

size_t plan_wakeup_slots(const AppState *state, time_t now, WakeupSlot *out_slots, size_t max_slots) {
  if (!state || !out_slots || max_slots == 0) return 0;

  WakeupSlot candidates[MAX_MEDS];
  size_t cand_count = 0;
  uint8_t limit = state->num_meds;
  if (limit > MAX_MEDS) limit = MAX_MEDS;
  uint8_t cap = state->settings.max_auto_snooze ? state->settings.max_auto_snooze : DEFAULT_MAX_AUTO_SNOOZE;

  for (uint8_t i = 0; i < limit; i++) {
    const Medication *m = &state->meds[i];
    if (!m->active) continue;
    time_t due = calc_next_due_time(m, now);
    if (due <= 0) continue;

    /* Pebble Wakeup API requires timestamps strictly in the future (>= now + 60s) */
    if (due < now + WAKEUP_GROUP_GAP_SEC) {
      if (m->snooze_until > 0) {
        if (due > now - FRESH_WAKEUP_WINDOW_SEC) {
          /* Explicit or auto-snooze that is near or slightly past due */
          due = now + WAKEUP_GROUP_GAP_SEC;
        } else if (m->schedule_type == SCHED_INTERVAL) {
          due = calc_next_interval_occurrence(m, due, now);
        } else {
          due = calc_next_future_daily_occurrence(m, now);
          if (due < now + WAKEUP_GROUP_GAP_SEC) continue;
        }
      } else if (m->schedule_type == SCHED_INTERVAL) {
        time_t active = interval_active_occurrence(m, now);
        bool new_occ = interval_occurrence_is_new(m, now);
        bool dismissed = med_alert_dismissed(m, now);
        bool capped = !new_occ && m->auto_snooze_count >= cap;
        if (!dismissed && !capped && active > now - FRESH_WAKEUP_WINDOW_SEC) {
          /* Active interval occurrence not yet alerted/dismissed: alert it (clamped) */
          due = now + WAKEUP_GROUP_GAP_SEC;
        } else {
          /* Missed/dismissed interval occurrence: next grid point (clamped if < now + 60s) */
          due = active + (time_t)interval_seconds(m);
          if (due < now + WAKEUP_GROUP_GAP_SEC) due = now + WAKEUP_GROUP_GAP_SEC;
        }
      } else {
        bool dismissed = med_alert_dismissed(m, now);
        if (!dismissed && due > now - FRESH_WAKEUP_WINDOW_SEC && m->auto_snooze_count < cap) {
          /* Unalerted co-scheduled med or app opened <60s before due time: clamp to now + 60s */
          due = now + WAKEUP_GROUP_GAP_SEC;
        } else {
          /* Missed dose (alerted & dismissed with auto-snooze off/capped, or in overdue window):
             schedule next future occurrence */
          due = calc_next_future_daily_occurrence(m, now);
          if (due < now + WAKEUP_GROUP_GAP_SEC) continue;
        }
      }
    }

    candidates[cand_count].timestamp = due;
    candidates[cand_count].cookie = (int32_t)(m->id ? m->id : (i + 1));
    candidates[cand_count].med_index = i;
    cand_count++;
  }

  /* Sort candidates chronologically by timestamp */
  for (size_t i = 1; i < cand_count; i++) {
    WakeupSlot key = candidates[i];
    int j = (int)i - 1;
    while (j >= 0 && candidates[j].timestamp > key.timestamp) {
      candidates[j + 1] = candidates[j];
      j--;
    }
    candidates[j + 1] = key;
  }

  /* Group candidates within WAKEUP_GROUP_GAP_SEC (60s) into one slot and cap at max_slots */
  size_t out_count = 0;
  for (size_t i = 0; i < cand_count && out_count < max_slots; i++) {
    if (out_count > 0 && (candidates[i].timestamp - out_slots[out_count - 1].timestamp) < WAKEUP_GROUP_GAP_SEC) {
      continue;
    }
    out_slots[out_count++] = candidates[i];
  }

  return out_count;
}

size_t get_sorted_med_indices(const AppState *state, time_t now, uint8_t *out_indices, time_t *out_due_times) {
  if (!state || !out_indices) return 0;
  size_t count = 0;
  time_t dues[MAX_MEDS];
  uint8_t limit = state->num_meds;
  if (limit > MAX_MEDS) limit = MAX_MEDS;

  for (uint8_t i = 0; i < limit; i++) {
    if (!state->meds[i].active) continue;
    out_indices[count] = i;
    dues[count] = calc_next_due_time(&state->meds[i], now);
    count++;
  }

  /* Sort by due time ascending */
  for (size_t i = 1; i < count; i++) {
    uint8_t idx_key = out_indices[i];
    time_t due_key = dues[i];
    int j = (int)i - 1;
    while (j >= 0 && dues[j] > due_key) {
      out_indices[j + 1] = out_indices[j];
      dues[j + 1] = dues[j];
      j--;
    }
    out_indices[j + 1] = idx_key;
    dues[j + 1] = due_key;
  }

  if (out_due_times) {
    for (size_t i = 0; i < count; i++) {
      out_due_times[i] = dues[i];
    }
  }
  return count;
}

int find_due_med_index(const AppState *state, time_t now, int32_t preferred_cookie) {
  if (!state) return -1;
  uint8_t limit = state->num_meds;
  if (limit > MAX_MEDS) limit = MAX_MEDS;

  /* First check preferred cookie from wakeup_get_launch_event */
  if (preferred_cookie > 0) {
    for (uint8_t i = 0; i < limit; i++) {
      const Medication *m = &state->meds[i];
      if (m->active && (int32_t)(m->id ? m->id : (i + 1)) == preferred_cookie) {
        if (!med_alert_dismissed(m, now)) return (int)i;
        break;
      }
    }
  }

  /* Otherwise pick the soonest due/overdue active medication */
  uint8_t indices[MAX_MEDS];
  time_t dues[MAX_MEDS];
  size_t count = get_sorted_med_indices(state, now, indices, dues);
  for (size_t k = 0; k < count; k++) {
    if (dues[k] <= 0 || dues[k] > now + 120) break;
    /* Skip doses already alerted and dismissed without auto-snooze */
    if (med_alert_dismissed(&state->meds[indices[k]], now)) continue;
    return (int)indices[k];
  }
  return -1;
}

void settings_sanitize_buttons(AppSettings *s) {
  if (!s) return;
  uint8_t a = s->btn_up, b = s->btn_select, c = s->btn_down;
  bool valid = (a < BTN_ACTION_COUNT) && (b < BTN_ACTION_COUNT) && (c < BTN_ACTION_COUNT) &&
               (a != b) && (a != c) && (b != c) &&
               ((a + b + c) == (BTN_ACTION_SNOOZE + BTN_ACTION_SKIP + BTN_ACTION_TAKEN));
  if (!valid) {
    s->btn_up = BTN_ACTION_SNOOZE;
    s->btn_select = BTN_ACTION_SKIP;
    s->btn_down = BTN_ACTION_TAKEN;
  }
}

uint8_t settings_action_for_button(const AppSettings *s, uint8_t button_slot) {
  if (!s) {
    return button_slot == 0 ? BTN_ACTION_SNOOZE : (button_slot == 1 ? BTN_ACTION_SKIP : BTN_ACTION_TAKEN);
  }
  uint8_t action = (button_slot == 0) ? s->btn_up : (button_slot == 1) ? s->btn_select : s->btn_down;
  if (action >= BTN_ACTION_COUNT) {
    action = button_slot == 0 ? BTN_ACTION_SNOOZE : (button_slot == 1 ? BTN_ACTION_SKIP : BTN_ACTION_TAKEN);
  }
  return action;
}

uint8_t next_snooze_minutes(uint8_t current) {
  static const uint8_t presets[] = { 5, 10, 15, 20, 30, 60 };
  for (size_t i = 0; i < sizeof(presets); i++) {
    if (presets[i] > current) return presets[i];
  }
  return presets[0];
}
