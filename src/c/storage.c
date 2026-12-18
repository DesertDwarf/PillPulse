#include "storage.h"
#include "scheduler.h"
#include <pebble.h>
#include <string.h>

#define STORAGE_KEY_META 1
#define STORAGE_KEY_MED_BASE 10
#define STORAGE_VERSION_V1 1
#define STORAGE_VERSION_V2 2

/* Legacy v1.0-v1.3 Medication layout (without trailing anchor_time / dismissed_due) */
#define LEGACY_MED_SIZE (sizeof(Medication) - 2 * sizeof(int32_t))
/* v1.4.0 Medication layout (with anchor_time, without trailing dismissed_due) */
#define V140_MED_SIZE (sizeof(Medication) - sizeof(int32_t))

typedef struct {
  uint8_t version;
  AppSettings settings;
  uint8_t num_takers;
  Taker takers[MAX_TAKERS];
  uint8_t num_meds;
} StorageMeta;

/* Layout written by PillPulse 1.0 (storage version 1): no dark_mode, no button mapping. */
typedef struct {
  uint8_t alarm_type;
  uint8_t auto_snooze;
  uint8_t snooze_minutes;
  uint8_t privacy_mode;
  uint8_t max_auto_snooze;
} AppSettingsV1;

typedef struct {
  uint8_t version;
  AppSettingsV1 settings;
  uint8_t num_takers;
  Taker takers[MAX_TAKERS];
  uint8_t num_meds;
} StorageMetaV1;

/* Layout written by PillPulse 1.1 (storage version 2): has dark_mode, no button mapping. */
typedef struct {
  uint8_t alarm_type;
  uint8_t auto_snooze;
  uint8_t snooze_minutes;
  uint8_t privacy_mode;
  uint8_t max_auto_snooze;
  uint8_t dark_mode;
} AppSettingsV2;

typedef struct {
  uint8_t version;
  AppSettingsV2 settings;
  uint8_t num_takers;
  Taker takers[MAX_TAKERS];
  uint8_t num_meds;
} StorageMetaV2;

void storage_save(const AppState *state);

static void sanitize_settings(AppSettings *s) {
  if (!s) return;
  s->alarm_type = (s->alarm_type == ALARM_SINGLE) ? ALARM_SINGLE : ALARM_REPEATING;
  s->auto_snooze = s->auto_snooze ? 1 : 0;
  if (s->snooze_minutes < 1 || s->snooze_minutes > 120) {
    s->snooze_minutes = DEFAULT_SNOOZE_MINS;
  }
  s->privacy_mode = s->privacy_mode ? 1 : 0;
  if (s->max_auto_snooze < 1 || s->max_auto_snooze > 20) {
    s->max_auto_snooze = DEFAULT_MAX_AUTO_SNOOZE;
  }
  s->dark_mode = s->dark_mode ? 1 : 0;
  settings_sanitize_buttons(s);
}

static bool load_meds(AppState *state) {
  bool migrated_anchor = false;
  time_t now = time(NULL);
  for (uint8_t i = 0; i < state->num_meds; i++) {
    uint32_t key = STORAGE_KEY_MED_BASE + i;
    memset(&state->meds[i], 0, sizeof(Medication));
    if (persist_exists(key)) {
      int read_bytes = persist_read_data(key, &state->meds[i], sizeof(Medication));
      if (read_bytes != (int)sizeof(Medication) && read_bytes != (int)V140_MED_SIZE &&
          read_bytes != (int)LEGACY_MED_SIZE) {
        memset(&state->meds[i], 0, sizeof(Medication));
        continue;
      }
      state->meds[i].name[MED_NAME_LEN - 1] = '\0';
      med_sort_daily_times(&state->meds[i]);
      if (state->meds[i].schedule_type == SCHED_INTERVAL &&
          state->meds[i].last_taken <= 0 &&
          state->meds[i].last_skipped <= 0 &&
          state->meds[i].anchor_time <= 0) {
        med_ensure_interval_anchor(&state->meds[i], now);
        migrated_anchor = true;
      }
    }
  }
  return migrated_anchor;
}

static void apply_takers(AppState *state, uint8_t num_takers, const Taker *takers) {
  state->num_takers = (num_takers > MAX_TAKERS) ? MAX_TAKERS : num_takers;
  if (state->num_takers == 0) {
    state->num_takers = 1;
    state->takers[0].id = 0;
    state->takers[0].active = 1;
    strncpy(state->takers[0].name, "Me", TAKER_NAME_LEN - 1);
    state->takers[0].name[TAKER_NAME_LEN - 1] = '\0';
  } else {
    memcpy(state->takers, takers, sizeof(state->takers));
    for (uint8_t i = 0; i < MAX_TAKERS; i++) {
      state->takers[i].name[TAKER_NAME_LEN - 1] = '\0';
    }
  }
}

static void set_default_buttons(AppSettings *s) {
  s->btn_up = BTN_ACTION_SNOOZE;
  s->btn_select = BTN_ACTION_SKIP;
  s->btn_down = BTN_ACTION_TAKEN;
}

void storage_load(AppState *state) {
  state_init_defaults(state);
  if (!persist_exists(STORAGE_KEY_META)) {
    return;
  }

  int stored_size = persist_get_size(STORAGE_KEY_META);

  if (stored_size == (int)sizeof(StorageMetaV1) && sizeof(StorageMetaV1) != sizeof(StorageMeta)) {
    /* Migrate v1 -> v3: keep settings/takers/meds, default theme Dark, default buttons. */
    StorageMetaV1 old;
    memset(&old, 0, sizeof(old));
    int read_bytes = persist_read_data(STORAGE_KEY_META, &old, sizeof(old));
    if (read_bytes != (int)sizeof(old) || old.version != STORAGE_VERSION_V1) {
      return;
    }
    state->settings.alarm_type = old.settings.alarm_type;
    state->settings.auto_snooze = old.settings.auto_snooze;
    state->settings.snooze_minutes = old.settings.snooze_minutes;
    state->settings.privacy_mode = old.settings.privacy_mode;
    state->settings.max_auto_snooze = old.settings.max_auto_snooze;
    state->settings.dark_mode = 1;
    set_default_buttons(&state->settings);
    sanitize_settings(&state->settings);
    apply_takers(state, old.num_takers, old.takers);
    state->num_meds = (old.num_meds > MAX_MEDS) ? MAX_MEDS : old.num_meds;
    load_meds(state);
    state->version = PILLPULSE_STORAGE_VERSION;
    storage_save(state);
    return;
  }

  if (stored_size == (int)sizeof(StorageMetaV2) && sizeof(StorageMetaV2) != sizeof(StorageMeta)) {
    /* Migrate v2 -> v3: keep settings (incl. theme)/takers/meds, default buttons. */
    StorageMetaV2 old;
    memset(&old, 0, sizeof(old));
    int read_bytes = persist_read_data(STORAGE_KEY_META, &old, sizeof(old));
    if (read_bytes != (int)sizeof(old) || old.version != STORAGE_VERSION_V2) {
      return;
    }
    state->settings.alarm_type = old.settings.alarm_type;
    state->settings.auto_snooze = old.settings.auto_snooze;
    state->settings.snooze_minutes = old.settings.snooze_minutes;
    state->settings.privacy_mode = old.settings.privacy_mode;
    state->settings.max_auto_snooze = old.settings.max_auto_snooze;
    state->settings.dark_mode = old.settings.dark_mode ? 1 : 0;
    set_default_buttons(&state->settings);
    sanitize_settings(&state->settings);
    apply_takers(state, old.num_takers, old.takers);
    state->num_meds = (old.num_meds > MAX_MEDS) ? MAX_MEDS : old.num_meds;
    load_meds(state);
    state->version = PILLPULSE_STORAGE_VERSION;
    storage_save(state);
    return;
  }

  StorageMeta meta;
  memset(&meta, 0, sizeof(meta));
  int read_bytes = persist_read_data(STORAGE_KEY_META, &meta, sizeof(meta));
  if (read_bytes != (int)sizeof(meta) || meta.version != PILLPULSE_STORAGE_VERSION) {
    return;
  }

  state->version = meta.version;
  state->settings = meta.settings;
  sanitize_settings(&state->settings);
  apply_takers(state, meta.num_takers, meta.takers);
  state->num_meds = (meta.num_meds > MAX_MEDS) ? MAX_MEDS : meta.num_meds;
  if (load_meds(state)) {
    storage_save(state);
  }
}

void storage_save(const AppState *state) {
  if (!state) return;

  StorageMeta meta;
  memset(&meta, 0, sizeof(meta));
  meta.version = PILLPULSE_STORAGE_VERSION;
  meta.settings = state->settings;
  meta.num_takers = (state->num_takers > MAX_TAKERS) ? MAX_TAKERS : state->num_takers;
  memcpy(meta.takers, state->takers, sizeof(meta.takers));
  meta.num_meds = (state->num_meds > MAX_MEDS) ? MAX_MEDS : state->num_meds;

  persist_write_data(STORAGE_KEY_META, &meta, sizeof(meta));

  for (uint8_t i = 0; i < meta.num_meds; i++) {
    persist_write_data(STORAGE_KEY_MED_BASE + i, &state->meds[i], sizeof(Medication));
  }
  for (uint8_t i = meta.num_meds; i < MAX_MEDS; i++) {
    if (persist_exists(STORAGE_KEY_MED_BASE + i)) {
      persist_delete(STORAGE_KEY_MED_BASE + i);
    }
  }
}

void storage_save_med(uint8_t index, const Medication *med) {
  if (!med || index >= MAX_MEDS) return;
  persist_write_data(STORAGE_KEY_MED_BASE + index, med, sizeof(Medication));
}
