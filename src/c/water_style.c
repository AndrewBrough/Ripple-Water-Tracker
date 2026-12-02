#include "water_style.h"

#define EMPTY_COLOR GColorBlack

// One colour per layer, lightest first. All exact Pebble palette colours, so
// nothing needs dithering.
static const GColor8 s_layer_colors[] = {
  { .argb = GColorPictonBlueARGB8 },  // layer 1 (lightest)
  { .argb = GColorBlueMoonARGB8 },    // layer 2
  { .argb = GColorBlueARGB8 },        // layer 3
  { .argb = GColorDukeBlueARGB8 },    // layer 4
  { .argb = GColorOxfordBlueARGB8 },  // layer 5+ (darkest)
};
#define NUM_LAYER_COLORS ((int)ARRAY_LENGTH(s_layer_colors))

WaterFill water_fill_for(int count, int goal) {
  if (goal <= 0) goal = 10;
  if (count <= 0) {
    return (WaterFill){ .front = EMPTY_COLOR, .back = EMPTY_COLOR, .fill_num = 0, .fill_den = goal };
  }
  int k = (count - 1) / goal;       // 0-based index of the layer being filled
  int in_layer = count - k * goal;  // 1..goal
  if (k > NUM_LAYER_COLORS - 1) k = NUM_LAYER_COLORS - 1;
  return (WaterFill){
    .front = s_layer_colors[k],
    .back = k > 0 ? s_layer_colors[k - 1] : EMPTY_COLOR,
    .fill_num = in_layer,
    .fill_den = goal,
  };
}
