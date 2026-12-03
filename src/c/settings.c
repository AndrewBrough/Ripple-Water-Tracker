#include "settings.h"
#include "storage.h"

#define KEY_VIBRATION 10
#define KEY_UNIT 11
#define KEY_GOAL 12

static VibrationMode s_vibration = VibrationEveryChange;
static UnitId s_unit = UnitNone;
static GoalSize s_goal = GoalMedium;

static const struct {
  const char *name;
  uint16_t ml;
} GOALS[GoalSizeCount] = {
  [GoalSmall] = { "Small", 2000 },
  [GoalMedium] = { "Medium", 2500 },
  [GoalLarge] = { "Large", 3000 },
};

// Read a saved choice, keeping `fallback` if it's missing or out of range.
static int prv_read_choice(uint32_t key, int count, int fallback) {
  if (!persist_exists(key)) return fallback;
  int32_t v = persist_read_int(key);
  return (v >= 0 && v < count) ? (int)v : fallback;
}

void settings_init(void) {
  s_vibration = prv_read_choice(KEY_VIBRATION, VibrationModeCount, VibrationEveryChange);
  s_unit = prv_read_choice(KEY_UNIT, UnitCount, UnitNone);
  s_goal = prv_read_choice(KEY_GOAL, GoalSizeCount, GoalMedium);
}

VibrationMode settings_vibration(void) {
  return s_vibration;
}

void settings_cycle_vibration(void) {
  s_vibration = (VibrationMode)((s_vibration + 1) % VibrationModeCount);
  persist_write_int(KEY_VIBRATION, s_vibration);
}

const char *settings_vibration_name(VibrationMode mode) {
  switch (mode) {
    case VibrationEveryChange: return "Every Change";
    case VibrationOnlyFirst: return "Only First";
    case VibrationOff: return "Off";
    default: return "?";
  }
}

UnitId settings_unit(void) {
  return s_unit;
}

void settings_cycle_unit(void) {
  s_unit = (UnitId)((s_unit + 1) % UnitCount);
  persist_write_int(KEY_UNIT, s_unit);
}

GoalSize settings_goal(void) {
  return s_goal;
}

void settings_cycle_goal(void) {
  s_goal = (GoalSize)((s_goal + 1) % GoalSizeCount);
  persist_write_int(KEY_GOAL, s_goal);
  storage_set_goal(settings_goal_ml());
}

const char *settings_goal_name(GoalSize goal) {
  return (unsigned)goal < GoalSizeCount ? GOALS[goal].name : "?";
}

uint16_t settings_goal_ml(void) {
  return GOALS[s_goal].ml;
}

const char *settings_goal_text(char *buf, size_t size) {
  const UnitDef *unit = units_get(s_unit);
  char amount[12];
  units_format(unit, settings_goal_ml(), unit->decimals, true, amount, sizeof(amount));
  const char *label = units_label_for(unit, amount);
  const char *sep = unit->label_pos == UnitLabelBelow ? " " : "";  // "8 glasses", "2.5L"
  snprintf(buf, size, "%s %s%s%s", GOALS[s_goal].name, amount, sep, label);
  return buf;
}
