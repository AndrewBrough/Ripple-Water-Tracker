# Water Tracker for Pebble Round 2

| Pebble Round 2 (`gabbro`) | Pebble Time 2 (`emery`) |
|---|---|
| ![Round 2 preview at 0, 3, 7, 13, 18, 24, 31, 38 and 46](public/watertracker-preview.png) | ![Time 2 preview at 0, 3, 7, 13, 18, 24, 31, 38 and 46](public/watertracker-preview-rect.png) |

A water counter built for the Pebble Round 2 (`gabbro` platform). It also builds for the rectangular Pebble Time 2 (`emery`), which has a touchscreen too. The layout adapts to either screen.

- Today's count as a big white bold number, with no units shown, over a screen that fills with water.
  - The screen starts black at 0. The lightest blue rises from the bottom, one tenth of the screen per glass, and fills the screen at the daily goal of 10.
  - Every further 10 glasses stacks a new, darker layer over the full one before it. The colours, lightest first, are picton blue, blue moon, blue, Duke blue and Oxford blue.
  - From 41 glasses on, Oxford blue keeps rising over Duke blue. Black is only used for the empty screen at the start.
  - All of these are exact Pebble palette colours, so nothing is dithered. The colour map is `s_layer_colors` in `src/c/water_style.c`, which both screens share.
  - The water's surface is an animated, uniform sine wave that drifts sideways at 20 frames per second. It flattens out as a layer nears full, so 10, 20, … are completely full. The wave only moves while the backlight is on, so it follows the watch's backlight timeout setting. It pauses when the light goes off and resumes when it comes back on. The `WAVE_*` settings in `src/c/main.c` control it.
- Touch gestures (adding gives a short buzz, removing a longer one; the count never goes below 0):

  | Gesture | Action |
  |---|---|
  | Tap anywhere | +1 |
  | Tap and hold | −1 after half a second, then −1 every 100ms until you let go |
  | Swipe up | +1 |
  | Swipe down | −1 |
  | Drag up and hold | +1 after half a second, then +1 every 100ms until you let go |
  | Drag down and hold | −1 after half a second, then −1 every 100ms until you let go |
  | Swipe left | Open the history screen |

  A swipe is any mostly-vertical drag of 30px or more that you then release; it doesn't have to be fast. Mostly-horizontal drags never change the count. The hold and repeat timings are `GESTURE_HOLD_MS` and `GESTURE_REPEAT_MS` in `src/c/gesture.h`. Every gesture and button goes through the same add/remove action (`prv_adjust` in `src/c/main.c`). The gesture logic is in `src/c/gesture.c`.
- The count resets to 0 each day, including at midnight if the app is open.
- History is stored **on the watch only**. There's no phone or cloud sync.

Buttons also work, which helps in the emulator: SELECT/UP = +1, DOWN or holding SELECT for half a second = −1, holding UP for half a second = history, BACK = exit.

## History screen

Swipe left on the main screen, or hold UP, to open a list with one row per day, newest first. Each row shows the date ("Dec 2") on the left and that day's count on the right, over the same water colours as the main screen, filling left to right.

- Every calendar day from today back to the oldest record gets a row (up to a year). Days the app wasn't opened show 0.
- Scroll by dragging up and down, or with UP/DOWN. Close with BACK or a swipe right.
- On the round screen the selected row stays in the middle, and the text on each row is kept inside the circle.
- The code is in `src/c/history_window.c`. The day list is built by `src/c/history.c`, which has its own tests.

## Data stored per day

Each day the app is used gets a 16-byte `DayRecord` (see `src/c/storage.h`), indexed by date:

| Field      | Meaning                                   |
|------------|-------------------------------------------|
| `date`     | Local date as `YYYYMMDD` (the day index)  |
| `count`    | Glasses drunk that day                    |
| `goal`     | Daily goal at the time (default 10)       |
| `first_ts` | Unix time of the first glass              |
| `last_ts`  | Unix time of the last change              |

Records sit in a ring buffer of the last 180 days, saved to persistent storage in 256-byte chunks. Days you never opened the app have no record, so count them as 0. On launch, the app writes the last 14 days to the log (`pebble logs`).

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

The gesture logic and the history day list have unit tests that run on your PC without the SDK:

```bash
gcc -Wall -Isrc/c tests/gesture_test.c src/c/gesture.c -o build/gesture_test && ./build/gesture_test
```

```bash
gcc -Wall -Isrc/c tests/history_test.c src/c/history.c -o build/history_test && ./build/history_test
```

### Development build with simulated history

To always have history to look at, build with `WATER_DEV=1`:

```bash
WATER_DEV=1 pebble build
```

- This adds 60 days of made-up history before today (with a few missing days) to the history screen. Today's row stays real.
- The simulated days are only shown, never saved, so they can't mix with real data even on your own watch.
- Dev builds print a warning while building and show a small "DEV" at the top of the main screen.
- A plain `pebble build` contains none of the simulated-data code. Always do a plain build before installing for real use or publishing.
- The simulated data is generated in `src/c/dev_data.c`; the flag is handled in `wscript`.

Install on a real watch with the Pebble phone app's developer connection turned on:

```bash
pebble install --phone <PHONE_IP>
```
