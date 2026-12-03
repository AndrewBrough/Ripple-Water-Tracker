#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Display units. Pure C with no Pebble APIs, so it can be unit-tested on a PC
// (see tests/units_test.c).
//
// Everything is stored and counted in millilitres. A unit only decides how
// much one tap adds and how an amount is shown. To support another unit, add
// a value to UnitId and a row to the table in units.c; nothing else needs to
// change.

typedef enum {
  UnitNone = 0,  // plain count of 250 mL steps, no label (default)
  UnitGlasses,   // same count, with "glasses" under the number
  UnitOz,
  UnitMl,
  UnitL,
  UnitCount,
} UnitId;

typedef enum {
  UnitLabelNone,    // no label
  UnitLabelBelow,   // own line under the number
  UnitLabelInline,  // smaller, on the same line, right of the number
} UnitLabelPos;

typedef struct {
  const char *name;           // shown in Settings, e.g. "Glasses"
  const char *label;          // shown with the number, e.g. "glasses"
  const char *label_one;      // label when the number is exactly "1", e.g. "glass"
  UnitLabelPos label_pos;
  uint16_t step_ml;           // one tap / swipe / hold step
  uint32_t unit_ul;           // size of one displayed unit in microlitres (1 mL = 1000)
  uint8_t decimals;           // decimal places on the main screen and daily history
  uint8_t average_decimals;   // decimal places for monthly averages
} UnitDef;

// The step used by unitless counts and glasses, and the base for the goals.
#define UNITS_GLASS_ML 250

const UnitDef *units_get(UnitId id);

// Format `ml` in `unit` with `decimals` places, rounded to nearest. With
// `trim`, a whole number drops its ".0" ("3" rather than "3.0").
// Returns the number of characters written (like snprintf).
int units_format(const UnitDef *unit, uint32_t ml, int decimals, bool trim, char *buf,
                 size_t size);

// The label to show next to an already-formatted number ("" for none).
const char *units_label_for(const UnitDef *unit, const char *number);
