#include "comm.h"
#include "app_context.h"
#include "scheduler.h"
#include "storage.h"
#include <pebble.h>
#include <stdlib.h>
#include <string.h>

#define MSG_TYPE_SETTINGS       1
#define MSG_TYPE_MED            2
#define MSG_TYPE_COMMIT         3
#define MSG_TYPE_WATCH_SETTINGS 4
#define MSG_TYPE_REQ_SETTINGS   5

/* Staging buffers during sync so partial transfers never corrupt live state */
static Medication s_staged_meds[MAX_MEDS];
static AppSettings s_staged_settings;
static Taker s_staged_takers[MAX_TAKERS];
static uint8_t s_staged_num_takers = 1;
static uint8_t s_staged_med_count = 0;
static uint16_t s_staged_med_mask = 0;
static bool s_sync_in_progress = false;
static bool s_watch_settings_dirty = false;

static void parse_taker_names(Taker *takers, uint8_t *out_num_takers, const char *pipe_list, uint8_t num_takers) {
  if (num_takers == 0) num_takers = 1;
  if (num_takers > MAX_TAKERS) num_takers = MAX_TAKERS;
  *out_num_takers = num_takers;
  memset(takers, 0, sizeof(Taker) * MAX_TAKERS);

  const char *p = pipe_list ? pipe_list : "Me";
  for (uint8_t i = 0; i < num_takers; i++) {
    takers[i].id = i;
    takers[i].active = 1;
    const char *sep = strchr(p, '|');
    size_t len = sep ? (size_t)(sep - p) : strlen(p);
    if (len >= TAKER_NAME_LEN) len = TAKER_NAME_LEN - 1;
    if (len > 0) {
      memcpy(takers[i].name, p, len);
      takers[i].name[len] = '\0';
    } else {
      snprintf(takers[i].name, TAKER_NAME_LEN, "Person %u", (unsigned)(i + 1));
    }
    if (!sep) {
      *out_num_takers = i + 1;
      break;
    }
    p = sep + 1;
  }
}

static void parse_daily_times(Medication *med, const char *csv) {
  med->num_times = 0;
  if (!csv || csv[0] == '\0') return;
  const char *p = csv;
  while (*p != '\0' && med->num_times < MAX_TIMES_PER_MED) {
    int val = atoi(p);
    if (val < 0) val = 0;
    if (val > 1439) val = 1439;
    med->daily_minutes[med->num_times++] = (uint16_t)val;
    const char *comma = strchr(p, ',');
    if (!comma) break;
    p = comma + 1;
  }
  med_sort_daily_times(med);
}

static void preserve_med_runtime_state(const AppState *state, Medication *med) {
  for (uint8_t i = 0; i < state->num_meds && i < MAX_MEDS; i++) {
    if (state->meds[i].id == med->id && med->id != 0) {
      med->last_taken = state->meds[i].last_taken;
      med->last_skipped = state->meds[i].last_skipped;
      med->snooze_until = state->meds[i].snooze_until;
      med->auto_snooze_count = state->meds[i].auto_snooze_count;
      med->anchor_time = state->meds[i].anchor_time;
      med->dismissed_due = state->meds[i].dismissed_due;
      return;
    }
  }
}

void comm_send_watch_settings(const AppState *state) {
  if (!state) return;
  s_watch_settings_dirty = true;
  DictionaryIterator *iter = NULL;
  AppMessageResult res = app_message_outbox_begin(&iter);
  if (res != APP_MSG_OK || !iter) return;

  dict_write_int32(iter, MESSAGE_KEY_MSG_TYPE, MSG_TYPE_WATCH_SETTINGS);
  dict_write_int32(iter, MESSAGE_KEY_DARK_MODE, state->settings.dark_mode ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_ALARM_TYPE, state->settings.alarm_type ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_AUTO_SNOOZE, state->settings.auto_snooze ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_SNOOZE_MINS,
                   state->settings.snooze_minutes ? state->settings.snooze_minutes : DEFAULT_SNOOZE_MINS);
  dict_write_int32(iter, MESSAGE_KEY_PRIVACY_MODE, state->settings.privacy_mode ? 1 : 0);

  if (app_message_outbox_send() == APP_MSG_OK) {
    s_watch_settings_dirty = false;
  }
}

static void inbox_received_handler(DictionaryIterator *iter, void *context) {
  (void)context;
  Tuple *t_type = dict_find(iter, MESSAGE_KEY_MSG_TYPE);
  if (!t_type) return;

  AppState *state = app_get_state();
  int msg_type = (int)t_type->value->int32;

  if (msg_type == MSG_TYPE_REQ_SETTINGS) {
    if (s_watch_settings_dirty) {
      comm_send_watch_settings(state);
    }
    return;
  }

  if (msg_type == MSG_TYPE_SETTINGS) {
    s_staged_settings = state->settings;
    Tuple *t;
    if ((t = dict_find(iter, MESSAGE_KEY_ALARM_TYPE))) {
      s_staged_settings.alarm_type = (uint8_t)(t->value->int32 ? ALARM_SINGLE : ALARM_REPEATING);
    }
    if ((t = dict_find(iter, MESSAGE_KEY_AUTO_SNOOZE))) {
      s_staged_settings.auto_snooze = (uint8_t)(t->value->int32 ? 1 : 0);
    }
    if ((t = dict_find(iter, MESSAGE_KEY_SNOOZE_MINS))) {
      int m = (int)t->value->int32;
      if (m < 1) m = DEFAULT_SNOOZE_MINS;
      if (m > 120) m = 120;
      s_staged_settings.snooze_minutes = (uint8_t)m;
    }
    if ((t = dict_find(iter, MESSAGE_KEY_PRIVACY_MODE))) {
      s_staged_settings.privacy_mode = (uint8_t)(t->value->int32 ? 1 : 0);
    }
    if ((t = dict_find(iter, MESSAGE_KEY_DARK_MODE))) {
      s_staged_settings.dark_mode = (uint8_t)(t->value->int32 ? 1 : 0);
    }
    if ((t = dict_find(iter, MESSAGE_KEY_BTN_UP))) {
      s_staged_settings.btn_up = (uint8_t)t->value->int32;
    }
    if ((t = dict_find(iter, MESSAGE_KEY_BTN_SELECT))) {
      s_staged_settings.btn_select = (uint8_t)t->value->int32;
    }
    if ((t = dict_find(iter, MESSAGE_KEY_BTN_DOWN))) {
      s_staged_settings.btn_down = (uint8_t)t->value->int32;
    }
    settings_sanitize_buttons(&s_staged_settings);
    if ((t = dict_find(iter, MESSAGE_KEY_MAX_AUTO_SNOOZE))) {
      int cap = (int)t->value->int32;
      if (cap < 1) cap = 1;
      if (cap > 20) cap = 20;
      s_staged_settings.max_auto_snooze = (uint8_t)cap;
    }

    uint8_t num_takers = 1;
    if ((t = dict_find(iter, MESSAGE_KEY_NUM_TAKERS))) {
      num_takers = (uint8_t)t->value->int32;
    }
    Tuple *t_names = dict_find(iter, MESSAGE_KEY_TAKER_NAMES);
    parse_taker_names(s_staged_takers, &s_staged_num_takers, t_names ? t_names->value->cstring : "Me", num_takers);

    memset(s_staged_meds, 0, sizeof(s_staged_meds));
    s_staged_med_count = 0;
    s_staged_med_mask = 0;
    s_sync_in_progress = true;
  } else if (msg_type == MSG_TYPE_MED) {
    if (!s_sync_in_progress) return;
    Tuple *t_idx = dict_find(iter, MESSAGE_KEY_MED_INDEX);
    if (!t_idx) return;
    int idx = (int)t_idx->value->int32;
    if (idx < 0 || idx >= MAX_MEDS) return;

    Medication *m = &s_staged_meds[idx];
    memset(m, 0, sizeof(*m));

    Tuple *t;
    m->id = (t = dict_find(iter, MESSAGE_KEY_MED_ID)) ? (uint8_t)t->value->int32 : (uint8_t)(idx + 1);
    m->active = (t = dict_find(iter, MESSAGE_KEY_MED_ACTIVE)) ? (uint8_t)(t->value->int32 ? 1 : 0) : 1;
    if ((t = dict_find(iter, MESSAGE_KEY_MED_NAME))) {
      strncpy(m->name, t->value->cstring, MED_NAME_LEN - 1);
      m->name[MED_NAME_LEN - 1] = '\0';
    }
    m->taker_id = (t = dict_find(iter, MESSAGE_KEY_MED_TAKER_ID)) ? (uint8_t)t->value->int32 : 0;
    m->shape = (t = dict_find(iter, MESSAGE_KEY_MED_SHAPE)) ? (uint8_t)(t->value->int32 % SHAPE_COUNT) : SHAPE_ROUND;
    m->color = (t = dict_find(iter, MESSAGE_KEY_MED_COLOR)) ? (uint8_t)(t->value->int32 % PILL_COLOR_COUNT) : PILL_COLOR_BLUE;
    m->schedule_type = (t = dict_find(iter, MESSAGE_KEY_MED_SCHED_TYPE)) ? (uint8_t)t->value->int32 : SCHED_DAILY;

    if ((t = dict_find(iter, MESSAGE_KEY_MED_TIMES))) {
      parse_daily_times(m, t->value->cstring);
    }
    if ((t = dict_find(iter, MESSAGE_KEY_MED_INTERVAL_MINS))) {
      int iv = (int)t->value->int32;
      if (iv < 15) iv = 15;
      if (iv > 10080) iv = 10080;
      m->interval_minutes = (uint16_t)iv;
    } else {
      m->interval_minutes = 480;
    }

    preserve_med_runtime_state(state, m);
    med_ensure_interval_anchor(m, time(NULL));

    s_staged_med_mask |= (uint16_t)(1U << idx);
    if ((uint8_t)(idx + 1) > s_staged_med_count) {
      s_staged_med_count = (uint8_t)(idx + 1);
    }
  } else if (msg_type == MSG_TYPE_COMMIT) {
    Tuple *t_count = dict_find(iter, MESSAGE_KEY_NUM_MEDS);
    uint8_t final_count = t_count ? (uint8_t)t_count->value->int32 : s_staged_med_count;
    if (final_count > MAX_MEDS) final_count = MAX_MEDS;

    uint16_t expected_mask = (final_count == 0)
      ? 0
      : (final_count >= MAX_MEDS ? 0xFFFFU : (uint16_t)((1U << final_count) - 1U));

    if (!s_sync_in_progress || (s_staged_med_mask & expected_mask) != expected_mask) {
      APP_LOG(APP_LOG_LEVEL_WARNING,
              "Incomplete sync: expected %u meds (mask 0x%04x, got 0x%04x); keeping prior state",
              (unsigned)final_count, (unsigned)expected_mask, (unsigned)s_staged_med_mask);
      s_sync_in_progress = false;
      s_staged_med_mask = 0;
      return;
    }

    state->settings = s_staged_settings;
    state->num_takers = s_staged_num_takers;
    memcpy(state->takers, s_staged_takers, sizeof(state->takers));
    state->num_meds = final_count;
    memset(state->meds, 0, sizeof(state->meds));
    for (uint8_t i = 0; i < final_count; i++) {
      state->meds[i] = s_staged_meds[i];
    }

    s_sync_in_progress = false;
    s_staged_med_mask = 0;
    s_watch_settings_dirty = false;

    storage_save(state);
    app_on_state_changed(true);
    vibes_short_pulse();
  }
}

void comm_init(void) {
  app_message_register_inbox_received(inbox_received_handler);
  app_message_open(512, 128);
}

void comm_deinit(void) {
  app_message_deregister_callbacks();
}
