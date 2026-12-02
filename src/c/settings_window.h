#pragma once
#include <pebble.h>

// Settings screen, to the right of the monthly history screen (swipe left /
// SELECT from monthly). A centred "Settings" title over a list of options;
// each row shows its name on the left and its current value on the right.
// Tap a row (or press SELECT) to step through its values. Swipe right or
// BACK goes back.

void settings_window_push(void);

// The app has one touch subscription (in main.c); it forwards touches here
// while the settings screen is on top.
bool settings_window_is_top(void);
void settings_window_handle_touch(const TouchEvent *event);
