#include "gesture.h"

typedef enum {
  StateIdle,       // no finger down
  StatePress,      // finger down, hasn't moved far: a tap, or a tap-and-hold
  StateDrag,       // vertical drag: a swipe if released, pan-and-hold if held
  StateRepeating,  // hold time passed: applying `s_delta` on a repeat timer
  StateSideways,   // horizontal drag: no count change; a sideways swipe on release
} State;

static GestureCallbacks s_cb;
static State s_state = StateIdle;
static int s_start_x, s_start_y;
static int s_delta;  // what a hold in the current state repeats: +1 or -1
static bool s_repeat;  // true while applying the 2nd, 3rd, ... step of a hold

static int prv_abs(int v) { return v < 0 ? -v : v; }

static void prv_start_timer(uint32_t ms) {
  if (s_cb.start_timer) s_cb.start_timer(ms, s_cb.ctx);
}

static void prv_cancel_timer(void) {
  if (s_cb.cancel_timer) s_cb.cancel_timer(s_cb.ctx);
}

static void prv_apply(int delta) {
  if (s_cb.apply) s_cb.apply(delta, s_cb.ctx);
}

static bool prv_can_apply(int delta) {
  return s_cb.can_apply ? s_cb.can_apply(delta, s_cb.ctx) : true;
}

void gesture_init(const GestureCallbacks *callbacks) {
  s_cb = *callbacks;
  s_state = StateIdle;
}

void gesture_reset(void) {
  prv_cancel_timer();
  s_state = StateIdle;
}

void gesture_touch(GestureTouchType type, int x, int y) {
  switch (type) {
    case GestureTouchDown:
      prv_cancel_timer();
      s_start_x = x;
      s_start_y = y;
      s_state = StatePress;
      s_delta = -1;  // tap-and-hold removes
      prv_start_timer(GESTURE_HOLD_MS);
      break;

    case GestureTouchMove: {
      if (s_state != StatePress) break;  // direction is locked once decided
      int dx = x - s_start_x;
      int dy = y - s_start_y;
      if (prv_abs(dy) >= GESTURE_MOVE_PX && prv_abs(dy) > prv_abs(dx)) {
        // Vertical drag. Screen y grows downward, so up is negative.
        s_state = StateDrag;
        s_delta = dy < 0 ? +1 : -1;
        prv_start_timer(GESTURE_HOLD_MS);  // pan-and-hold time starts now
      } else if (prv_abs(dx) >= GESTURE_MOVE_PX) {
        s_state = StateSideways;
        prv_cancel_timer();
      }
      break;
    }

    case GestureTouchUp:
      prv_cancel_timer();
      if (s_state == StatePress) {
        prv_apply(+1);       // tap
      } else if (s_state == StateDrag) {
        prv_apply(s_delta);  // swipe
      } else if (s_state == StateSideways && s_cb.swipe_sideways &&
                 prv_abs(x - s_start_x) >= GESTURE_MOVE_PX) {
        s_cb.swipe_sideways(x < s_start_x ? -1 : +1, s_cb.ctx);
      }
      // Repeating: everything has already happened.
      s_state = StateIdle;
      break;
  }
}

void gesture_timer_fired(void) {
  if (s_state != StatePress && s_state != StateDrag && s_state != StateRepeating) {
    return;
  }
  bool repeat = s_state == StateRepeating;  // false for the first step of a hold
  s_state = StateRepeating;
  if (!prv_can_apply(s_delta)) return;  // e.g. already at zero: stop
  s_repeat = repeat;
  prv_apply(s_delta);
  s_repeat = false;
  if (prv_can_apply(s_delta)) {
    prv_start_timer(GESTURE_REPEAT_MS);
  }
}

bool gesture_is_repeat(void) {
  return s_repeat;
}
