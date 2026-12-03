# Ripple Water Tracker

| | Pebble Round 2 (`gabbro`) | Pebble Time 2 (`emery`) |
|---|---|---|
| Main screen | ![Round 2: main screen](screenshots/gabbro_1_main.png) | ![Time 2: main screen](screenshots/emery_1_main.png) |
| Main screen in mL | ![Round 2: main screen in mL](screenshots/gabbro_2_main_ml.png) | ![Time 2: main screen in mL](screenshots/emery_2_main_ml.png) |
| Daily history | ![Round 2: daily history](screenshots/gabbro_3_daily_history.png) | ![Time 2: daily history](screenshots/emery_3_daily_history.png) |
| Monthly history | ![Round 2: monthly history](screenshots/gabbro_4_monthly_history.png) | ![Time 2: monthly history](screenshots/emery_4_monthly_history.png) |
| Settings | ![Round 2: settings](screenshots/gabbro_5_settings.png) | ![Time 2: settings](screenshots/emery_5_settings.png) |

A water counter built for the Pebble Round 2 (`gabbro` platform). It also builds for the rectangular Pebble Time 2 (`emery`), which has a touchscreen too. The layout adapts to either screen.

- Today's amount as a big white bold number over a screen that fills with water. By default it's a plain count with no unit; see [Units](#units).
  - The screen starts black at 0. The lightest blue rises from the bottom and fills the screen at the daily goal (2.5 L by default, which is 10 taps with no unit).
  - Every further goal's worth stacks a new, darker layer over the full one before it. The colours, lightest first, are picton blue, blue moon, blue, Duke blue and Oxford blue.
  - From 4 goals on, Oxford blue keeps rising over Duke blue. Black is only used for the empty screen at the start.
  - All of these are exact Pebble palette colours, so nothing is dithered. The colour map is `s_layer_colors` in `src/c/water_style.c`, which both screens share.
  - The water's surface is an animated, uniform sine wave that drifts sideways at 20 frames per second. It flattens out as a layer nears full, so 10, 20, … are completely full. The wave only moves while the backlight is on, so it follows the watch's backlight timeout setting. It pauses when the light goes off and resumes when it comes back on. The `WAVE_*` settings in `src/c/main.c` control it.
- Touch gestures (adding gives a short buzz, removing a longer one, depending on the Vibration setting; the count never goes below 0):

  | Gesture | Action |
  |---|---|
  | Tap anywhere | +1 |
  | Tap and hold | −1 after half a second, then −1 every 100ms until you let go |
  | Swipe up | +1 |
  | Swipe down | −1 |
  | Drag up and hold | +1 after half a second, then +1 every 100ms until you let go |
  | Drag down and hold | −1 after half a second, then −1 every 100ms until you let go |
  | Swipe left | Open the daily history screen |

  A swipe is any mostly-vertical drag of 30px or more that you then release; it doesn't have to be fast. Mostly-horizontal drags never change the count. The hold and repeat timings are `GESTURE_HOLD_MS` and `GESTURE_REPEAT_MS` in `src/c/gesture.h`. Every gesture and button goes through the same add/remove action (`prv_adjust` in `src/c/main.c`). The gesture logic is in `src/c/gesture.c`.
- The count resets to 0 each day, including at midnight if the app is open.
- History is stored **on the watch only**. There's no phone or cloud sync.

Buttons also work, which helps in the emulator: SELECT/UP = +1, DOWN or holding SELECT for half a second = −1, holding UP for half a second = daily history, BACK = exit.

## History screens

There are two history screens side by side, to the right of the main screen:

| Screen | How to open | Rows (newest first) | Value |
|---|---|---|---|
| Daily | Swipe left on the main screen, or hold UP | One per day, e.g. "Dec 2" | That day's amount, in the chosen unit |
| Monthly | Swipe left on the daily screen, or press SELECT | One per month, e.g. "Dec 2026" | Average per day that month, in the chosen unit, e.g. "7.4" |

- Each screen has a title at the top, "Daily History" or "Monthly History", in the same style as the Settings title. Under it is "Goal" in white, then the daily goal in blue exactly as Settings shows it, e.g. "Goal Medium 2.5L" (`settings_goal_text` in `src/c/settings.c`). The title scrolls with the list and updates when you come back from Settings.
- Each row's background uses the main screen's water colours, filling left to right. Monthly averages fill to the exact fraction of that month's goal.
- The water's right edge on each row is a small moving wave. It's one wave running down the whole screen, so the edges of neighbouring rows line up. Empty and completely full rows stay flat.
- To keep it cheap, the wave animates at 10 frames per second, only while the backlight is on, and holds still while you scroll. Each row's text width is measured once and remembered. The `WAVE_*` settings at the top of `src/c/list_window.c` control it.
- Dev builds (`WATER_DEV=1`) log how long the rows take to draw, as "List rows: N ms per frame", every 2 seconds while the wave runs. Check this with `pebble logs` on a real watch; the emulator's timings don't reflect real hardware.
- Every calendar day from today back to the oldest record counts (up to a year). Days the app wasn't opened count as 0, in the daily list and in the monthly averages. The current month averages only the days so far; the oldest month starts from its first record.
- Scroll by dragging up and down, or with UP/DOWN. Swipe right or press BACK to go back one screen.
- Values show their unit after them in smaller text, like the main screen: `2.5 L`, `85 oz`, `10 glasses` (nothing for None). If a row is too narrow for the unit as well, the value is shown without it. Coming back to a history screen from Settings rewrites its rows in the new unit and goal straight away (the `refresh` action in `src/c/list_window.h`).
- On the round screen the selected row stays in the middle. Text on each row is kept inside the circle; rows too close to the rim to fit both the label and the value show no text until you scroll them nearer.

Both history screens are built on one shared list component, `src/c/list_window.c`, which draws the rows and handles scrolling and swipes. Change it once and both screens change. `src/c/history_window.c` only builds each screen's rows; `src/c/history.c` (with its own tests) works out the day list and monthly averages.

## Settings screen

Swipe left on the monthly screen (or press SELECT there) to open Settings: a centred "Settings" title over a list of options, white text on black, with each option's name on the left and its current value on the right in picton blue. Tap an option, or press SELECT, to step through its values; each change gives a short buzz to confirm it, except switching Vibration to Off. Drag up and down or use UP/DOWN to scroll, exactly like the history screens; both use the same touch code (`src/c/menu_drag.c`). Swipe right or press BACK to go back. Settings are saved on the watch.

| Option | Values | Default |
|---|---|---|
| Units | None, Glasses, oz, mL, L (see [Units](#units)) | None |
| Goal | Small (2 L), Medium (2.5 L), Large (3 L), shown with the amount in the current unit, e.g. "Medium 2.5L", "Large 101oz", "Small 8 glasses" | Medium |
| Vibration | **Every Change**: buzz on every +1/−1, including each step of a hold<br>**Only First**: buzz on taps and swipes, but only on the first step of a hold<br>**Off**: never buzz | Every Change |

The bottom of the screen shows "Ripple Water Tracker version" and the short git commit the app was built from, e.g. `83598af`, so a bug seen on a watch can be traced to the exact code (`git checkout 83598af`). `wscript` reads the commit with `git rev-parse` at build time and passes it in as `APP_COMMIT` (`src/c/app_info.h`). A build from a tagged commit adds the tag, e.g. `83598af-v1.0.0`, which marks a release build. A `-dirty` suffix means the build included uncommitted changes (it never shows a tag, even on a tagged commit), so commit before building anything you hand out; `unknown` means git wasn't available.

To make a release build, tag the commit, then do a plain build from it:

```bash
git tag v1.0.0
```

```bash
pebble build
```

Holding DOWN to remove counts as a hold too. The screen is `src/c/settings_window.c`; to add an option, add a row to its `ROWS` table. The saved values live in `src/c/settings.c` (persist keys 10-12). The gesture code tells the app whether a change is the first step of a hold or a repeat (`gesture_is_repeat` in `src/c/gesture.h`).

## Units

Everything is stored and counted in millilitres; the Units setting only changes how much one tap adds and how amounts are shown, on the main screen and in both history screens.

| Unit | One tap | Main screen shows | Monthly average |
|---|---|---|---|
| None (default) | 250 mL | `10` | `7.4` |
| Glasses | 250 mL | `10` with "glasses" on the line below ("glass" for 1) | `7.4` |
| oz | 8 oz (stored as 237 mL) | `80 oz`, rounded to a whole oz | `62` |
| mL | 500 mL | `1500 mL` | `1840` |
| L | 1 L | `2.5 L` (one decimal, "2" rather than "2.0") | `1.8` |

- "One glass" is whatever glass you use at home; for the goal it counts as 250 mL.
- oz, mL and L sit on the same line as the number, in smaller text. If a number is ever too wide for that, the unit moves below it.
- Switching units never changes what's stored. An amount that isn't a whole step in the new unit is just shown rounded, e.g. 750 mL shows as `0.8 L`.
- The goal (Small 2 L, Medium 2.5 L, Large 3 L) is in mL too, so it's the same amount of water in every unit: Medium is 10 glasses, 85 oz or 2.5 L. Changing it applies to today straight away; past days keep the goal they had.
- The number, unit label, their positions and the water level are worked out once whenever the amount, unit or goal changes (`prv_refresh` in `src/c/main.c`), not on every animation frame.
- Units are defined in one table in `src/c/units.c` (name, label, step, size and decimal places). Adding a unit means adding a value to `UnitId` and a row to that table. `tests/units_test.c` checks the formatting and rounding.

## Data stored per day

Each day the app is used gets a 16-byte `DayRecord` (see `src/c/storage.h`), indexed by date:

| Field      | Meaning                                   |
|------------|-------------------------------------------|
| `date`     | Local date as `YYYYMMDD` (the day index)  |
| `amount_ml`| Water drunk that day, in mL               |
| `goal_ml`  | Daily goal at the time, in mL (default 2500) |
| `first_ts` | Unix time of the first drink              |
| `last_ts`  | Unix time of the last change              |

Records sit in a ring buffer of the last 180 days, saved to persistent storage in 240-byte chunks of 15 days. Days you never opened the app have no record, so count them as 0.

Versions before Units stored a glass count. On the first launch after updating, the app converts that history to mL once, at 250 mL per glass (storage schema version 2, `prv_migrate_v1` in `src/c/storage.c`).

History is loaded with `storage_read_all` (`src/c/storage.c`), which reads each chunk once. Opening the daily screen reads storage one time; the day list is then shared with the monthly screen and freed when the last history screen closes (`src/c/history_window.c`). In dev builds, the app also writes the last 14 days to the log on launch (`pebble logs`).

## Development setup (Ubuntu 24.04 / WSL2)

```bash
sudo apt install libsdl2-2.0-0 libasound2t64 libpulse0
```

```bash
python3 -m venv ~/.pebble-venv
```

```bash
~/.pebble-venv/bin/pip install pebble-tool uv
```

```bash
echo 'export PATH="$HOME/.pebble-venv/bin:$PATH"' >> ~/.zshrc
```

```bash
pebble sdk install latest
```

## Build and run

```bash
pebble build
```

```bash
pebble install --emulator gabbro --logs
```

For the rectangular Time 2 emulator:

```bash
pebble install --emulator emery --logs
```

If the emulator doesn't pass mouse clicks through as touches, use the buttons (keyboard arrow keys) to test the counter.

The gesture logic, the history day list and monthly averages, unit formatting, and storage have unit tests that run on your PC without the SDK:

```bash
gcc -Wall -Isrc/c tests/gesture_test.c src/c/gesture.c -o build/gesture_test && ./build/gesture_test
```

```bash
gcc -Wall -Isrc/c tests/history_test.c src/c/history.c -o build/history_test && ./build/history_test
```

```bash
gcc -Wall -Isrc/c tests/units_test.c src/c/units.c -o build/units_test && ./build/units_test
```

The storage test uses a stand-in `pebble.h` (`tests/fake_pebble/`) with in-memory storage, and checks that history survives a restart, wraps after 180 days, is read one chunk at a time, applies goal changes, and converts old glass counts to mL once:

```bash
gcc -Wall -fsanitize=address,undefined -Itests/fake_pebble -Isrc/c tests/storage_test.c src/c/storage.c -o build/storage_test && ./build/storage_test
```

### Store screenshots

`screenshots/` holds the app store screenshots, which are also the ones shown at the top of this README: five per watch, at each screen's exact size (260×260 for the Round 2, 200×228 for the Time 2), unframed, and named with the platform first as `pebble publish` expects. They're taken from a screenshot build:

```bash
WATER_DEMO=1 pebble build
```

This adds the same simulated history as a dev build, so the history screens have something to show, but without the "DEV" marker or debug logging. Like a dev build, never publish it. Take the screenshots after committing and tagging, so the version line in Settings shows the release (e.g. `-1.0`) rather than `-dirty`.

### Development build with simulated history

To always have history to look at, build with `WATER_DEV=1`:

```bash
WATER_DEV=1 pebble build
```

- This adds 60 days of made-up history before today (with a few missing days) to both history screens. Today stays real.
- The simulated days are only shown, never saved, so they can't mix with real data even on your own watch.
- Dev builds print a warning while building and show a small "DEV" at the top of the main screen.
- Debug logging (backlight changes, new day, the 14-day history dump, list draw timings) only happens in dev builds, through `DEV_LOG` in `src/c/dev_log.h`. Normal builds only log a failed storage write.
- A plain `pebble build` contains none of the simulated-data or debug-logging code. Always do a plain build before installing for real use or publishing.
- The simulated data is generated in `src/c/dev_data.c`; the flag is handled in `wscript`.

Install on a real watch with the Pebble phone app's developer connection turned on:

```bash
pebble install --phone <PHONE_IP>
```
