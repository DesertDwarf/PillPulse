#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/c/model.h"
#include "../src/c/scheduler.h"

static int g_tests_passed = 0;

static time_t make_utc(int year, int mon, int mday, int hour, int min, int sec) {
  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = year - 1900;
  t.tm_mon = mon - 1;
  t.tm_mday = mday;
  t.tm_hour = hour;
  t.tm_min = min;
  t.tm_sec = sec;
  t.tm_isdst = 0;
  return mktime(&t);
}

static void test_defaults_and_single_user(void) {
  AppState st;
  state_init_defaults(&st);

  assert(st.settings.alarm_type == ALARM_REPEATING);
  assert(st.settings.auto_snooze == 1);
  assert(st.settings.snooze_minutes == 15);
  assert(st.settings.privacy_mode == 0);
  assert(st.settings.max_auto_snooze == 6);
  assert(st.num_takers == 1);
  assert(state_is_multi_user(&st) == false);
  assert(should_show_taker_name(&st) == false);

  /* Add 2nd taker -> multi-user activates */
  st.num_takers = 2;
  st.takers[1].id = 1;
  st.takers[1].active = 1;
  strcpy(st.takers[1].name, "Max (Dog)");
  assert(state_is_multi_user(&st) == true);
  assert(should_show_taker_name(&st) == true);
  assert(strcmp(state_get_taker_name(&st, 1), "Max (Dog)") == 0);

  /* Privacy mode hides taker name even in multi-user mode */
  st.settings.privacy_mode = 1;
  assert(state_is_multi_user(&st) == true);
  assert(should_show_taker_name(&st) == false);

  g_tests_passed++;
  printf("[PASS] test_defaults_and_single_user\n");
}

static void test_privacy_mode_display(void) {
  AppState st;
  state_init_defaults(&st);
  Medication m;
  memset(&m, 0, sizeof(m));
  strcpy(m.name, "Lisinopril");

  char buf[32];
  st.settings.privacy_mode = 0;
  format_med_display_name(&st, &m, buf, sizeof(buf));
  assert(strcmp(buf, "Lisinopril") == 0);

  st.settings.privacy_mode = 1;
  format_med_display_name(&st, &m, buf, sizeof(buf));
  assert(strcmp(buf, "Medication Due") == 0);

  g_tests_passed++;
  printf("[PASS] test_privacy_mode_display\n");
}

static void test_daily_schedule_and_midnight_rollover(void) {
  Medication m;
  memset(&m, 0, sizeof(m));
  m.id = 1;
  m.active = 1;
  m.schedule_type = SCHED_DAILY;
  m.num_times = 2;
  /* Unsorted input to verify sorting */
  m.daily_minutes[0] = 22 * 60; /* 22:00 */
  m.daily_minutes[1] = 8 * 60;  /* 08:00 */
  med_sort_daily_times(&m);
  assert(m.daily_minutes[0] == 480);
  assert(m.daily_minutes[1] == 1320);

  /* At 07:00 -> next due is 08:00 today */
  time_t now_0700 = make_utc(2026, 12, 17, 7, 0, 0);
  time_t due = calc_next_due_time(&m, now_0700);
  assert(due == make_utc(2026, 12, 17, 8, 0, 0));

  /* Taken at 08:02 -> next due is 22:00 today */
  time_t now_0802 = make_utc(2026, 12, 17, 8, 2, 0);
  med_mark_taken(&m, now_0802);
  due = calc_next_due_time(&m, now_0802);
  assert(due == make_utc(2026, 12, 17, 22, 0, 0));

  /* Taken early at 21:45 (within 30m tolerance) -> rolls over to 08:00 tomorrow! */
  time_t now_2145 = make_utc(2026, 12, 17, 21, 45, 0);
  med_mark_taken(&m, now_2145);
  due = calc_next_due_time(&m, now_2145);
  assert(due == make_utc(2026, 12, 18, 8, 0, 0));

  /* At 23:30 with no recent action -> rolls over to 08:00 tomorrow */
  m.last_taken = 0;
  time_t now_2330 = make_utc(2026, 12, 17, 23, 30, 0);
  due = calc_next_due_time(&m, now_2330);
  assert(due == make_utc(2026, 12, 18, 8, 0, 0));

  g_tests_passed++;
  printf("[PASS] test_daily_schedule_and_midnight_rollover\n");
}

static void test_interval_schedule_and_taken_reset(void) {
  Medication m;
  memset(&m, 0, sizeof(m));
  m.id = 2;
  m.active = 1;
  m.schedule_type = SCHED_INTERVAL;
  m.interval_minutes = 480; /* Every 8 hours */

  /* Never taken -> 8h from now */
  time_t t0 = make_utc(2026, 12, 17, 10, 0, 0);
  assert(calc_next_due_time(&m, t0) == t0 + 8 * 3600);

  /* Actually taken late at 10:37 -> next due resets to 10:37 + 8h = 18:37 */
  time_t taken_at = make_utc(2026, 12, 17, 10, 37, 0);
  med_mark_taken(&m, taken_at);
  assert(m.last_taken == (int32_t)taken_at);
  assert(m.snooze_until == 0);
  assert(calc_next_due_time(&m, taken_at) == taken_at + 8 * 3600);

  /* Skip at 18:40 -> next due resets to 18:40 + 8h */
  time_t skip_at = make_utc(2026, 12, 17, 18, 40, 0);
  med_mark_skipped(&m, skip_at);
  assert(calc_next_due_time(&m, skip_at) == skip_at + 8 * 3600);

  g_tests_passed++;
  printf("[PASS] test_interval_schedule_and_taken_reset\n");
}

static void test_snooze_and_auto_snooze_cap(void) {
  AppSettings cfg;
  cfg.alarm_type = ALARM_REPEATING;
  cfg.auto_snooze = 1;
  cfg.snooze_minutes = 15;
  cfg.privacy_mode = 0;
  cfg.max_auto_snooze = 3;

  Medication m;
  memset(&m, 0, sizeof(m));
  m.id = 3;
  m.active = 1;
  m.schedule_type = SCHED_DAILY;
  m.num_times = 1;
  m.daily_minutes[0] = 8 * 60;

  time_t t = make_utc(2026, 12, 17, 8, 0, 0);

  /* 3 allowed auto-snoozes */
  assert(med_auto_snooze(&m, t, &cfg) == true);
  assert(m.auto_snooze_count == 1);
  assert(m.snooze_until == (int32_t)(t + 15 * 60));
  assert(calc_next_due_time(&m, t) == t + 15 * 60);

  t += 15 * 60;
  assert(med_auto_snooze(&m, t, &cfg) == true);
  assert(m.auto_snooze_count == 2);

  t += 15 * 60;
  assert(med_auto_snooze(&m, t, &cfg) == true);
  assert(m.auto_snooze_count == 3);

  /* 4th attempt hits safety cap -> returns false and clears snooze_until */
  t += 15 * 60;
  assert(med_auto_snooze(&m, t, &cfg) == false);
  assert(m.snooze_until == 0);

  /* Manual snooze resets auto_snooze_count */
  med_snooze_manual(&m, t, 20);
  assert(m.auto_snooze_count == 0);
  assert(m.snooze_until == (int32_t)(t + 20 * 60));

  /* Auto-snooze OFF -> returns false immediately */
  cfg.auto_snooze = 0;
  assert(med_auto_snooze(&m, t, &cfg) == false);
  assert(m.snooze_until == 0);

  g_tests_passed++;
  printf("[PASS] test_snooze_and_auto_snooze_cap\n");
}

static void test_wakeup_slots_cap_ordering_and_collisions(void) {
  AppState st;
  state_init_defaults(&st);
  st.num_meds = 12;

  time_t now = make_utc(2026, 12, 17, 7, 0, 0);

  /* Create 12 meds at staggered times, including 2 colliding at 08:00 */
  for (int i = 0; i < 12; i++) {
    Medication *m = &st.meds[i];
    m->id = (uint8_t)(i + 1);
    m->active = 1;
    m->schedule_type = SCHED_DAILY;
    m->num_times = 1;
    if (i == 0 || i == 1) {
      m->daily_minutes[0] = 8 * 60; /* Exact collision: both at 08:00 */
    } else {
      /* Reverse order to verify chronological sorting */
      m->daily_minutes[0] = (uint16_t)((20 - i) * 60);
    }
  }

  WakeupSlot slots[MAX_WAKEUP_SLOTS];
  size_t count = plan_wakeup_slots(&st, now, slots, MAX_WAKEUP_SLOTS);

  /* Must cap at MAX_WAKEUP_SLOTS (8) */
  assert(count == MAX_WAKEUP_SLOTS);

  /* Verify strictly chronological ordering with >= 60s gap between every slot */
  for (size_t i = 1; i < count; i++) {
    assert(slots[i].timestamp - slots[i - 1].timestamp >= 60);
  }
  /* First slot must be 08:00 (grouped collision) */
  assert(slots[0].timestamp == make_utc(2026, 12, 17, 8, 0, 0));

  /* Verify find_due_med_index prefers cookie */
  assert(find_due_med_index(&st, make_utc(2026, 12, 17, 8, 0, 5), 2) == 1);

  g_tests_passed++;
  printf("[PASS] test_wakeup_slots_cap_ordering_and_collisions\n");
}


static void test_dark_mode_default_and_toggle(void) {
  AppState st;
  state_init_defaults(&st);
  assert(st.settings.dark_mode == 1); /* default = Dark */
  assert(st.version == 3);

  st.settings.dark_mode = 0; /* Light */
  assert(st.settings.dark_mode == 0);
  st.settings.dark_mode = 1; /* back to Dark */
  assert(st.settings.dark_mode == 1);

  /* Toggling theme must not disturb other defaults */
  assert(st.settings.alarm_type == ALARM_REPEATING);
  assert(st.settings.auto_snooze == 1);
  assert(st.settings.snooze_minutes == 15);

  /* v1 storage layout (no dark_mode) differs in size from v2 so migration can detect it */
  printf("  sizeof(AppSettings) = %u\n", (unsigned)sizeof(AppSettings));

  g_tests_passed++;
  printf("[PASS] test_dark_mode_default_and_toggle\n");
}


static void test_button_mapping(void) {
  AppState st;
  state_init_defaults(&st);
  AppSettings *s = &st.settings;

  /* Default = default: UP=Snooze, SELECT=Skip, DOWN=Taken */
  assert(s->btn_up == BTN_ACTION_SNOOZE);
  assert(s->btn_select == BTN_ACTION_SKIP);
  assert(s->btn_down == BTN_ACTION_TAKEN);
  settings_sanitize_buttons(s);
  assert(s->btn_up == BTN_ACTION_SNOOZE && s->btn_select == BTN_ACTION_SKIP && s->btn_down == BTN_ACTION_TAKEN);

  /* Every valid permutation is preserved */
  const uint8_t perms[6][3] = {{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
  for (int i = 0; i < 6; i++) {
    s->btn_up = perms[i][0]; s->btn_select = perms[i][1]; s->btn_down = perms[i][2];
    settings_sanitize_buttons(s);
    assert(s->btn_up == perms[i][0] && s->btn_select == perms[i][1] && s->btn_down == perms[i][2]);
    assert(settings_action_for_button(s, 0) == perms[i][0]);
    assert(settings_action_for_button(s, 1) == perms[i][1]);
    assert(settings_action_for_button(s, 2) == perms[i][2]);
  }

  /* Duplicates fall back to default */
  const uint8_t dups[][3] = {{0,0,2},{1,1,1},{2,0,2},{0,1,1}};
  for (int i = 0; i < 4; i++) {
    s->btn_up = dups[i][0]; s->btn_select = dups[i][1]; s->btn_down = dups[i][2];
    settings_sanitize_buttons(s);
    assert(s->btn_up == BTN_ACTION_SNOOZE && s->btn_select == BTN_ACTION_SKIP && s->btn_down == BTN_ACTION_TAKEN);
  }

  /* Out-of-range values fall back to default */
  s->btn_up = 3; s->btn_select = 1; s->btn_down = 2;
  settings_sanitize_buttons(s);
  assert(s->btn_up == BTN_ACTION_SNOOZE && s->btn_select == BTN_ACTION_SKIP && s->btn_down == BTN_ACTION_TAKEN);
  s->btn_up = 255; s->btn_select = 0; s->btn_down = 1;
  settings_sanitize_buttons(s);
  assert(s->btn_up == BTN_ACTION_SNOOZE && s->btn_select == BTN_ACTION_SKIP && s->btn_down == BTN_ACTION_TAKEN);

  /* Storage version bumped to 3 */
  assert(PILLPULSE_STORAGE_VERSION == 3);

  g_tests_passed++;
  printf("[PASS] test_button_mapping\n");
}


static void test_next_snooze_minutes(void) {
  assert(next_snooze_minutes(5) == 10);
  assert(next_snooze_minutes(10) == 15);
  assert(next_snooze_minutes(15) == 20);
  assert(next_snooze_minutes(20) == 30);
  assert(next_snooze_minutes(30) == 60);
  assert(next_snooze_minutes(60) == 5);
  /* Off-preset values advance to the next larger preset */
  assert(next_snooze_minutes(0) == 5);
  assert(next_snooze_minutes(7) == 10);
  assert(next_snooze_minutes(45) == 60);
  assert(next_snooze_minutes(90) == 5);
  /* Full cycle returns to start */
  uint8_t v = 15;
  for (int i = 0; i < 6; i++) v = next_snooze_minutes(v);
  assert(v == 15);
  g_tests_passed++;
  printf("[PASS] test_next_snooze_minutes\n");
}


static void test_coscheduled_meds_and_near_due_clamping(void) {
  AppState st;
  state_init_defaults(&st);
  st.num_meds = 2;

  /* Med A and Med B both scheduled at 08:00 */
  for (uint8_t i = 0; i < 2; i++) {
    st.meds[i].id = i + 1;
    st.meds[i].active = 1;
    st.meds[i].schedule_type = SCHED_DAILY;
    st.meds[i].num_times = 1;
    st.meds[i].daily_minutes[0] = 8 * 60;
  }

  /* At 08:00:05, Med A is marked Taken; Med B is still due at 08:00:00 */
  time_t now = make_utc(2026, 12, 17, 8, 0, 5);
  med_mark_taken(&st.meds[0], now);

  /* find_due_med_index must chain directly into Med B (index 1) */
  assert(find_due_med_index(&st, now, 0) == 1);

  /* plan_wakeup_slots must NOT drop Med B; it clamps Med B to now + 60s */
  WakeupSlot slots[MAX_WAKEUP_SLOTS];
  size_t count = plan_wakeup_slots(&st, now, slots, MAX_WAKEUP_SLOTS);
  assert(count == 2);
  assert(slots[0].med_index == 1);
  assert(slots[0].timestamp == now + 60);
  assert(slots[1].med_index == 0);
  assert(slots[1].timestamp == make_utc(2026, 12, 18, 8, 0, 0));

  /* Opening app 30s before due time (07:59:30) must also clamp to now + 60s, not drop */
  AppState st2;
  state_init_defaults(&st2);
  st2.num_meds = 1;
  st2.meds[0].id = 1;
  st2.meds[0].active = 1;
  st2.meds[0].schedule_type = SCHED_DAILY;
  st2.meds[0].num_times = 1;
  st2.meds[0].daily_minutes[0] = 8 * 60;
  time_t t_before = make_utc(2026, 12, 17, 7, 59, 30);
  size_t c2 = plan_wakeup_slots(&st2, t_before, slots, MAX_WAKEUP_SLOTS);
  assert(c2 == 1);
  assert(slots[0].timestamp == t_before + 60);

  g_tests_passed++;
  printf("[PASS] test_coscheduled_meds_and_near_due_clamping\n");
}

static void test_interval_anchor_does_not_slide_forward(void) {
  Medication m;
  memset(&m, 0, sizeof(m));
  m.id = 5;
  m.active = 1;
  m.schedule_type = SCHED_INTERVAL;
  m.interval_minutes = 480; /* Every 8h */

  /* Created/synced at 10:00 -> anchor_time = 10:00, last_taken remains 0 */
  time_t t_create = make_utc(2026, 12, 17, 10, 0, 0);
  med_ensure_interval_anchor(&m, t_create);
  assert(m.anchor_time == (int32_t)t_create);
  assert(m.last_taken == 0);
  assert(calc_next_due_time(&m, t_create) == make_utc(2026, 12, 17, 18, 0, 0));

  /* Launching app 3 hours later at 13:00 must NOT slide due time to 21:00 */
  time_t t_later = make_utc(2026, 12, 17, 13, 0, 0);
  med_ensure_interval_anchor(&m, t_later);
  assert(m.anchor_time == (int32_t)t_create);
  assert(calc_next_due_time(&m, t_later) == make_utc(2026, 12, 17, 18, 0, 0));

  /* Once taken at 18:15, next due shifts to 18:15 + 8h = 02:15 next day */
  time_t t_taken = make_utc(2026, 12, 17, 18, 15, 0);
  med_mark_taken(&m, t_taken);
  assert(calc_next_due_time(&m, t_taken) == make_utc(2026, 12, 18, 2, 15, 0));

  g_tests_passed++;
  printf("[PASS] test_interval_anchor_does_not_slide_forward\n");
}

static void test_missed_dose_allows_later_same_day_wakeup(void) {
  AppState st;
  state_init_defaults(&st);
  st.settings.auto_snooze = 0; /* Auto-Snooze OFF */
  st.num_meds = 1;
  st.meds[0].id = 1;
  st.meds[0].active = 1;
  st.meds[0].schedule_type = SCHED_DAILY;
  st.meds[0].num_times = 2;
  st.meds[0].daily_minutes[0] = 8 * 60;  /* 08:00 */
  st.meds[0].daily_minutes[1] = 20 * 60; /* 20:00 */
  /* Taken yesterday evening so last_handled > 0 puts missed 08:00 in 1h overdue window */
  st.meds[0].last_taken = (int32_t)make_utc(2026, 12, 16, 20, 0, 0);

  /* At 08:15 (missed 08:00 by 15m, sitting in overdue window): UI still sees 08:00 overdue,
     but plan_wakeup_slots MUST schedule today's 20:00 dose instead of skipping the med! */
  time_t now = make_utc(2026, 12, 17, 8, 15, 0);
  assert(calc_next_due_time(&st.meds[0], now) == make_utc(2026, 12, 17, 8, 0, 0));

  WakeupSlot slots[MAX_WAKEUP_SLOTS];
  size_t count = plan_wakeup_slots(&st, now, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == make_utc(2026, 12, 17, 20, 0, 0));

  /* Same when Auto-Snooze is ON but cap reached right after 08:00 */
  st.settings.auto_snooze = 1;
  st.settings.max_auto_snooze = 3;
  st.meds[0].auto_snooze_count = 3;
  st.meds[0].snooze_until = 0;
  time_t now_cap = make_utc(2026, 12, 17, 8, 1, 0);
  count = plan_wakeup_slots(&st, now_cap, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == make_utc(2026, 12, 17, 20, 0, 0));

  g_tests_passed++;
  printf("[PASS] test_missed_dose_allows_later_same_day_wakeup\n");
}

static void test_format_due_label_multiday_and_expired_snooze(void) {
  Medication m;
  memset(&m, 0, sizeof(m));
  m.active = 1;
  char buf[48];
  time_t now = make_utc(2026, 12, 17, 10, 0, 0);

  /* Same day */
  format_due_label(&m, make_utc(2026, 12, 17, 14, 30, 0), now, true, buf, sizeof(buf));
  assert(strcmp(buf, "14:30") == 0);

  /* Tomorrow */
  format_due_label(&m, make_utc(2026, 12, 18, 8, 0, 0), now, true, buf, sizeof(buf));
  assert(strcmp(buf, "Tmrw 08:00") == 0);

  /* 2 days out -> "In 2d 08:00", NOT "Tmrw" */
  format_due_label(&m, make_utc(2026, 12, 19, 8, 0, 0), now, true, buf, sizeof(buf));
  assert(strcmp(buf, "In 2d 08:00") == 0);

  /* 5 days out -> "In 5d 10:00" */
  format_due_label(&m, make_utc(2026, 12, 22, 10, 0, 0), now, true, buf, sizeof(buf));
  assert(strcmp(buf, "In 5d 10:00") == 0);

  /* Active future snooze */
  m.snooze_until = (int32_t)make_utc(2026, 12, 17, 10, 15, 0);
  format_due_label(&m, (time_t)m.snooze_until, now, true, buf, sizeof(buf));
  assert(strcmp(buf, "Snoozed 10:15") == 0);

  /* Expired snooze -> "Overdue (09:45)", NOT "Snoozed 09:45" */
  m.snooze_until = (int32_t)make_utc(2026, 12, 17, 9, 45, 0);
  format_due_label(&m, (time_t)m.snooze_until, now, true, buf, sizeof(buf));
  assert(strcmp(buf, "Overdue (09:45)") == 0);

  /* Regular due now */
  m.snooze_until = 0;
  format_due_label(&m, make_utc(2026, 12, 17, 9, 55, 0), now, true, buf, sizeof(buf));
  assert(strcmp(buf, "Due now (09:55)") == 0);

  g_tests_passed++;
  printf("[PASS] test_format_due_label_multiday_and_expired_snooze\n");
}


static void add_daily_0800(Medication *m, uint8_t id) {
  memset(m, 0, sizeof(*m));
  m->id = id;
  m->active = 1;
  m->schedule_type = SCHED_DAILY;
  m->num_times = 1;
  m->daily_minutes[0] = 8 * 60;
}

static void test_autosnooze_off_dismissed_dose_not_realerted(void) {
  AppState st;
  WakeupSlot slots[MAX_WAKEUP_SLOTS];
  time_t due_0800 = make_utc(2026, 12, 17, 8, 0, 0);

  /* Single med, Auto-Snooze OFF, alert timed out / BACK-dismissed at 08:00:20 */
  state_init_defaults(&st);
  st.settings.auto_snooze = 0;
  st.num_meds = 1;
  add_daily_0800(&st.meds[0], 1);
  time_t t_dismiss = make_utc(2026, 12, 17, 8, 0, 20);
  med_mark_alert_dismissed(&st.meds[0], t_dismiss);
  assert(st.meds[0].dismissed_due == (int32_t)due_0800);
  assert(med_alert_dismissed(&st.meds[0], t_dismiss));

  for (int min = 1; min <= 4; min++) {
    time_t now = make_utc(2026, 12, 17, 8, min, 0);
    size_t count = plan_wakeup_slots(&st, now, slots, MAX_WAKEUP_SLOTS);
    assert(count == 1);
    /* Must NOT re-clamp into now + 60s; next dose is tomorrow 08:00 */
    assert(slots[0].timestamp == make_utc(2026, 12, 18, 8, 0, 0));
    assert(find_due_med_index(&st, now, 0) == -1);
    assert(find_due_med_index(&st, now, 1) == -1);
  }

  /* Next day's 08:00 dose is a different occurrence: dismissal no longer applies */
  time_t tmrw_before = make_utc(2026, 12, 18, 7, 59, 30);
  assert(!med_alert_dismissed(&st.meds[0], tmrw_before));
  size_t c2 = plan_wakeup_slots(&st, tmrw_before, slots, MAX_WAKEUP_SLOTS);
  assert(c2 == 1 && slots[0].timestamp == tmrw_before + 60);

  /* Marking Taken clears the dismissal marker */
  med_mark_taken(&st.meds[0], t_dismiss);
  assert(st.meds[0].dismissed_due == 0);

  /* Two co-scheduled meds at 08:00, Auto-Snooze OFF: Med A timed out at 08:00:20.
     Med B (not yet alerted) must still be scheduled, and chaining must pick B. */
  state_init_defaults(&st);
  st.settings.auto_snooze = 0;
  st.num_meds = 2;
  add_daily_0800(&st.meds[0], 1);
  add_daily_0800(&st.meds[1], 2);
  med_mark_alert_dismissed(&st.meds[0], t_dismiss);
  time_t now2 = make_utc(2026, 12, 17, 8, 0, 25);
  assert(find_due_med_index(&st, now2, 0) == 1);
  assert(find_due_med_index(&st, now2, 1) == 1); /* cookie pointing at dismissed A falls through */
  size_t c3 = plan_wakeup_slots(&st, now2, slots, MAX_WAKEUP_SLOTS);
  assert(c3 >= 1);
  assert(slots[0].med_index == 1);
  assert(slots[0].timestamp == now2 + 60);

  /* Med B then answered (Taken): both move on to tomorrow, no re-alert of A */
  med_mark_taken(&st.meds[1], make_utc(2026, 12, 17, 8, 1, 30));
  time_t now3 = make_utc(2026, 12, 17, 8, 1, 35);
  assert(find_due_med_index(&st, now3, 0) == -1);
  size_t c4 = plan_wakeup_slots(&st, now3, slots, MAX_WAKEUP_SLOTS);
  for (size_t i = 0; i < c4; i++) assert(slots[i].timestamp >= make_utc(2026, 12, 18, 8, 0, 0));

  /* Both unanswered and dismissed: nothing re-alerts before tomorrow */
  state_init_defaults(&st);
  st.settings.auto_snooze = 0;
  st.num_meds = 2;
  add_daily_0800(&st.meds[0], 1);
  add_daily_0800(&st.meds[1], 2);
  med_mark_alert_dismissed(&st.meds[0], t_dismiss);
  med_mark_alert_dismissed(&st.meds[1], make_utc(2026, 12, 17, 8, 1, 45));
  time_t now4 = make_utc(2026, 12, 17, 8, 2, 0);
  assert(find_due_med_index(&st, now4, 0) == -1);
  size_t c5 = plan_wakeup_slots(&st, now4, slots, MAX_WAKEUP_SLOTS);
  assert(c5 == 1 && slots[0].timestamp == make_utc(2026, 12, 18, 8, 0, 0));

  /* Auto-Snooze ON but capped, dismissed: same behavior */
  st.settings.auto_snooze = 1;
  st.settings.max_auto_snooze = 2;
  st.meds[0].auto_snooze_count = 2;
  st.meds[1].auto_snooze_count = 2;
  size_t c6 = plan_wakeup_slots(&st, now4, slots, MAX_WAKEUP_SLOTS);
  assert(c6 == 1 && slots[0].timestamp == make_utc(2026, 12, 18, 8, 0, 0));

  g_tests_passed++;
  printf("[PASS] test_autosnooze_off_dismissed_dose_not_realerted\n");
}

static void test_missed_interval_schedules_next_interval(void) {
  AppState st;
  WakeupSlot slots[MAX_WAKEUP_SLOTS];
  time_t anchor = make_utc(2026, 12, 17, 0, 0, 0);
  time_t due = anchor + 8 * 3600; /* 08:00 */

  /* Auto-Snooze OFF: interval dose due 08:00 alerted and dismissed at 08:00:20 */
  state_init_defaults(&st);
  st.settings.auto_snooze = 0;
  st.num_meds = 1;
  Medication *m = &st.meds[0];
  memset(m, 0, sizeof(*m));
  m->id = 1; m->active = 1;
  m->schedule_type = SCHED_INTERVAL;
  m->interval_minutes = 480;
  m->anchor_time = (int32_t)anchor;
  time_t t_dismiss = make_utc(2026, 12, 17, 8, 0, 20);
  med_mark_alert_dismissed(m, t_dismiss);
  assert(m->dismissed_due == (int32_t)due);

  time_t now = make_utc(2026, 12, 17, 8, 2, 0);
  size_t count = plan_wakeup_slots(&st, now, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == due + 8 * 3600); /* 16:00 */

  /* Auto-Snooze ON but capped, dismissed */
  st.settings.auto_snooze = 1;
  st.settings.max_auto_snooze = 3;
  m->auto_snooze_count = 3;
  count = plan_wakeup_slots(&st, now, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == due + 8 * 3600);

  /* Not dismissed but missed past the fresh window (e.g. watch was off): still schedules next */
  m->dismissed_due = 0;
  m->auto_snooze_count = 0;
  st.settings.auto_snooze = 0;
  time_t later = make_utc(2026, 12, 17, 8, 30, 0);
  count = plan_wakeup_slots(&st, later, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == due + 8 * 3600);

  /* Many intervals missed: advances to the first grid step >= now + 60 */
  time_t much_later = make_utc(2026, 12, 18, 9, 0, 0);
  count = plan_wakeup_slots(&st, much_later, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == due + 4 * 8 * 3600); /* 12-18 16:00 */

  /* Unalerted interval dose within the fresh window still clamps to now + 60 (alerts once) */
  time_t fresh = make_utc(2026, 12, 17, 8, 1, 0);
  count = plan_wakeup_slots(&st, fresh, slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == fresh + 60);

  /* Taken after a miss resets from the taken time as before */
  med_mark_taken(m, make_utc(2026, 12, 17, 9, 0, 0));
  assert(m->dismissed_due == 0);
  count = plan_wakeup_slots(&st, make_utc(2026, 12, 17, 9, 0, 5), slots, MAX_WAKEUP_SLOTS);
  assert(count == 1);
  assert(slots[0].timestamp == make_utc(2026, 12, 17, 17, 0, 0));

  /* --- v1.4.1 blocker: later interval grid occurrences must actually alert --- */
  for (int mode = 0; mode < 2; mode++) {
    state_init_defaults(&st);
    st.num_meds = 1;
    m = &st.meds[0];
    memset(m, 0, sizeof(*m));
    m->id = 1; m->active = 1;
    m->schedule_type = SCHED_INTERVAL;
    m->interval_minutes = 480;
    m->anchor_time = (int32_t)anchor;
    if (mode == 0) {
      st.settings.auto_snooze = 0; /* Auto-Snooze OFF */
    } else {
      st.settings.auto_snooze = 1; /* Auto-Snooze ON but capped */
      st.settings.max_auto_snooze = 3;
      m->auto_snooze_count = 3;
    }
    time_t t1600 = due + 8 * 3600;
    time_t t0000 = due + 16 * 3600;

    /* 08:00 alert dismissed */
    med_mark_alert_dismissed(m, make_utc(2026, 12, 17, 8, 0, 20));
    assert(m->dismissed_due == (int32_t)due);
    assert(find_due_med_index(&st, make_utc(2026, 12, 17, 8, 1, 0), 0) == -1);
    assert(find_due_med_index(&st, make_utc(2026, 12, 17, 8, 1, 0), 1) == -1);
    assert(find_due_med_index(&st, make_utc(2026, 12, 17, 15, 59, 0), 0) == -1);
    count = plan_wakeup_slots(&st, make_utc(2026, 12, 17, 8, 1, 0), slots, MAX_WAKEUP_SLOTS);
    assert(count == 1 && slots[0].timestamp == t1600);
    /* Reschedule within 60s before 16:00 must keep the 16:00 wakeup (clamped) */
    time_t before1600 = t1600 - 30;
    count = plan_wakeup_slots(&st, before1600, slots, MAX_WAKEUP_SLOTS);
    assert(count == 1 && slots[0].timestamp == before1600 + 60);

    /* 16:00:05 wakeup must find the med */
    time_t at1600 = t1600 + 5;
    assert(find_due_med_index(&st, at1600, 1) == 0);
    assert(find_due_med_index(&st, at1600, 0) == 0);
    if (mode == 1) {
      med_begin_alert(m, at1600);
      assert(m->auto_snooze_count == 0); /* fresh auto-snooze budget for new occurrence */
      m->auto_snooze_count = 3;         /* ...then capped again at 16:00 */
    }

    /* 16:00 also dismissed */
    med_mark_alert_dismissed(m, at1600 + 15);
    assert(m->dismissed_due == (int32_t)t1600);
    assert(find_due_med_index(&st, t1600 + 60, 0) == -1);
    assert(find_due_med_index(&st, t0000 - 60, 0) == -1);
    count = plan_wakeup_slots(&st, t1600 + 60, slots, MAX_WAKEUP_SLOTS);
    assert(count == 1 && slots[0].timestamp == t0000);

    /* 00:00:05 next day fires */
    assert(find_due_med_index(&st, t0000 + 5, 1) == 0);
    /* Once taken, normal interval behaviour resumes */
    med_mark_taken(m, t0000 + 30);
    assert(m->dismissed_due == 0);
  }

  g_tests_passed++;
  printf("[PASS] test_missed_interval_schedules_next_interval\n");
}

int main(void) {
  setenv("TZ", "UTC", 1);
  tzset();

  test_defaults_and_single_user();
  test_privacy_mode_display();
  test_daily_schedule_and_midnight_rollover();
  test_interval_schedule_and_taken_reset();
  test_snooze_and_auto_snooze_cap();
  test_wakeup_slots_cap_ordering_and_collisions();
  test_dark_mode_default_and_toggle();
  test_button_mapping();
  test_next_snooze_minutes();
  test_coscheduled_meds_and_near_due_clamping();
  test_interval_anchor_does_not_slide_forward();
  test_missed_dose_allows_later_same_day_wakeup();
  test_format_due_label_multiday_and_expired_snooze();
  test_autosnooze_off_dismissed_dose_not_realerted();
  test_missed_interval_schedules_next_interval();

  printf("ALL %d TEST SUITES PASSED!\n", g_tests_passed);
  return 0;
}
