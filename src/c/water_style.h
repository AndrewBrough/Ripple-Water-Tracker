#pragma once
#include <pebble.h>

// How much water to draw for an amount, shared by the main screen (fills
// bottom to top) and the history list (fills left to right).
//
// Water is drawn in layers, one per `goal` (amounts and goals are in mL):
// up to 1x the goal fills layer 1 over black, up to 2x fills layer 2 over
// the full layer 1, and so on. Each layer is a solid colour from the map in water_style.c,
// lightest first; once the map runs out, the darkest keeps rising over the
// second darkest. Exactly 1x, 2x, ... the goal shows that layer completely full.
typedef struct {
  GColor front;   // colour of the layer being filled
  GColor back;    // colour behind it (black for the first layer)
  int fill_num;   // fraction of the front layer filled = fill_num / fill_den
  int fill_den;
} WaterFill;

// Work this out when the amount or goal changes, not on every frame.
WaterFill water_fill_for(int32_t amount, int32_t goal);

// Length of `extent` that the front layer covers (rounded down).
static inline int water_fill_length(WaterFill fill, int extent) {
  return fill.fill_den > 0 ? extent * fill.fill_num / fill.fill_den : 0;
}
