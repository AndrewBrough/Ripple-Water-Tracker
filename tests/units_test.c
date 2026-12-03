// Host-side unit tests for src/c/units.c (no Pebble SDK needed).
//
//   gcc -Wall -Isrc/c tests/units_test.c src/c/units.c -o build/units_test && ./build/units_test

#include <stdio.h>
#include <string.h>
#include "units.h"

static int s_failures;

static void expect_str(const char *name, const char *actual, const char *expected) {
  int ok = strcmp(actual, expected) == 0;
  printf("%-52s %s (got \"%s\", want \"%s\")\n", name, ok ? "ok  " : "FAIL", actual, expected);
  if (!ok) s_failures++;
}

static const char *fmt(UnitId id, unsigned ml) {
  static char buf[16];
  const UnitDef *u = units_get(id);
  units_format(u, ml, u->decimals, true, buf, sizeof(buf));
  return buf;
}

static const char *avg(UnitId id, unsigned ml) {
  static char buf[16];
  const UnitDef *u = units_get(id);
  units_format(u, ml, u->average_decimals, false, buf, sizeof(buf));
  return buf;
}

int main(void) {
  expect_str("none: 0", fmt(UnitNone, 0), "0");
  expect_str("none: 3 steps", fmt(UnitNone, 750), "3");
  expect_str("glasses: 10 steps", fmt(UnitGlasses, 2500), "10");
  expect_str("glasses: 711 mL rounds to 3", fmt(UnitGlasses, 711), "3");
  expect_str("oz: one 8 oz step", fmt(UnitOz, 237), "8");
  expect_str("oz: ten steps", fmt(UnitOz, 2370), "80");
  expect_str("oz: 2.5 L", fmt(UnitOz, 2500), "85");
  expect_str("mL: as is", fmt(UnitMl, 1500), "1500");
  expect_str("L: whole litres drop .0", fmt(UnitL, 3000), "3");
  expect_str("L: half litre", fmt(UnitL, 2500), "2.5");
  expect_str("L: 750 mL rounds to 0.8", fmt(UnitL, 750), "0.8");
  expect_str("L: 0", fmt(UnitL, 0), "0");
  expect_str("L: large amount", fmt(UnitL, 65535), "65.5");

  expect_str("average glasses keeps .0", avg(UnitGlasses, 2000), "8.0");
  expect_str("average glasses 1840 mL", avg(UnitGlasses, 1840), "7.4");
  expect_str("average oz is whole", avg(UnitOz, 1840), "62");
  expect_str("average L keeps .0", avg(UnitL, 2000), "2.0");

  expect_str("label: 1 glass", units_label_for(units_get(UnitGlasses), "1"), "glass");
  expect_str("label: 2 glasses", units_label_for(units_get(UnitGlasses), "2"), "glasses");
  expect_str("label: 1.5 glasses", units_label_for(units_get(UnitGlasses), "1.5"), "glasses");
  expect_str("label: none is empty", units_label_for(units_get(UnitNone), "5"), "");
  expect_str("unknown unit falls back to none", units_get((UnitId)99)->name, "None");

  // Every unit's step shows as a sensible whole step.
  expect_str("step: none", fmt(UnitNone, units_get(UnitNone)->step_ml), "1");
  expect_str("step: oz", fmt(UnitOz, units_get(UnitOz)->step_ml), "8");
  expect_str("step: mL", fmt(UnitMl, units_get(UnitMl)->step_ml), "500");
  expect_str("step: L", fmt(UnitL, units_get(UnitL)->step_ml), "1");

  printf("\n%s (%d failure%s)\n", s_failures ? "FAILED" : "ALL PASSED", s_failures,
         s_failures == 1 ? "" : "s");
  return s_failures ? 1 : 0;
}
