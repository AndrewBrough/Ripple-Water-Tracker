#pragma once
#include <pebble.h>

// How much water to draw for a given count, shared by the main screen (fills
// bottom to top) and the history list (fills left to right).
//
// Water is drawn in layers, one per `goal` glasses (10 by default):
// 1-10 fills layer 1 over black, 11-20 fills layer 2 over the full layer 1,
// and so on. Each layer is a solid colour from the map in water_style.c,
// lightest first; once the map runs out, the darkest keeps rising over the
// second darkest. Exactly 10, 20, ... shows that layer completely full.
typedef struct {
  GColor front;   // colour of the layer being filled
  GColor back;    // colour behind it (black for the first layer)
  int fill_num;   // fraction of the front layer filled = fill_num / fill_den
  int fill_den;
} WaterFill;

WaterFill water_fill_for(int count, int goal);

// Same, for a fractional amount given in tenths (74 = 7.4 glasses), used for
// averages. water_fill_for(n, goal) == water_fill_for_tenths(n * 10, goal).
WaterFill water_fill_for_tenths(int32_t tenths, int goal);

// Length of `extent` that the front layer covers (rounded down).
static inline int water_fill_length(WaterFill fill, int extent) {
  return fill.fill_den > 0 ? extent * fill.fill_num / fill.fill_den : 0;
}
