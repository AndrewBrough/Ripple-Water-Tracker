#include "settings.h"

#define KEY_VIBRATION 10

static VibrationMode s_vibration = VibrationEveryChange;

void settings_init(void) {
  if (persist_exists(KEY_VIBRATION)) {
    int32_t v = persist_read_int(KEY_VIBRATION);
    if (v >= 0 && v < VibrationModeCount) s_vibration = (VibrationMode)v;
  }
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
