<p align="center">
  <img src="store-assets/banner_720x320.png" alt="PillPulse — Offline Pill &amp; Dose Alarms for Pebble" width="720">
</p>

# PillPulse

**PillPulse v1.4.1** by Ric Fischer is an offline-first medication reminder watchapp for Pebble. It buzzes your watch when it's time for a medication, vitamin, or supplement, and keeps working even when your phone is out of reach, because reminders are scheduled on the watch itself.

It was built first for **Pebble Time 2** and supports all seven current Pebble platforms.

**[Install PillPulse on the Pebble Appstore](https://apps.repebble.com/a3d6142dd5054e8f826b5358)**

## Features

- **Offline reminders.** Doses are scheduled with the Pebble Wakeup API on the watch, so alerts fire without a phone connection. Stores up to 16 medications.
- **Flexible schedules.** Fixed daily times (up to 4 per medication) or interval schedules such as every 8 or 12 hours. For interval medications, the next dose is counted from the time you actually took it.
- **Alarm-style alerts.**
  - *Repeating alarm* (default): a strong vibration pattern that repeats for about 14 seconds until you answer. Any button press stops the vibration.
  - *Single buzz*: an optional single double-pulse alert.
- **Auto-Snooze if missed** (default on). An unanswered alert is snoozed automatically and reminds you again after your snooze length. A configurable safety cap (default 6) stops it from repeating forever.
- **Snooze length.** 5, 10, 15, 20, 30, or 60 minutes (default 15).
- **Alert buttons your way.** By default the top button snoozes, the middle button skips, and the bottom button marks the dose as taken. In the phone settings page you can assign Snooze, Skip, and Taken to any button; the action bar icons and on-screen hint update to match.
- **On-watch Settings.** Change theme, alarm type, auto-snooze, snooze length, and privacy mode directly on the watch. Changes sync back to the phone settings page.
- **Built-in Test Alert.** Choose **Test Alert** in the watch menu to try the alarm and buttons at any time.
- **Dark and Light themes.** Dark by default, with a Light option.
- **Colorful pill icons.** 5 shapes (round, oval, capsule, drop, shield) in 8 colors, with monochrome fallbacks on black-and-white watches.
- **Privacy Mode.** Shows "Medication Due" instead of the medication name, and hides taker names, on alerts, lists, and Timeline pins.
- **Timeline pins (opt-in, off by default).** When enabled, upcoming doses appear as pins in your Pebble Timeline.
- **For you, your family, or your pets.** A simple single-person app by default; add family members or pets (up to 6) in the phone settings page and their names appear on reminders.
- **Self-contained phone settings page.** Medications and settings are configured from a settings page served by the app itself in the Pebble phone app.

## Screenshots

Pebble Time 2 (`emery`):

| Schedule | Alert | On-watch Settings | Light theme |
|---|---|---|---|
| <img src="store-assets/screenshots/emery_1_schedule.png" alt="Upcoming doses list" width="160"> | <img src="store-assets/screenshots/emery_2_alert.png" alt="Test Alert screen" width="160"> | <img src="store-assets/screenshots/emery_3_settings.png" alt="Watch Settings screen" width="160"> | <img src="store-assets/screenshots/emery_4_light.png" alt="Upcoming doses in Light theme" width="160"> |

All platforms:

| Platform | Watch | Screenshots |
|---|---|---|
| `emery` | Pebble Time 2 | [`emery_1_schedule.png`](store-assets/screenshots/emery_1_schedule.png), [`emery_2_alert.png`](store-assets/screenshots/emery_2_alert.png), [`emery_3_settings.png`](store-assets/screenshots/emery_3_settings.png), [`emery_4_light.png`](store-assets/screenshots/emery_4_light.png) |
| `gabbro` | Pebble Round 2 | [`gabbro_1_schedule.png`](store-assets/screenshots/gabbro_1_schedule.png), [`gabbro_2_detail.png`](store-assets/screenshots/gabbro_2_detail.png) |
| `flint` | Pebble 2 Duo | [`flint_1_schedule.png`](store-assets/screenshots/flint_1_schedule.png), [`flint_2_detail.png`](store-assets/screenshots/flint_2_detail.png) |
| `basalt` | Pebble Time, Pebble Time Steel | [`basalt_1_schedule.png`](store-assets/screenshots/basalt_1_schedule.png), [`basalt_2_detail.png`](store-assets/screenshots/basalt_2_detail.png) |
| `chalk` | Pebble Time Round | [`chalk_1_schedule.png`](store-assets/screenshots/chalk_1_schedule.png), [`chalk_2_detail.png`](store-assets/screenshots/chalk_2_detail.png) |
| `diorite` | Pebble 2 | [`diorite_1_schedule.png`](store-assets/screenshots/diorite_1_schedule.png), [`diorite_2_detail.png`](store-assets/screenshots/diorite_2_detail.png) |
| `aplite` | Pebble Classic, Pebble Steel | [`aplite_1_schedule.png`](store-assets/screenshots/aplite_1_schedule.png), [`aplite_2_detail.png`](store-assets/screenshots/aplite_2_detail.png) |

## Supported Pebble models

| Platform | Watch | Display |
|---|---|---|
| `emery` | Pebble Time 2 | 200×228 color |
| `gabbro` | Pebble Round 2 | 260×260 round color |
| `flint` | Pebble 2 Duo | 144×168 black and white |
| `basalt` | Pebble Time, Pebble Time Steel | 144×168 color |
| `chalk` | Pebble Time Round | 180×180 round color |
| `diorite` | Pebble 2 | 144×168 black and white |
| `aplite` | Pebble Classic, Pebble Steel | 144×168 black and white |

## Privacy

PillPulse keeps your data on your watch and phone.

- No accounts and no sign-in.
- No cloud storage, no analytics, and no tracking.
- Medications, people/pets, and settings are stored locally in the watch's persistent storage and in the Pebble phone app's local storage.
- The only network feature is the optional **Timeline Pins** setting, which is **off by default**. If you turn it on, the Pebble phone app asks for permission, and PillPulse sends your upcoming doses to the Pebble Timeline service so they appear in your timeline. When it is off, PillPulse never requests Timeline access.

## Install

### Pebble Appstore

Install directly from the [Pebble Appstore listing](https://apps.repebble.com/a3d6142dd5054e8f826b5358), then open PillPulse's settings from the Pebble phone app to add your medications.

### Sideload the release

Download [`releases/pillpulse.pbw`](releases/pillpulse.pbw) and open it with the Pebble phone app (or install it with the Pebble command-line tools: `pebble install releases/pillpulse.pbw`). Then open PillPulse's settings from the Pebble phone app to add your medications.

### Build from source

You need the [Pebble SDK](https://developer.repebble.com/) and its `pebble` command-line tool.

```bash
git clone https://github.com/DesertDwarf/PillPulse.git
cd PillPulse
pebble build
```

The built bundle for all seven platforms is written to `build/pillpulse.pbw`.

### Run the tests

The scheduler has host-side unit tests that compile with a normal C compiler:

```bash
gcc -Wall -Wextra -Werror -DPILLPULSE_HOST_TEST tests/test_scheduler.c src/c/scheduler.c -o /tmp/test_scheduler && /tmp/test_scheduler
```

## Project layout

```
src/c/          Watch app (C)
src/pkjs/       PebbleKit JS: phone settings page, sync, optional Timeline pins
resources/      App icons
tests/          Host-side scheduler unit tests
store-assets/   Appstore icons, banner, screenshots, and listing text
releases/       Installable pillpulse.pbw (v1.4.1)
```

## Release notes

### v1.4.1 — 2026-12-17

Missed-dose scheduling fixes:

- With Auto-Snooze off (or at its safety cap), a dose alert that times out or is dismissed with Back is no longer re-alerted during the following few minutes.
- When two medications share the same time and the first goes unanswered, the second medication's alert now still fires instead of being held back.
- Missed interval medications (Auto-Snooze off or capped) now keep scheduling their next interval reminder automatically instead of stopping until the dose is marked Taken or Skipped.

### v1.4.0 — 2026-12-17

Reliability, Pebble Time Round / Pebble Time stability, and UI polish:

- Co-scheduled medications (less than 60 seconds apart) now chain directly into the next due alert, and near-due wakeups are clamped so no dose is dropped.
- Pressing Back on a wakeup alert now auto-snoozes (when enabled) and always reschedules upcoming wakeups.
- On-watch Settings changes now sync back to the phone settings page automatically.
- Interval medications anchor their initial baseline time so never-taken doses don't slide forward on launch.
- Hardened phone-to-watch sync: failed retries abort without committing, and the watch verifies all medications arrived before saving.
- Fixed a capsule rendering fault on Pebble Time Round (`chalk`) and Pebble Time (`basalt`).
- Improved missed-dose same-day scheduling, multi-day and expired-snooze labels, wakeup collision retries, and stale Timeline pin cleanup.
- Watch and phone UI polish: compact button legends, cleaner icons, transparent launcher icon, sectioned settings, and larger touch targets on the phone settings page.

### Earlier versions

- **v1.3.0** — On-watch Settings screen.
- **v1.2.1** — Timeline pins made opt-in and off by default.
- **v1.2.0** — Custom alert button mapping.
- **v1.1.0** — Dark / Light theme and phone settings page fix.

## License

PillPulse is released under the [MIT License](LICENSE). Copyright (c) 2026 Ric "DesertDwarf" Fischer.
