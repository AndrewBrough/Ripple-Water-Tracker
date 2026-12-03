#include "units.h"
#include <stdio.h>
#include <string.h>

// One row per unit, in the order Settings cycles through them.
static const UnitDef s_units[UnitCount] = {
  [UnitNone] = {
    .name = "None", .label = "", .label_one = "", .label_pos = UnitLabelNone,
    .step_ml = UNITS_GLASS_ML, .unit_ul = UNITS_GLASS_ML * 1000,
    .decimals = 0, .average_decimals = 1,
  },
  [UnitGlasses] = {
    .name = "Glasses", .label = "glasses", .label_one = "glass", .label_pos = UnitLabelBelow,
    .step_ml = UNITS_GLASS_ML, .unit_ul = UNITS_GLASS_ML * 1000,
    .decimals = 0, .average_decimals = 1,
  },
  [UnitOz] = {
    // 1 US fl oz = 29.5735 mL. A step is 8 oz, stored as a whole 237 mL.
    .name = "oz", .label = "oz", .label_one = "oz", .label_pos = UnitLabelInline,
    .step_ml = 237, .unit_ul = 29574,
    .decimals = 0, .average_decimals = 0,
  },
  [UnitMl] = {
    .name = "mL", .label = "mL", .label_one = "mL", .label_pos = UnitLabelInline,
    .step_ml = 500, .unit_ul = 1000,
    .decimals = 0, .average_decimals = 0,
  },
  [UnitL] = {
    .name = "L", .label = "L", .label_one = "L", .label_pos = UnitLabelInline,
    .step_ml = 1000, .unit_ul = 1000000,
    .decimals = 1, .average_decimals = 1,
  },
};

const UnitDef *units_get(UnitId id) {
  return &s_units[(unsigned)id < UnitCount ? id : UnitNone];
}

int units_format(const UnitDef *unit, uint32_t ml, int decimals, bool trim, char *buf,
                 size_t size) {
  if (decimals > 6) decimals = 6;
  uint32_t scale = 1;
  for (int i = 0; i < decimals; i++) scale *= 10;
  // Amount in units * scale, rounded to nearest. 64-bit so large amounts in
  // small units can't overflow.
  uint64_t v = ((uint64_t)ml * 1000 * scale + unit->unit_ul / 2) / unit->unit_ul;
  unsigned long whole = (unsigned long)(v / scale);
  unsigned long frac = (unsigned long)(v % scale);
  if (decimals == 0 || (trim && frac == 0)) {
    return snprintf(buf, size, "%lu", whole);
  }
  // Fraction digits by hand (zero-padded), without relying on "%0*lu".
  char digits[8];
  for (int i = decimals - 1; i >= 0; i--) {
    digits[i] = (char)('0' + frac % 10);
    frac /= 10;
  }
  digits[decimals] = '\0';
  return snprintf(buf, size, "%lu.%s", whole, digits);
}

const char *units_label_for(const UnitDef *unit, const char *number) {
  return strcmp(number, "1") == 0 ? unit->label_one : unit->label;
}
