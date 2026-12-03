#include <pebble.h>
#include "storage.h"
#include "gesture.h"
#include "water_style.h"
#include "history_window.h"
#include "list_window.h"
#include "dev_log.h"
#include "settings.h"
#include "settings_window.h"
#include "units.h"

// --- Look and feel -----------------------------------------------------------
#define EMPTY_COLOR GColorBlack       // 0 glasses
#define FG_COLOR GColorWhite

// Water layer colours and fill amounts come from water_style.c, shared with
// the history screen.

#define NUMBER_FONT FONT_KEY_LECO_60_BOLD_NUMBERS_AM_PM
#define LABEL_BELOW_FONT FONT_KEY_GOTHIC_24_BOLD   // "glasses", on its own line
#define LABEL_INLINE_FONT FONT_KEY_GOTHIC_28_BOLD  // "oz", "mL", "L", next to the number
#define LABEL_INLINE_GAP 4                          // px between number and inline label

// --- Wave on the water's surface ---------------------------------------------
// The surface is a single, uniform sine wave. Each frame shifts it sideways
// so the water looks like it's moving.
#define WAVE_AMP 5            // px, wave height (crest to rest level)
#define WAVE_LEN 130          // px, wavelength (2 waves across the screen)
#define WAVE_SPEED (TRIG_MAX_ANGLE / 40)  // phase step per frame (one wavelength every 2s)
#define WAVE_FRAME_MS 50      // 20 frames per second
// The wave only moves while the backlight is on, so it follows the user's
// backlight timeout setting and pauses (saving battery) when the light goes off.

// Touch gesture timings live in gesture.h; the buttons reuse them.

static Window *s_window;
static Layer *s_canvas;
static GFont s_number_font;
static GFont s_label_below_font;
static GFont s_label_inline_font;

// Everything the canvas draws, worked out in prv_refresh() whenever the
// amount, unit or goal changes, so each animation frame only draws.
static struct {
  char number[12];
  const char *label;   // "" for none
  GFont label_font;
  GRect number_rect;
  GRect label_rect;
  WaterFill fill;
  int front_h;         // height of the front water layer, px
} s_display;

// Timer driving tap-and-hold / pan-and-hold repeats (see gesture.c)
static AppTimer *s_gesture_timer;

// Wave animation state
static int32_t s_wave_phase;
static AppTimer *s_wave_timer;

// --- Drawing -----------------------------------------------------------------

static void prv_refresh(void) {
  if (!s_canvas) return;
  GRect bounds = layer_get_bounds(s_canvas);
  const DayRecord *today = storage_today();
  const UnitDef *unit = units_get(settings_unit());

  // Water: each goal fills the screen once from the bottom (see water_style.h).
  s_display.fill = water_fill_for(today->amount_ml, today->goal_ml);
  s_display.front_h = today->amount_ml > 0 ? water_fill_length(s_display.fill, bounds.size.h) : 0;

  // Number and unit label.
  units_format(unit, today->amount_ml, unit->decimals, true, s_display.number,
               sizeof(s_display.number));
  s_display.label = units_label_for(unit, s_display.number);
  UnitLabelPos pos = s_display.label[0] ? unit->label_pos : UnitLabelNone;

  GRect measure = GRect(0, 0, bounds.size.w, bounds.size.h);
  GSize num = graphics_text_layout_get_content_size(
      s_display.number, s_number_font, measure, GTextOverflowModeFill, GTextAlignmentLeft);
  GSize label = GSizeZero;
  if (pos == UnitLabelInline) {
    label = graphics_text_layout_get_content_size(
        s_display.label, s_label_inline_font, measure, GTextOverflowModeFill, GTextAlignmentLeft);
    if (num.w + LABEL_INLINE_GAP + label.w > bounds.size.w - 16) {
      pos = UnitLabelBelow;  // too wide for one line (very large amounts)
    }
  }
  if (pos == UnitLabelBelow) {
    label = graphics_text_layout_get_content_size(
        s_display.label, s_label_below_font, measure, GTextOverflowModeFill, GTextAlignmentCenter);
  }

  // The number sits in the middle of the screen (nudged for the font's top
  // padding), as before units existed.
  int16_t num_y = (bounds.size.h - num.h) / 2 - 8;
  if (pos == UnitLabelInline) {
    // Number and label side by side, centred together, label sitting on the
    // number's baseline.
    int16_t total_w = num.w + LABEL_INLINE_GAP + label.w;
    int16_t x = (bounds.size.w - total_w) / 2;
    s_display.number_rect = GRect(x, num_y, num.w + 2, num.h + 8);
    s_display.label_rect = GRect(x + num.w + LABEL_INLINE_GAP, num_y + num.h - label.h + 4,
                                 label.w + 2, label.h + 4);
    s_display.label_font = s_label_inline_font;
  } else {
    if (pos == UnitLabelBelow) num_y -= label.h / 2;  // keep the pair centred
    s_display.number_rect = GRect(0, num_y, bounds.size.w, num.h + 8);
    s_display.label_rect = GRect(0, num_y + num.h + 6, bounds.size.w, label.h + 4);
    s_display.label_font = s_label_below_font;
  }
  if (pos == UnitLabelNone) s_display.label = "";

  layer_mark_dirty(s_canvas);
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  int w = bounds.size.w;
  int h = bounds.size.h;
  WaterFill fill = s_display.fill;

  graphics_context_set_fill_color(ctx, fill.back);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  if (s_display.front_h > 0) {
    int surface = h - s_display.front_h;  // rest level of the water's surface
    // Shrink the wave as the layer nears full, so a full goal is completely
    // full with no troughs of the colour behind showing at the top.
    int amp = surface < WAVE_AMP ? surface : WAVE_AMP;

    graphics_context_set_fill_color(ctx, fill.front);
    // One 1px-wide column of water per x, its top following the waves.
    for (int x = 0; x < w; x++) {
      int32_t a = (x * TRIG_MAX_ANGLE / WAVE_LEN + s_wave_phase) % TRIG_MAX_ANGLE;
      int y = surface + amp * sin_lookup(a) / TRIG_MAX_RATIO;
      if (y < 0) y = 0;
      if (y > h) y = h;
      graphics_fill_rect(ctx, GRect(x, y, 1, h - y), 0, GCornerNone);
    }
  }

  graphics_context_set_text_color(ctx, FG_COLOR);
  graphics_draw_text(ctx, s_display.number, s_number_font, s_display.number_rect,
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  if (s_display.label[0]) {
    graphics_draw_text(ctx, s_display.label, s_display.label_font, s_display.label_rect,
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }

#ifdef WATER_DEV
  // Make development builds impossible to mistake for a release build.
  graphics_draw_text(ctx, "DEV", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                     GRect(0, PBL_IF_ROUND_ELSE(14, 4), bounds.size.w, 18),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
#endif
}

// --- Wave animation ----------------------------------------------------------

static void prv_wave_frame(void *ctx) {
  s_wave_timer = NULL;
  s_wave_phase = (s_wave_phase + WAVE_SPEED) % TRIG_MAX_ANGLE;
  layer_mark_dirty(s_canvas);
  // Safety net in case an "off" event is ever missed.
  if (light_is_on()) {
    s_wave_timer = app_timer_register(WAVE_FRAME_MS, prv_wave_frame, NULL);
  }
}

// Start (or resume) the animation if the backlight is on.
static void prv_wave_start(void) {
  if (!s_wave_timer && light_is_on()) {
    s_wave_timer = app_timer_register(WAVE_FRAME_MS, prv_wave_frame, NULL);
  }
}

static void prv_wave_stop(void) {
  if (s_wave_timer) {
    app_timer_cancel(s_wave_timer);
    s_wave_timer = NULL;
  }
}

// Called by the system each time the backlight turns on or fully off.
static void prv_backlight_changed(bool on) {
  DEV_LOG(APP_LOG_LEVEL_DEBUG, "Backlight %s", on ? "on" : "off");
  if (on) {
    prv_wave_start();
  } else {
    prv_wave_stop();
  }
  list_window_backlight_changed(on);
}

// --- Actions -----------------------------------------------------------------
// Every input (tap, hold, swipe, pan-and-hold, buttons) ends up here, so they
// all behave identically: same day rollover, save, redraw and buzz.

// Buzz for a change, following the Vibration setting. `repeat` is true for the
// 2nd, 3rd, ... step of a hold.
static void prv_buzz(int delta, bool repeat) {
  VibrationMode mode = settings_vibration();
  if (mode == VibrationOff || (mode == VibrationOnlyFirst && repeat)) return;
  if (delta > 0) {
    static const uint32_t tick[] = { 40 };
    vibes_enqueue_custom_pattern((VibePattern){ .durations = tick, .num_segments = 1 });
  } else {
    vibes_short_pulse();
  }
}

// delta is +1 or -1 step; a step's size comes from the Units setting.
static void prv_adjust(int delta, bool repeat) {
  storage_check_rollover();  // in case the app was left open past midnight
  uint16_t before = storage_today()->amount_ml;
  storage_add_ml(delta * units_get(settings_unit())->step_ml);
  if (storage_today()->amount_ml == before) return;  // e.g. -1 at zero: no buzz

  prv_refresh();
  prv_wave_start();
  prv_buzz(delta, repeat);
}

// --- Touch (Round 2 / Time 2 touchscreen) ------------------------------------
// Raw touch events go to the gesture recogniser in gesture.c, which calls back
// into prv_adjust() and asks for timers through these callbacks.

static void prv_gesture_apply(int delta, void *ctx) { prv_adjust(delta, gesture_is_repeat()); }

static bool prv_gesture_can_apply(int delta, void *ctx) {
  return delta > 0 || storage_today()->amount_ml > 0;
}

static void prv_gesture_timer_cb(void *ctx) {
  s_gesture_timer = NULL;
  gesture_timer_fired();
}

static void prv_gesture_cancel_timer(void *ctx) {
  if (s_gesture_timer) {
    app_timer_cancel(s_gesture_timer);
    s_gesture_timer = NULL;
  }
}

static void prv_gesture_start_timer(uint32_t ms, void *ctx) {
  prv_gesture_cancel_timer(ctx);
  s_gesture_timer = app_timer_register(ms, prv_gesture_timer_cb, NULL);
}

// Swipe left on the main screen opens the history list.
static void prv_gesture_swipe_sideways(int direction, void *ctx) {
  if (direction < 0) {
    history_window_push();
  }
}

static void prv_touch_handler(const TouchEvent *event, void *ctx) {
  // One touch subscription serves the whole app: send touches to whichever
  // screen is on top.
  if (list_window_is_top()) {
    list_window_handle_touch(event);
    return;
  }
  if (settings_window_is_top()) {
    settings_window_handle_touch(event);
    return;
  }
  if (window_stack_get_top_window() != s_window) return;

  switch (event->type) {
    case TouchEvent_Touchdown:
      gesture_touch(GestureTouchDown, event->x, event->y);
      break;
    case TouchEvent_PositionUpdate:
      gesture_touch(GestureTouchMove, event->x, event->y);
      break;
    case TouchEvent_Liftoff:
      gesture_touch(GestureTouchUp, event->x, event->y);
      break;
  }
}

// --- Buttons (fallback for the emulator / no-touch situations) ---------------
// SELECT or UP: +1   DOWN or long-press SELECT: -1   long-press UP: history
// BACK: exit

static void prv_up_click(ClickRecognizerRef r, void *ctx) { prv_adjust(+1, false); }
static void prv_down_click(ClickRecognizerRef r, void *ctx) {
  prv_adjust(-1, click_recognizer_is_repeating(r));  // DOWN repeats while held
}
static void prv_select_click(ClickRecognizerRef r, void *ctx) { prv_adjust(+1, false); }
static void prv_select_long(ClickRecognizerRef r, void *ctx) { prv_adjust(-1, false); }
static void prv_up_long(ClickRecognizerRef r, void *ctx) { history_window_push(); }

static void prv_click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, prv_up_click);
  window_long_click_subscribe(BUTTON_ID_UP, GESTURE_HOLD_MS, prv_up_long, NULL);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, GESTURE_REPEAT_MS, prv_down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, GESTURE_HOLD_MS, prv_select_long, NULL);
}

// --- Midnight reset while the app is open ------------------------------------

static void prv_day_tick(struct tm *tick_time, TimeUnits changed) {
  if (storage_check_rollover()) {
    prv_refresh();
  }
}

// --- Window / app lifecycle --------------------------------------------------

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
  prv_refresh();
}

static void prv_window_appear(Window *window) {
  prv_refresh();  // Units or Goal may have changed in Settings
  prv_wave_start();
}

static void prv_window_disappear(Window *window) {
  prv_wave_stop();
  gesture_reset();
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

#ifdef WATER_DEV
// Dev builds only: log the last 14 stored days at launch. Left out of normal
// builds entirely, which also skips the storage reads it needs.
static void prv_log_history(void) {
  DayRecord recs[14];
  int n = storage_read_all(recs, 14);
  DEV_LOG(APP_LOG_LEVEL_INFO, "History: %d day(s) stored", storage_history_len());
  for (int i = 0; i < n; i++) {
    DEV_LOG(APP_LOG_LEVEL_INFO, "  %lu: %u mL (goal %u mL)",
            (unsigned long)recs[i].date, recs[i].amount_ml, recs[i].goal_ml);
  }
}
#endif

static void prv_init(void) {
  settings_init();
  storage_init(settings_goal_ml());
#ifdef WATER_DEV
  prv_log_history();
#endif

  s_number_font = fonts_get_system_font(NUMBER_FONT);
  s_label_below_font = fonts_get_system_font(LABEL_BELOW_FONT);
  s_label_inline_font = fonts_get_system_font(LABEL_INLINE_FONT);

  s_window = window_create();
  window_set_background_color(s_window, EMPTY_COLOR);
  window_set_click_config_provider(s_window, prv_click_config);
  window_set_window_handlers(s_window, (WindowHandlers){
    .load = prv_window_load,
    .appear = prv_window_appear,
    .disappear = prv_window_disappear,
    .unload = prv_window_unload,
  });
  // Take raw touch ourselves so the system doesn't also turn a tap into a
  // SELECT press (which would count the glass twice).
  window_set_touch_bridge_disabled(s_window, true);
  window_stack_push(s_window, true);

  gesture_init(&(GestureCallbacks){
    .apply = prv_gesture_apply,
    .can_apply = prv_gesture_can_apply,
    .start_timer = prv_gesture_start_timer,
    .cancel_timer = prv_gesture_cancel_timer,
    .swipe_sideways = prv_gesture_swipe_sideways,
  });
  touch_service_subscribe(prv_touch_handler, NULL);
  tick_timer_service_subscribe(DAY_UNIT, prv_day_tick);
  backlight_service_subscribe(prv_backlight_changed);
}

static void prv_deinit(void) {
  touch_service_unsubscribe();
  tick_timer_service_unsubscribe();
  backlight_service_unsubscribe();
  prv_wave_stop();
  gesture_reset();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
