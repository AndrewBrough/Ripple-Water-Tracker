#pragma once
#include <pebble.h>

// The history screen: one row per day, newest first, each showing the date
// and that day's count over a left-to-right water fill.
//
// Scroll with UP/DOWN or by dragging up/down; close with BACK or a swipe
// right.

void history_window_push(void);

// The app has one touch subscription (in main.c); it forwards touches here
// while this window is on top.
bool history_window_is_top(void);
void history_window_handle_touch(const TouchEvent *event);
