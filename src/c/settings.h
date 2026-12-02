#pragma once
#include <pebble.h>

// User settings, saved on the watch (persist key 10; history uses 1, 2 and
// 100+, see storage.c).

typedef enum {
  VibrationEveryChange = 0,  // buzz on every +1 / -1, including each hold repeat (default)
  VibrationOnlyFirst,        // buzz on a tap or swipe, and only the first step of a hold
  VibrationOff,              // never buzz
  VibrationModeCount,
} VibrationMode;

// Load saved settings. Call once at startup.
void settings_init(void);

VibrationMode settings_vibration(void);
// Move to the next mode (Every Change -> Only First -> Off -> ...) and save it.
void settings_cycle_vibration(void);
// Display name of a mode, e.g. "Every Change".
const char *settings_vibration_name(VibrationMode mode);
