#pragma once
#include <pebble.h>

// Shared scrolling list screen used by both history screens (daily and
// monthly), so they always look and behave the same. Each row shows a label
// on the left and a value on the right, over a left-to-right water fill using
// the same colours as the main screen (water_style.c), with a gently moving
// wave on the fill's right edge.
//
// Controls: drag up/down or UP/DOWN to scroll, swipe right or BACK to close,
// swipe left or SELECT for the screen's optional "next" action.

typedef struct {
  char label[12];   // left text, e.g. "Dec 2" or "Dec 2026"
  char value[8];    // right text, e.g. "12" or "7.4"
  char unit[8];     // unit after the value in smaller text, e.g. "oz" ("" for none)
  int32_t amount;   // amount for the water fill (mL)
  int32_t goal;     // goal in effect, for the fill (mL)
} ListRow;

typedef struct {
  // Called on swipe left or SELECT. NULL = nothing.
  void (*next)(void);
  // Called once when the screen closes, e.g. to release shared data. Optional.
  void (*closed)(void);
  // Called each time the screen comes back into view (e.g. after Settings),
  // to update the rows' text in place. Optional.
  void (*refresh)(ListRow *rows, int num_rows);
} ListWindowActions;

// Push a list screen. Takes ownership of `rows` (allocated with malloc) and
// frees it when the screen closes. Several list screens can be stacked.
void list_window_push(ListRow *rows, int num_rows, ListWindowActions actions);

// The app has one touch subscription (in main.c); it forwards touches here
// while a list screen is on top.
bool list_window_is_top(void);
void list_window_handle_touch(const TouchEvent *event);

// The app has one backlight subscription (in main.c); it forwards changes
// here so the rows' wave animates only while the backlight is on.
void list_window_backlight_changed(bool on);
