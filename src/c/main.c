#include <pebble.h>
#include "storage.h"

// --- Look and feel -----------------------------------------------------------
#define EMPTY_COLOR GColorBlack       // 0 glasses
#define FG_COLOR GColorWhite

// Water is drawn in layers, one per `goal` glasses (10 by default):
// 1-10 fills layer 1, 11-20 fills layer 2 on top of it, and so on forever.
// Each layer is a solid colour from this map, lightest first. Layer 1 rises
// over black; every later layer rises over the (full) layer before it. Once
// the map runs out, the darkest colour keeps rising over the second darkest.
// All of these are exact Pebble palette colours, so there is no dithering.
static const GColor8 s_layer_colors[] = {
  { .argb = GColorPictonBlueARGB8 },    // layer 1 (lightest)
  { .argb = GColorBlueMoonARGB8 },      // layer 2
  { .argb = GColorBlueARGB8 },          // layer 3
  { .argb = GColorDukeBlueARGB8 },      // layer 4
  { .argb = GColorOxfordBlueARGB8 },    // layer 5+ (darkest)
};
#define NUM_LAYER_COLORS ((int)ARRAY_LENGTH(s_layer_colors))

#define NUMBER_FONT FONT_KEY_LECO_60_BOLD_NUMBERS_AM_PM

// --- Wave on the water's surface ---------------------------------------------
// The surface is a single, uniform sine wave. Each frame shifts it sideways
// so the water looks like it's moving.
#define WAVE_AMP 5            // px, wave height (crest to rest level)
#define WAVE_LEN 130          // px, wavelength (2 waves across the screen)
#define WAVE_SPEED (TRIG_MAX_ANGLE / 40)  // phase step per frame (one wavelength every 2s)
#define WAVE_FRAME_MS 50      // 20 frames per second
// The wave only moves while the backlight is on, so it follows the user's
// backlight timeout setting and pauses (saving battery) when the light goes off.

// --- Gesture tuning ----------------------------------------------------------
#define HOLD_MS 500           // Hold this long to subtract a glass (fires while still held).
#define REPEAT_MS 200         // Keep holding: subtract another glass this often.
#define MOVE_CANCEL_PX 30     // Dragging further than this cancels the tap/hold.

static Window *s_window;
static Layer *s_canvas;
static GFont s_number_font;
static char s_number_buf[8];

// Touch state
static AppTimer *s_hold_timer;
static bool s_touch_cancelled;
static GPoint s_touch_start;

// Wave animation state
static int32_t s_wave_phase;
static AppTimer *s_wave_timer;

// --- Drawing -----------------------------------------------------------------

static void prv_update_text(void) {
  snprintf(s_number_buf, sizeof(s_number_buf), "%u", storage_today()->count);
  layer_mark_dirty(s_canvas);
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);

  // Water level: each `goal` glasses fills the screen once from the bottom,
  // at height = screen_height / goal * glasses-in-this-layer. Exactly 10, 20,
  // ... shows that layer completely full rather than an empty next layer.
  const DayRecord *today = storage_today();
  int goal = today->goal > 0 ? today->goal : 10;
  int count = today->count;
  int w = bounds.size.w;
  int h = bounds.size.h;

  GColor back = EMPTY_COLOR;
  if (count > 0) {
    int k = (count - 1) / goal;              // 0-based index of the rising layer
    int in_layer = count - k * goal;         // 1..goal
    int front_h = h * in_layer / goal;
    if (k > NUM_LAYER_COLORS - 1) k = NUM_LAYER_COLORS - 1;
    if (k > 0) back = s_layer_colors[k - 1];

    int surface = h - front_h;  // rest level of the water's surface
    // Shrink the wave as the layer nears full, so 10, 20, ... is completely
    // full with no troughs of the colour behind showing at the top.
    int amp = surface < WAVE_AMP ? surface : WAVE_AMP;

    graphics_context_set_fill_color(ctx, back);
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);
    graphics_context_set_fill_color(ctx, s_layer_colors[k]);
    // One 1px-wide column of water per x, its top following the waves.
    for (int x = 0; x < w; x++) {
      int32_t a = (x * TRIG_MAX_ANGLE / WAVE_LEN + s_wave_phase) % TRIG_MAX_ANGLE;
      int y = surface + amp * sin_lookup(a) / TRIG_MAX_RATIO;
      if (y < 0) y = 0;
      if (y > h) y = h;
      graphics_fill_rect(ctx, GRect(x, y, 1, h - y), 0, GCornerNone);
    }
  } else {
    graphics_context_set_fill_color(ctx, back);
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  }

  graphics_context_set_text_color(ctx, FG_COLOR);

  // Number: measure it so it sits exactly in the middle of the screen.
  GRect measure = GRect(0, 0, bounds.size.w, bounds.size.h);
  GSize num_size = graphics_text_layout_get_content_size(
      s_number_buf, s_number_font, measure, GTextOverflowModeFill, GTextAlignmentCenter);
  int16_t num_y = (bounds.size.h - num_size.h) / 2 - 8;  // nudge for font's top padding
  graphics_draw_text(ctx, s_number_buf, s_number_font,
                     GRect(0, num_y, bounds.size.w, num_size.h + 8),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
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
  APP_LOG(APP_LOG_LEVEL_DEBUG, "Backlight %s", on ? "on" : "off");
  if (on) {
    prv_wave_start();
  } else {
    prv_wave_stop();
  }
}

// --- Actions -----------------------------------------------------------------

static void prv_change(int delta) {
  storage_check_rollover();  // in case the app was left open past midnight
  storage_add(delta);
  prv_update_text();
  prv_wave_start();
}

static void prv_increment(void) {
  prv_change(+1);
  static const uint32_t tick[] = { 40 };
  vibes_enqueue_custom_pattern((VibePattern){ .durations = tick, .num_segments = 1 });
}

static void prv_decrement(void) {
  prv_change(-1);
  vibes_short_pulse();
}

// --- Touch (Round 2 touchscreen) ---------------------------------------------

static bool s_holding;  // true once a hold has started subtracting

static void prv_hold_timer_fired(void *ctx) {
  s_hold_timer = NULL;
  if (s_touch_cancelled && !s_holding) return;

  s_holding = true;
  s_touch_cancelled = true;  // the lift-off that follows must not also add one
  if (storage_today()->count == 0) return;  // nothing left to drain
  prv_decrement();
  // Keep draining while the finger stays down; lift-off cancels this timer.
  if (storage_today()->count > 0) {
    s_hold_timer = app_timer_register(REPEAT_MS, prv_hold_timer_fired, NULL);
  }
}

static void prv_cancel_hold_timer(void) {
  if (s_hold_timer) {
    app_timer_cancel(s_hold_timer);
    s_hold_timer = NULL;
  }
}

static void prv_touch_handler(const TouchEvent *event, void *ctx) {
  switch (event->type) {
    case TouchEvent_Touchdown:
      s_touch_start = GPoint(event->x, event->y);
      s_touch_cancelled = false;
      s_holding = false;
      prv_cancel_hold_timer();
      s_hold_timer = app_timer_register(HOLD_MS, prv_hold_timer_fired, NULL);
      break;

    case TouchEvent_PositionUpdate: {
      int dx = event->x - s_touch_start.x;
      int dy = event->y - s_touch_start.y;
      if (dx * dx + dy * dy > MOVE_CANCEL_PX * MOVE_CANCEL_PX) {
        s_touch_cancelled = true;
        prv_cancel_hold_timer();
      }
      break;
    }

    case TouchEvent_Liftoff:
      if (s_hold_timer && !s_touch_cancelled) {
        // Released before the hold time: a tap.
        prv_cancel_hold_timer();
        prv_increment();
      }
      prv_cancel_hold_timer();
      break;
  }
}

// --- Buttons (fallback for the emulator / no-touch situations) ---------------
// SELECT or UP: +1   DOWN or long-press SELECT: -1   BACK: exit

static void prv_up_click(ClickRecognizerRef r, void *ctx) { prv_increment(); }
static void prv_down_click(ClickRecognizerRef r, void *ctx) { prv_decrement(); }
static void prv_select_click(ClickRecognizerRef r, void *ctx) { prv_increment(); }
static void prv_select_long(ClickRecognizerRef r, void *ctx) { prv_decrement(); }

static void prv_click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, prv_up_click);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, REPEAT_MS, prv_down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, HOLD_MS, prv_select_long, NULL);
}

// --- Midnight reset while the app is open ------------------------------------

static void prv_day_tick(struct tm *tick_time, TimeUnits changed) {
  if (storage_check_rollover()) {
    prv_update_text();
  }
}

// --- Window / app lifecycle --------------------------------------------------

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
  prv_update_text();
}

static void prv_window_appear(Window *window) {
  prv_wave_start();
}

static void prv_window_disappear(Window *window) {
  prv_wave_stop();
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
}

static void prv_log_history(void) {
  uint16_t n = storage_history_len();
  APP_LOG(APP_LOG_LEVEL_INFO, "History: %d day(s)", n);
  for (uint16_t i = 0; i < n && i < 14; i++) {
    DayRecord rec;
    if (storage_get(i, &rec)) {
      APP_LOG(APP_LOG_LEVEL_INFO, "  %lu: %u glasses (goal %u)",
              (unsigned long)rec.date, rec.count, rec.goal);
    }
  }
}

static void prv_init(void) {
  storage_init();
  prv_log_history();

  s_number_font = fonts_get_system_font(NUMBER_FONT);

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

  touch_service_subscribe(prv_touch_handler, NULL);
  tick_timer_service_subscribe(DAY_UNIT, prv_day_tick);
  backlight_service_subscribe(prv_backlight_changed);
}

static void prv_deinit(void) {
  touch_service_unsubscribe();
  tick_timer_service_unsubscribe();
  backlight_service_unsubscribe();
  prv_wave_stop();
  prv_cancel_hold_timer();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
