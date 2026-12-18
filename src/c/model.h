#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#ifdef PILLPULSE_HOST_TEST
#include <time.h>
#else
#include <pebble.h>
#endif

#define PILLPULSE_VERSION "1.4.1"
#define PILLPULSE_STORAGE_VERSION 3
#define MAX_MEDS 16
#define MAX_TAKERS 6
#define MAX_TIMES_PER_MED 4
#define MAX_WAKEUP_SLOTS 8
#define MED_NAME_LEN 24
#define TAKER_NAME_LEN 16

#define DEFAULT_SNOOZE_MINS 15
#define DEFAULT_MAX_AUTO_SNOOZE 6

typedef enum {
  SCHED_DAILY = 0,
  SCHED_INTERVAL = 1
} ScheduleType;

typedef enum {
  ALARM_REPEATING = 0,
  ALARM_SINGLE = 1
} AlarmType;

typedef enum {
  BTN_ACTION_SNOOZE = 0,
  BTN_ACTION_SKIP = 1,
  BTN_ACTION_TAKEN = 2,
  BTN_ACTION_COUNT = 3
} ButtonAction;

typedef enum {
  SHAPE_ROUND = 0,
  SHAPE_OVAL = 1,
  SHAPE_OBLONG = 2,
  SHAPE_DROP = 3,
  SHAPE_SHIELD = 4,
  SHAPE_COUNT = 5
} PillShape;

typedef enum {
  PILL_COLOR_RED = 0,
  PILL_COLOR_ORANGE = 1,
  PILL_COLOR_YELLOW = 2,
  PILL_COLOR_GREEN = 3,
  PILL_COLOR_TEAL = 4,
  PILL_COLOR_BLUE = 5,
  PILL_COLOR_PURPLE = 6,
  PILL_COLOR_WHITE = 7,
  PILL_COLOR_COUNT = 8
} PillColor;

typedef struct {
  uint8_t alarm_type;      /* ALARM_REPEATING (default) or ALARM_SINGLE */
  uint8_t auto_snooze;     /* 1 = ON (default), 0 = OFF */
  uint8_t snooze_minutes;  /* 5, 10, 15 (default), 20, 30, 60 */
  uint8_t privacy_mode;    /* 0 = OFF (default), 1 = ON */
  uint8_t max_auto_snooze; /* Safety cap, default 6 */
  uint8_t dark_mode;       /* 1 = Dark (default), 0 = Light. Added in storage v2 */
  uint8_t btn_up;          /* ButtonAction for UP. Default SNOOZE. Added in storage v3 */
  uint8_t btn_select;      /* ButtonAction for SELECT. Default SKIP. Added in storage v3 */
  uint8_t btn_down;        /* ButtonAction for DOWN. Default TAKEN. Added in storage v3 */
} AppSettings;

typedef struct {
  uint8_t id;
  uint8_t active;
  char name[TAKER_NAME_LEN];
} Taker;

typedef struct {
  uint8_t id;                                /* 1..16, 0 = unused */
  uint8_t active;                            /* 1 = active, 0 = paused/unused */
  char name[MED_NAME_LEN];
  uint8_t taker_id;                          /* 0..MAX_TAKERS-1 */
  uint8_t shape;                             /* PillShape */
  uint8_t color;                             /* PillColor */
  uint8_t schedule_type;                     /* ScheduleType */
  uint8_t num_times;                         /* 1..MAX_TIMES_PER_MED for SCHED_DAILY */
  uint16_t daily_minutes[MAX_TIMES_PER_MED]; /* minutes since midnight (0..1439), sorted */
  uint16_t interval_minutes;                 /* for SCHED_INTERVAL (e.g. 480 = 8h) */
  int32_t last_taken;                        /* epoch seconds, 0 if never */
  int32_t last_skipped;                      /* epoch seconds, 0 if never */
  int32_t snooze_until;                      /* epoch seconds, 0 if not snoozed */
  uint8_t auto_snooze_count;                 /* reset on taken/skip/manual snooze */
  int32_t anchor_time;                       /* baseline epoch for never-taken interval meds */
  int32_t dismissed_due;                     /* due time of a dose alerted then timed out/BACK-dismissed
                                                without auto-snooze (Auto-Snooze OFF or capped); 0 = none.
                                                Added in v1.4.1 */
} Medication;

typedef struct {
  uint8_t version;
  AppSettings settings;
  uint8_t num_takers;
  Taker takers[MAX_TAKERS];
  uint8_t num_meds;
  Medication meds[MAX_MEDS];
} AppState;

typedef struct {
  time_t timestamp;
  int32_t cookie;
  uint8_t med_index;
} WakeupSlot;
