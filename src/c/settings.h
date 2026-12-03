#pragma once
#include <pebble.h>
#include "units.h"

// User settings, saved on the watch (persist keys 10-12; history uses 1, 2
// and 100+, see storage.c).

typedef enum {
  VibrationEveryChange = 0,  // buzz on every change, including each hold repeat (default)
  VibrationOnlyFirst,        // buzz on a tap or swipe, and only the first step of a hold
  VibrationOff,              // never buzz
  VibrationModeCount,
} VibrationMode;

typedef enum {
  GoalSmall = 0,  // 2.0 L (8 glasses)
  GoalMedium,     // 2.5 L (10 glasses, default)
  GoalLarge,      // 3.0 L (12 glasses)
  GoalSizeCount,
} GoalSize;

// Load saved settings. Call once at startup.
void settings_init(void);

VibrationMode settings_vibration(void);
// Move to the next mode (Every Change -> Only First -> Off -> ...) and save it.
void settings_cycle_vibration(void);
// Display name of a mode, e.g. "Every Change".
const char *settings_vibration_name(VibrationMode mode);

UnitId settings_unit(void);
// Next unit (None -> Glasses -> oz -> mL -> L -> ...), saved.
void settings_cycle_unit(void);

GoalSize settings_goal(void);
// Next goal size (Small -> Medium -> Large -> ...), saved. Also applies it
// to today's record.
void settings_cycle_goal(void);
const char *settings_goal_name(GoalSize goal);
uint16_t settings_goal_ml(void);
// The goal's size and amount in the current unit, e.g. "Medium 2.5L",
// "Large 101oz", "Small 8 glasses", or "Medium 10" with no unit. Shown in
// Settings and under the history titles. Writes into `buf`, returns it.
const char *settings_goal_text(char *buf, size_t size);
