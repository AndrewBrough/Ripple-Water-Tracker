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

WaterFill water_fill_for_tenths(int32_t tenths, int goal) {
  if (goal <= 0) goal = 10;
  int32_t layer = (int32_t)goal * 10;  // one layer, in tenths
  if (tenths <= 0) {
    return (WaterFill){ .front = EMPTY_COLOR, .back = EMPTY_COLOR, .fill_num = 0, .fill_den = layer };
  }
  int32_t k = (tenths - 1) / layer;        // 0-based index of the layer being filled
  int32_t in_layer = tenths - k * layer;   // 1..layer
  if (k > NUM_LAYER_COLORS - 1) k = NUM_LAYER_COLORS - 1;
  return (WaterFill){
    .front = s_layer_colors[k],
    .back = k > 0 ? s_layer_colors[k - 1] : EMPTY_COLOR,
    .fill_num = (int)in_layer,
    .fill_den = (int)layer,
  };
}

WaterFill water_fill_for(int count, int goal) {
  return water_fill_for_tenths((int32_t)count * 10, goal);
}
