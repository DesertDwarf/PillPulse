# PillPulse — Pebble Appstore Listing

- **App Name:** PillPulse
- **Version:** 1.4.1
- **Type:** Watchapp
- **Category:** Health & Fitness
- **Platforms:** emery (Pebble Time 2), gabbro, flint, basalt, chalk, diorite, aplite
- **Package:** ../releases/pillpulse.pbw

## Assets

| Asset | File | Size (px) |
|---|---|---|
| Large icon | icon_large_144x144.png | 144×144 |
| Small icon | icon_small_80x80.png | 80×80 |
| Banner | banner_720x320.png | 720×320 |
| Screenshots | screenshots/emery_1_schedule.png, emery_2_alert.png, emery_3_settings.png, emery_4_light.png | 200×228 |
| Screenshots | screenshots/basalt_*, aplite_*, diorite_*, flint_* (_1_schedule, _2_detail) | 144×168 |
| Screenshots | screenshots/chalk_1_schedule.png, chalk_2_detail.png | 180×180 |
| Screenshots | screenshots/gabbro_1_schedule.png, gabbro_2_detail.png | 260×260 |

## Description (plain text)

PillPulse keeps your pills and doses on schedule, right on your wrist.

Never miss a dose again. PillPulse buzzes your Pebble when it's time for a medication, vitamin, or supplement, and keeps working even when your phone is out of reach.

OFFLINE REMINDERS
- Reminders are scheduled on the watch itself, so they fire without a phone connection.
- Store up to 16 medications.

ALARM-STYLE ALERTS
- Choose a repeating alarm that buzzes for about 14 seconds, or a single buzz.
- If you don't answer, Auto-Snooze can remind you again after your snooze length. A safety limit stops it from repeating forever.
- Pick a snooze length of 5, 10, 15, 20, 30, or 60 minutes.

BUTTONS YOUR WAY
- By default, the top button snoozes, the middle button skips, and the bottom button marks the dose as taken.
- Prefer a different layout? Assign Snooze, Skip, and Taken to any button in the phone settings page. The on-screen icons update to match.

FLEXIBLE SCHEDULES
- Set fixed daily times, up to 4 per medication.
- Or use interval schedules, such as every 8 or 12 hours. The next dose is counted from the time you actually took it.

MADE TO BE EASY TO READ
- Dark Mode by default, with a Light Mode option.
- Give each medication one of 5 pill shapes and 8 colors.

PRIVACY AND TIMELINE
- Privacy Mode shows "Medication Due" instead of the medication name.
- Timeline Pins are off by default. Turn them on to see upcoming doses in your Pebble Timeline. When you enable them, the Pebble phone app will ask for permission to add pins to your timeline.

SETTINGS ON YOUR WRIST
- Change theme, alarm type, auto-snooze, snooze length, and privacy mode directly on the watch.
- Use Test Alert on the watch to try the alarm and buttons anytime.

FOR YOU, YOUR FAMILY, OR YOUR PETS
- PillPulse is a simple single-person app by default.
- Add family members or pets in the phone settings page, and their names appear on reminders.

Set up medications in the PillPulse settings page in the Pebble phone app. After that, everything runs on your watch.

## Release Notes (v1.4.1 — 2026-12-17)

Missed-dose scheduling fixes:

- With Auto-Snooze off (or at its safety cap), a dose alert that times out or is dismissed with Back is no longer re-alerted during the following few minutes.
- When two medications share the same time and the first goes unanswered, the second medication's alert now still fires instead of being held back.
- Missed interval medications (Auto-Snooze off or capped) now keep scheduling their next interval reminder automatically instead of stopping until the dose is marked Taken or Skipped.

## Release Notes (v1.4.0 — 2026-12-17)

Reliability, Pebble Time Round / Pebble Time stability, and UI polish release:

- Co-scheduled medications (<60s apart) now chain directly into the next due alert and clamp near-due wakeups so no dose is ever dropped.
- Pressing Back on a wakeup alert now auto-snoozes (when enabled) and always reschedules upcoming wakeups.
- On-watch Settings changes now sync back to the phone configuration page automatically.
- Interval medications now anchor their initial baseline timestamp so never-taken doses don't slide forward on launch.
- Hardened phone-to-watch AppMessage sync: failed retries abort without committing, and the watch verifies all medication indices arrived before saving.
- Fixed a Pebble OS 4.3 capsule rendering fault affecting Pebble Time Round (chalk) and Pebble Time (basalt).
- Improved missed-dose same-day scheduling, multi-day & expired-snooze labels, wakeup collision retries, and stale Timeline Pin cleanup.
- Watch & phone UI polish: compact button legends with zero truncation or round-bezel clipping, cleaner teardrop & white capsule icons, transparent launcher icon, sectioned Watch/Phone Settings, and larger mobile touch targets.

## Quick Publish Steps

### Option A: Developer Dashboard (Repebble / Rebble Developer Portal)
1. Sign in to the developer dashboard and create a new app (or open PillPulse if it already exists).
2. Set the name to PillPulse, the type to Watchapp, and the category to Health & Fitness.
3. Upload releases/pillpulse.pbw as the release, and paste the description and release notes above.
4. Upload icon_large_144x144.png and icon_small_80x80.png as the icons, and banner_720x320.png as the banner.
5. Upload the screenshots from screenshots/ for each platform (all 7 platforms included).
6. Review the listing preview, then submit for publishing.

### Option B: Command line
    cd PillPulse
    pebble login
    pebble publish --pbw releases/pillpulse.pbw \
      --name "PillPulse" --category "Health & Fitness" \
      --description "$(cat store-assets/listing-description.txt)" \
      --release-notes "v1.4.1 (2026-12-17): Missed-dose scheduling fixes (no re-alerts with Auto-Snooze off, co-scheduled meds still alert, missed interval meds keep reminding). v1.4.0 (2026-12-17): Co-scheduled alert chaining, Back-button reschedule fix, watch-to-phone settings sync, interval anchors, chalk/basalt capsule crash fix, and watch/phone UI polish." \
      --icon-large store-assets/icon_large_144x144.png \
      --icon-small store-assets/icon_small_80x80.png \
      --screenshots store-assets/screenshots/*.png

These flags were checked against `pebble publish --help` in the installed pebble-tool. There is no banner flag, so upload banner_720x320.png in the Developer Dashboard. Without `--is-published`, the release is created as not visible. Review it in the dashboard before making it public.
