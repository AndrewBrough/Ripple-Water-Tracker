#pragma once
#include <stdbool.h>
#include <stdint.h>

// Touch gesture recogniser for the counter. Pure C with no Pebble APIs, so it
// can be unit-tested on a PC (see tests/gesture_test.c). main.c feeds it raw
// touch events and provides the timer and the add/remove action.
//
// Gestures (each ends in the same +1 / -1 action the buttons use):
//   Tap                      +1 on lift-off
//   Tap and hold             -1 after GESTURE_HOLD_MS, then -1 every GESTURE_REPEAT_MS
//   Swipe up / down          +1 / -1 on lift-off
//   Pan up / down and hold   +1 / -1 after GESTURE_HOLD_MS of the drag, then
//                            again every GESTURE_REPEAT_MS until lift-off
// A mostly-horizontal drag doesn't change the count; when released it is
// reported as a sideways swipe (used to open the history screen).

#define GESTURE_HOLD_MS 500   // hold time before repeating starts
#define GESTURE_REPEAT_MS 100 // repeat interval while still held
#define GESTURE_MOVE_PX 30    // movement that turns a tap into a drag

typedef enum
{
  GestureTouchDown,
  GestureTouchMove,
  GestureTouchUp,
} GestureTouchType;

typedef struct
{
  // Apply +1 or -1 (the shared add/remove action).
  void (*apply)(int delta, void *ctx);
  // Return false if applying `delta` would do nothing (e.g. -1 at zero), so
  // repeating stops.
  bool (*can_apply)(int delta, void *ctx);
  // One-shot timer: call gesture_timer_fired() after `ms`. Starting replaces
  // any pending timer.
  void (*start_timer)(uint32_t ms, void *ctx);
  void (*cancel_timer)(void *ctx);
  // Optional: a mostly-horizontal swipe was released. direction is -1 for
  // left (finger moved right to left), +1 for right.
  void (*swipe_sideways)(int direction, void *ctx);
  void *ctx;
} GestureCallbacks;

void gesture_init(const GestureCallbacks *callbacks);
void gesture_touch(GestureTouchType type, int x, int y);
void gesture_timer_fired(void);
// Abandon any gesture in progress (e.g. when the window disappears).
void gesture_reset(void);
// Only meaningful inside the `apply` callback: true when this is a repeat
// step of a hold (the 2nd, 3rd, ...), false for a tap, a swipe, or the first
// step of a hold. Lets the app buzz only on the first step.
bool gesture_is_repeat(void);
