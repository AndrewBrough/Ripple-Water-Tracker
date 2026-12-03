#pragma once
#include <pebble.h>

// Touch handling shared by the app's scrolling lists (history and Settings),
// so dragging works the same everywhere. The app turns off the system's own
// touch-to-button translation, so each list screen feeds its touches here.
//
//   Drag up/down      the selection follows the finger, one row per
//                     `row_height` px moved (drag up to go further down)
//   Swipe left/right  a mostly-sideways drag of MENU_DRAG_SWIPE_PX or more,
//                     reported on lift-off; the screen decides what it does
//   Tap               a touch that never moved MENU_DRAG_START_PX, reported
//                     on lift-off with where it landed

#define MENU_DRAG_START_PX 10  // movement before a touch counts as a drag
#define MENU_DRAG_SWIPE_PX 40  // sideways distance for a swipe

typedef enum {
  MenuDragNothing,
  MenuDragTap,
  MenuDragSwipeLeft,   // finger moved right to left
  MenuDragSwipeRight,  // finger moved left to right
} MenuDragResult;

typedef struct {
  MenuLayer *menu;
  int16_t row_height;
  uint16_t num_rows;  // rows the drag may select (0 .. num_rows - 1)
  GPoint start;
  int16_t start_row;
  uint8_t mode;       // internal
} MenuDrag;

void menu_drag_init(MenuDrag *drag, MenuLayer *menu, int16_t row_height, uint16_t num_rows);

// Feed one touch event. Returns what happened, for lift-off; scrolling is
// done here and returns MenuDragNothing.
MenuDragResult menu_drag_handle(MenuDrag *drag, const TouchEvent *event);

// True while a vertical drag is in progress (e.g. to pause animations).
bool menu_drag_is_scrolling(const MenuDrag *drag);
