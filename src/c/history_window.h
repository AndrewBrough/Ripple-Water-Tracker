#pragma once
#include <pebble.h>

// The two history screens, both built on the shared list screen
// (list_window.c), so they look and behave the same:
//
//   Daily:   one row per day, newest first: "Dec 2" and that day's count.
//   Monthly: one row per month, newest first: "Dec 2026" and the average
//            glasses per day that month.
//
// Daily opens from the main screen (swipe left / hold UP). Monthly sits to
// its right (swipe left / SELECT from daily), and Settings to the right of
// monthly (settings_window.c). Swipe right or BACK goes back.

void history_window_push(void);
void history_window_push_monthly(void);
