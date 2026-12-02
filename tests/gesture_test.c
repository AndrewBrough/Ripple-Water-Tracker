// Host-side unit tests for src/c/gesture.c (no Pebble SDK needed).
//
//   gcc -Wall -Isrc/c tests/gesture_test.c src/c/gesture.c -o build/gesture_test && ./build/gesture_test

#include <stdio.h>
#include <stdlib.h>
#include "gesture.h"

// --- Fake world: a counter and a single one-shot timer -----------------------

static int s_count;
static int s_timer_ms = -1;  // -1 = no timer pending
static int s_sideways;       // last sideways swipe reported: -1, +1, or 0 for none

#define HOLD GESTURE_HOLD_MS
#define R GESTURE_REPEAT_MS  // tests hold for any repeat interval above 60ms

static int s_firsts, s_repeats;  // applies reported as first step / repeat step

static void fake_apply(int delta, void *ctx) {
  if (gesture_is_repeat()) s_repeats++; else s_firsts++;
  s_count += delta;
  if (s_count < 0) s_count = 0;
}
static bool fake_can_apply(int delta, void *ctx) { return delta > 0 || s_count > 0; }
static void fake_start_timer(uint32_t ms, void *ctx) { s_timer_ms = (int)ms; }
static void fake_cancel_timer(void *ctx) { s_timer_ms = -1; }
static void fake_swipe_sideways(int direction, void *ctx) { s_sideways = direction; }

static void reset(int count) {
  s_count = count;
  s_timer_ms = -1;
  s_sideways = 0;
  s_firsts = s_repeats = 0;
  gesture_init(&(GestureCallbacks){
    .apply = fake_apply,
    .can_apply = fake_can_apply,
    .start_timer = fake_start_timer,
    .cancel_timer = fake_cancel_timer,
    .swipe_sideways = fake_swipe_sideways,
  });
}

// Let `ms` pass, firing the timer whenever it comes due.
static void wait(int ms) {
  while (s_timer_ms >= 0 && s_timer_ms <= ms) {
    ms -= s_timer_ms;
    s_timer_ms = -1;
    gesture_timer_fired();
  }
  if (s_timer_ms >= 0) s_timer_ms -= ms;
}

static void down(int x, int y) { gesture_touch(GestureTouchDown, x, y); }
static void move(int x, int y) { gesture_touch(GestureTouchMove, x, y); }
static void up(int x, int y) { gesture_touch(GestureTouchUp, x, y); }

// Drag from (x, y0) to (x, y1) in a few steps, 20ms apart.
static void drag(int x, int y0, int y1) {
  for (int i = 1; i <= 4; i++) {
    move(x, y0 + (y1 - y0) * i / 4);
    wait(20);
  }
}

static int s_failures;
#define EXPECT(name, actual, expected)                                         \
  do {                                                                         \
    int a_ = (actual), e_ = (expected);                                        \
    printf("%-48s %s (got %d, want %d)\n", name, a_ == e_ ? "ok  " : "FAIL", a_, e_); \
    if (a_ != e_) s_failures++;                                                \
  } while (0)

int main(void) {
  // Tap
  reset(5); down(130, 130); wait(100); up(130, 130);
  EXPECT("tap adds one", s_count, 6);

  reset(5); down(130, 130); move(140, 135); wait(100); up(140, 135);
  EXPECT("tap with small jitter still adds one", s_count, 6);

  // Tap and hold
  reset(5); down(130, 130); wait(HOLD - 1); up(130, 130);
  EXPECT("release just before hold time is a tap", s_count, 6);

  reset(20); down(130, 130); wait(HOLD);
  EXPECT("hold removes one at hold time, finger still down", s_count, 19);
  wait(4 * R); up(130, 130);
  EXPECT("hold keeps removing every repeat interval", s_count, 15);

  reset(2); down(130, 130); wait(3000); up(130, 130);
  EXPECT("hold stops at zero", s_count, 0);
  EXPECT("no timer left running at zero", s_timer_ms, -1);

  // Swipes up / down
  reset(5); down(130, 200); drag(130, 200, 100); up(130, 100);
  EXPECT("swipe up adds one", s_count, 6);
  EXPECT("swipe up is not reported as sideways", s_sideways, 0);

  reset(5); down(130, 60); drag(130, 60, 160); up(130, 160);
  EXPECT("swipe down removes one", s_count, 4);

  reset(0); down(130, 60); drag(130, 60, 160); up(130, 160);
  EXPECT("swipe down at zero stays zero", s_count, 0);

  reset(5); down(130, 130); move(150, 90); up(150, 90);
  EXPECT("mostly-vertical diagonal up adds one", s_count, 6);

  // Sideways swipes (open history), never change the count
  reset(5); down(200, 130); move(150, 135); move(80, 130); up(80, 130);
  EXPECT("swipe left: count unchanged", s_count, 5);
  EXPECT("swipe left reported as -1", s_sideways, -1);

  reset(5); down(60, 130); move(110, 130); move(180, 130); up(180, 130);
  EXPECT("swipe right: count unchanged", s_count, 5);
  EXPECT("swipe right reported as +1", s_sideways, 1);

  reset(5); down(130, 130); move(170, 150); up(170, 150);
  EXPECT("mostly-horizontal diagonal: count unchanged", s_count, 5);
  EXPECT("mostly-horizontal diagonal reported as +1", s_sideways, 1);

  reset(5); down(130, 130); move(180, 130); move(135, 130); up(135, 130);
  EXPECT("sideways then back to start: not reported", s_sideways, 0);

  reset(5); down(200, 130); move(80, 130); wait(2000); up(80, 130);
  EXPECT("sideways hold does not repeat anything", s_count, 5);

  // Pan and hold (drag() takes 80ms; the drag is recognised 20ms in)
  reset(5); down(130, 200); drag(130, 200, 120); wait(HOLD);
  EXPECT("pan up and hold adds one at hold time", s_count, 6);
  wait(3 * R); up(130, 120);
  EXPECT("pan up and hold keeps adding every repeat", s_count, 9);

  reset(10); down(130, 60); drag(130, 60, 140); wait(HOLD);
  EXPECT("pan down and hold removes one at hold time", s_count, 9);
  wait(3 * R); up(130, 140);
  EXPECT("pan down and hold keeps removing every repeat", s_count, 6);

  reset(5); down(130, 200); wait(HOLD - 100); drag(130, 200, 120); wait(HOLD - 200); up(130, 120);
  EXPECT("pan hold timer restarts when the drag starts", s_count, 6);

  reset(5); down(130, 200); drag(130, 200, 120); wait(HOLD); wait(2 * R);
  move(130, 260); wait(R); up(130, 260);
  EXPECT("direction stays locked during pan and hold", s_count, 9);

  reset(5); down(130, 200); drag(130, 200, 120); wait(HOLD + R); up(130, 120); wait(2000);
  EXPECT("lifting off stops pan and hold", s_count, 7);

  // First step vs repeat (used to buzz only on the first step)
  reset(5); down(130, 130); up(130, 130); down(130, 130); up(130, 130);
  EXPECT("taps are never repeats", s_repeats, 0);
  reset(20); down(130, 130); wait(HOLD + 3 * R); up(130, 130);
  EXPECT("tap and hold: one first step", s_firsts, 1);
  EXPECT("tap and hold: the rest are repeats", s_repeats, 3);
  reset(5); down(130, 200); drag(130, 200, 120); wait(HOLD + 2 * R); up(130, 120);
  EXPECT("pan and hold: one first step", s_firsts, 1);
  EXPECT("pan and hold: the rest are repeats", s_repeats, 2);
  EXPECT("not a repeat outside apply", gesture_is_repeat(), 0);

  printf("\n%s (%d failure%s)\n", s_failures ? "FAILED" : "ALL PASSED", s_failures,
         s_failures == 1 ? "" : "s");
  return s_failures ? 1 : 0;
}
