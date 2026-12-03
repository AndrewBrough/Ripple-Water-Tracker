#include "list_window.h"
#include "menu_drag.h"
#include "water_style.h"
#include "dev_log.h"

#define ROW_HEIGHT PBL_IF_ROUND_ELSE(40, 38)
#define TEXT_INSET 10        // gap between the screen edge and the text
#define TEXT_BAND 26         // height of the text, for fitting it inside the circle
#define TEXT_GAP 8           // minimum space between the label and the value
#define UNIT_GAP 3           // space between the value and its unit
#define WIDTHS_PER_ROW 3     // label, value, unit
// Title block at the top of the list (scrolls with it): the title in the
// Settings title style, and a subtitle under it in the Settings value style.
#define HEADER_HEIGHT 64
#define TITLE_Y 4
#define SUBTITLE_Y 36
#define SUBTITLE_COLOR GColorPictonBlue
#define SUBTITLE_LEAD "Goal"   // white, before the blue subtitle
#define SUBTITLE_GAP 5
#define MAX_OPEN 4           // list screens that can be stacked at once

// --- Wave on the right edge of each row's water ------------------------------
// One sine wave runs down the whole screen (its phase depends on the screen y,
// not the row), so the edges of neighbouring rows line up into one continuous
// wave. Each frame shifts it along. Cheaper than the main screen's wave: 10
// frames per second, only while the backlight is on, paused while scrolling.
#define WAVE_AMP 3                        // px, how far the edge moves in and out
#define WAVE_LEN 48                       // px, wavelength down the screen
#define WAVE_SPEED (TRIG_MAX_ANGLE / 20)  // phase step per frame (a wave every 2s)
#define WAVE_FRAME_MS 100                 // 10 frames per second
#define WAVE_SCROLL_PAUSE 3               // frames to hold still after a scroll
#define WAVE_TABLE_H 260                  // tallest screen (Round 2)

typedef struct {
  Window *window;
  MenuLayer *menu;
  ListRow *rows;
  int num_rows;
  int16_t *text_widths;  // per row: label, value and unit widths (-1 = not measured yet)
  ListWindowActions actions;
  const char *title;
  char subtitle[32];
  int16_t lead_w, subtitle_w;  // measured with the subtitle, for centring both
  MenuDrag drag;  // touch scrolling and swipes (menu_drag.c)
  bool appeared;  // shown at least once (the first appear needs no refresh)
  AppTimer *wave_timer;
  int32_t wave_phase;
  int wave_pause;        // frames left to hold the wave still after scrolling
} ListWindow;

static ListWindow *s_open[MAX_OPEN];
static GFont s_label_font;
static GFont s_value_font;
static GFont s_unit_font;
static GFont s_title_font;
static GFont s_subtitle_font;
// Wave offset (-WAVE_AMP..WAVE_AMP) for each screen row, for the current frame.
// Shared by every row, so the sine maths is done once per frame.
static int8_t s_wave[WAVE_TABLE_H];

#ifdef WATER_DEV
// Dev builds log how long the rows take to draw, to check the wave's cost on
// a real watch with `pebble logs`.
static uint32_t s_prof_ms, s_prof_frames;
static uint32_t prv_now_ms(void) {
  time_t s;
  uint16_t ms;
  time_ms(&s, &ms);
  return (uint32_t)s * 1000 + ms;
}
#endif

#ifdef PBL_ROUND
static int prv_abs(int v) { return v < 0 ? -v : v; }  // only the round text inset needs it
#endif
static int prv_min(int a, int b) { return a < b ? a : b; }

static ListWindow *prv_find(Window *window) {
  for (int i = 0; i < MAX_OPEN; i++) {
    if (s_open[i] && s_open[i]->window == window) return s_open[i];
  }
  return NULL;
}

// --- Wave animation ----------------------------------------------------------

static void prv_wave_compute(int32_t phase) {
  for (int y = 0; y < WAVE_TABLE_H; y++) {
    int32_t a = (y * TRIG_MAX_ANGLE / WAVE_LEN + phase) % TRIG_MAX_ANGLE;
    s_wave[y] = (int8_t)(WAVE_AMP * sin_lookup(a) / TRIG_MAX_RATIO);
  }
}

static void prv_wave_frame(void *ctx) {
  ListWindow *lw = ctx;
  lw->wave_timer = NULL;
  if (lw->wave_pause > 0) {
    lw->wave_pause--;  // scrolling: the list is redrawing anyway, hold still
  } else if (!menu_drag_is_scrolling(&lw->drag)) {
    lw->wave_phase = (lw->wave_phase + WAVE_SPEED) % TRIG_MAX_ANGLE;
    prv_wave_compute(lw->wave_phase);
    layer_mark_dirty(menu_layer_get_layer(lw->menu));
  }
#ifdef WATER_DEV
  if (++s_prof_frames == 20) {
    DEV_LOG(APP_LOG_LEVEL_DEBUG, "List rows: %lu ms per frame (avg of 20)",
            (unsigned long)(s_prof_ms / s_prof_frames));
    s_prof_ms = s_prof_frames = 0;
  }
#endif
  // Safety net in case a backlight "off" event is ever missed.
  if (light_is_on()) {
    lw->wave_timer = app_timer_register(WAVE_FRAME_MS, prv_wave_frame, lw);
  }
}

static void prv_wave_start(ListWindow *lw) {
  if (lw && !lw->wave_timer && light_is_on()) {
    lw->wave_timer = app_timer_register(WAVE_FRAME_MS, prv_wave_frame, lw);
  }
}

static void prv_wave_stop(ListWindow *lw) {
  if (lw && lw->wave_timer) {
    app_timer_cancel(lw->wave_timer);
    lw->wave_timer = NULL;
  }
}

void list_window_backlight_changed(bool on) {
  ListWindow *lw = prv_find(window_stack_get_top_window());
  if (on) {
    prv_wave_start(lw);
  } else {
    prv_wave_stop(lw);
  }
}

// --- Drawing -----------------------------------------------------------------

// How far in from the cell's left/right edge the text must start to be fully
// visible. On a round screen that depends on how far the row is from the
// centre, since the visible width shrinks towards the top and bottom.
static int prv_text_inset(ListWindow *lw, int cell_screen_y, GRect b) {
#ifdef PBL_ROUND
  GRect screen = layer_get_bounds(window_get_root_layer(lw->window));
  int r = screen.size.w / 2;
  int cy = screen.size.h / 2;
  int text_mid = cell_screen_y + b.size.h / 2;
  int top = text_mid - TEXT_BAND / 2 - cy;
  int bottom = text_mid + TEXT_BAND / 2 - cy;
  // The text corner furthest from the centre line is the one the rim clips.
  int dy = prv_abs(top) > prv_abs(bottom) ? prv_abs(top) : prv_abs(bottom);
  if (dy >= r) return b.size.w / 2;  // row is off the visible circle
  // Half the visible chord width at that height: sqrt(r^2 - dy^2).
  int target = r * r - dy * dy, half = 0;
  while ((half + 1) * (half + 1) <= target) half++;
  return (r - half) + TEXT_INSET;
#else
  return TEXT_INSET;
#endif
}

static uint16_t prv_num_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return ((ListWindow *)ctx)->num_rows;
}

static int16_t prv_cell_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return ROW_HEIGHT;
}

static void prv_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *index, void *data) {
  ListWindow *lw = data;
  if (index->row >= lw->num_rows) return;
#ifdef WATER_DEV
  uint32_t prof_start = prv_now_ms();
#endif
  const ListRow *row = &lw->rows[index->row];
  GRect b = layer_get_bounds(cell_layer);
  int w = b.size.w;
  int cell_screen_y = layer_convert_point_to_screen(cell_layer, GPoint(0, 0)).y;

  // Water, filling left to right exactly like the main screen fills upward,
  // with a wavy right edge. The wave shrinks to nothing for empty and
  // completely full rows, like the main screen at 0 and at 10, 20, ...
  WaterFill fill = water_fill_for(row->amount, row->goal);
  graphics_context_set_fill_color(ctx, fill.back);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  int fill_w = row->amount > 0 ? water_fill_length(fill, w) : 0;
  if (fill_w > 0) {
    graphics_context_set_fill_color(ctx, fill.front);
    int amp = prv_min(WAVE_AMP, prv_min(fill_w, w - fill_w));
    if (amp == 0) {
      graphics_fill_rect(ctx, GRect(0, 0, fill_w, b.size.h), 0, GCornerNone);
    } else {
      for (int y = 0; y < b.size.h; y++) {
        int sy = cell_screen_y + y;
        int offset = (sy >= 0 && sy < WAVE_TABLE_H) ? s_wave[sy] * amp / WAVE_AMP : 0;
        graphics_fill_rect(ctx, GRect(0, y, fill_w + offset, 1), 0, GCornerNone);
      }
    }
  }

  // Thin divider so neighbouring rows of the same colour stay distinct.
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_draw_line(ctx, GPoint(0, b.size.h - 1), GPoint(w, b.size.h - 1));

  if (menu_cell_layer_is_highlighted(cell_layer)) {
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 3);
    graphics_draw_rect(ctx, GRect(1, 1, w - 2, b.size.h - 3));
    graphics_context_set_stroke_width(ctx, 1);
  }

  graphics_context_set_text_color(ctx, GColorWhite);
  int inset = prv_text_inset(lw, cell_screen_y, b);
  int text_w = w - 2 * inset;

  // Text widths never change, so measure each row once and remember it.
  int16_t *widths = &lw->text_widths[index->row * WIDTHS_PER_ROW];
  if (widths[0] < 0) {
    GRect measure = GRect(0, 0, w, 30);
    widths[0] = graphics_text_layout_get_content_size(
        row->label, s_label_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w;
    widths[1] = graphics_text_layout_get_content_size(
        row->value, s_value_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w;
    widths[2] = row->unit[0] ? graphics_text_layout_get_content_size(
        row->unit, s_unit_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w + UNIT_GAP : 0;
  }
  // Near the round rim the row gets too narrow for both texts; rather than
  // let them overlap, leave that row's text off until it scrolls nearer.
  // If the unit doesn't fit too (e.g. "glasses" on a long month name),
  // show the value without it rather than hiding the whole row's text.
  int unit_w = widths[0] + TEXT_GAP + widths[1] + widths[2] <= text_w ? widths[2] : 0;
  if (widths[0] + TEXT_GAP + widths[1] + unit_w <= text_w) {
    graphics_draw_text(ctx, row->label, s_label_font,
                       GRect(inset, (b.size.h - 24) / 2 - 6, text_w, 30),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    // Value right-aligned, with its unit (if any) after it in smaller text,
    // sitting on the value's baseline like the main screen.
    graphics_draw_text(ctx, row->value, s_value_font,
                       GRect(inset, (b.size.h - 26) / 2 - 1, text_w - unit_w, 30),
                       GTextOverflowModeFill, GTextAlignmentRight, NULL);
    if (unit_w > 0) {
      graphics_draw_text(ctx, row->unit, s_unit_font,
                         GRect(inset, (b.size.h - 18) / 2 + 1, text_w, 24),
                         GTextOverflowModeFill, GTextAlignmentRight, NULL);
    }
  }
#ifdef WATER_DEV
  s_prof_ms += prv_now_ms() - prof_start;
#endif
}

static void prv_select_click(MenuLayer *menu, MenuIndex *index, void *ctx) {
  ListWindow *lw = ctx;
  if (lw->actions.next) lw->actions.next();
}

static void prv_selection_changed(MenuLayer *menu, MenuIndex new_index, MenuIndex old_index,
                                  void *ctx) {
  ((ListWindow *)ctx)->wave_pause = WAVE_SCROLL_PAUSE;
}

// --- Touch -------------------------------------------------------------------

bool list_window_is_top(void) {
  return prv_find(window_stack_get_top_window()) != NULL;
}

void list_window_handle_touch(const TouchEvent *event) {
  ListWindow *lw = prv_find(window_stack_get_top_window());
  if (!lw || !lw->menu) return;
  // Shared with Settings (menu_drag.c). The wave holds still while dragging.
  switch (menu_drag_handle(&lw->drag, event)) {
    case MenuDragSwipeRight:
      window_stack_pop(true);  // back
      break;
    case MenuDragSwipeLeft:
      if (lw->actions.next) lw->actions.next();  // next screen
      break;
    default:
      break;
  }
}

// --- Title ---------------------------------------------------------------------

// Worked out when the screen opens and when it comes back, not every frame.
static void prv_update_subtitle(ListWindow *lw) {
  lw->subtitle[0] = '\0';
  if (lw->actions.subtitle) lw->actions.subtitle(lw->subtitle, sizeof(lw->subtitle));
  GRect measure = GRect(0, 0, 400, 30);
  lw->lead_w = graphics_text_layout_get_content_size(
      SUBTITLE_LEAD, s_subtitle_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w;
  lw->subtitle_w = graphics_text_layout_get_content_size(
      lw->subtitle, s_subtitle_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w;
}

static int16_t prv_header_height(MenuLayer *menu, uint16_t section, void *ctx) {
  return HEADER_HEIGHT;
}

static void prv_draw_header(GContext *ctx, const Layer *cell_layer, uint16_t section, void *data) {
  ListWindow *lw = data;
  GRect b = layer_get_bounds(cell_layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, lw->title ? lw->title : "", s_title_font,
                     GRect(0, TITLE_Y, b.size.w, 30), GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);
  if (!lw->subtitle[0]) return;
  // "Goal" in white then the subtitle in blue, centred together.
  int x = (b.size.w - (lw->lead_w + SUBTITLE_GAP + lw->subtitle_w)) / 2;
  graphics_draw_text(ctx, SUBTITLE_LEAD, s_subtitle_font,
                     GRect(x, SUBTITLE_Y, lw->lead_w + 4, 24), GTextOverflowModeFill,
                     GTextAlignmentLeft, NULL);
  graphics_context_set_text_color(ctx, SUBTITLE_COLOR);
  graphics_draw_text(ctx, lw->subtitle, s_subtitle_font,
                     GRect(x + lw->lead_w + SUBTITLE_GAP, SUBTITLE_Y, lw->subtitle_w + 4, 24),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

// --- Window ---------------------------------------------------------------------

static void prv_window_load(Window *window) {
  ListWindow *lw = window_get_user_data(window);
  Layer *root = window_get_root_layer(window);
  s_label_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_value_font = fonts_get_system_font(FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM);
  s_unit_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_title_font = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  s_subtitle_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  prv_update_subtitle(lw);
  prv_wave_compute(lw->wave_phase);

  lw->menu = menu_layer_create(layer_get_bounds(root));
  menu_drag_init(&lw->drag, lw->menu, ROW_HEIGHT, lw->num_rows);
  menu_layer_set_callbacks(lw->menu, lw, (MenuLayerCallbacks){
    .get_num_rows = prv_num_rows,
    .get_cell_height = prv_cell_height,
    .get_header_height = prv_header_height,
    .draw_header = prv_draw_header,
    .draw_row = prv_draw_row,
    .select_click = prv_select_click,
    .selection_changed = prv_selection_changed,
  });
  menu_layer_set_normal_colors(lw->menu, GColorBlack, GColorWhite);
  menu_layer_set_highlight_colors(lw->menu, GColorBlack, GColorWhite);
  menu_layer_set_center_focused(lw->menu, PBL_IF_ROUND_ELSE(true, false));
  menu_layer_set_click_config_onto_window(lw->menu, window);  // UP/DOWN scroll, BACK closes
  layer_add_child(root, menu_layer_get_layer(lw->menu));
}

static void prv_window_appear(Window *window) {
  ListWindow *lw = window_get_user_data(window);
  if (lw->actions.refresh && lw->appeared) {
    // Back from another screen (e.g. Settings changed the unit): let the
    // owner rewrite the rows, then re-measure their text.
    lw->actions.refresh(lw->rows, lw->num_rows);
    prv_update_subtitle(lw);
    for (int i = 0; i < WIDTHS_PER_ROW * lw->num_rows; i++) lw->text_widths[i] = -1;
    menu_layer_reload_data(lw->menu);
  }
  lw->appeared = true;
  prv_wave_compute(lw->wave_phase);  // another list may have changed the table
  prv_wave_start(lw);
}

static void prv_window_disappear(Window *window) {
  prv_wave_stop(window_get_user_data(window));
}

static void prv_window_unload(Window *window) {
  ListWindow *lw = window_get_user_data(window);
  for (int i = 0; i < MAX_OPEN; i++) {
    if (s_open[i] == lw) s_open[i] = NULL;
  }
  prv_wave_stop(lw);
  if (lw->actions.closed) lw->actions.closed();
  menu_layer_destroy(lw->menu);
  free(lw->rows);
  free(lw->text_widths);
  window_destroy(window);
  free(lw);
}

void list_window_push(const char *title, ListRow *rows, int num_rows, ListWindowActions actions) {
  int slot = -1;
  for (int i = 0; i < MAX_OPEN; i++) {
    if (!s_open[i]) { slot = i; break; }
  }
  if (!rows) num_rows = 0;
  ListWindow *lw = slot >= 0 ? calloc(1, sizeof(ListWindow)) : NULL;
  int16_t *widths = lw ? malloc(sizeof(int16_t) * WIDTHS_PER_ROW * (num_rows > 0 ? num_rows : 1)) : NULL;
  if (!lw || !widths) {
    free(lw);
    free(widths);
    free(rows);
    if (actions.closed) actions.closed();  // the screen never opened: release now
    return;
  }
  for (int i = 0; i < WIDTHS_PER_ROW * num_rows; i++) widths[i] = -1;

  lw->rows = rows;
  lw->num_rows = num_rows;
  lw->text_widths = widths;
  lw->actions = actions;
  lw->title = title;
  lw->window = window_create();
  s_open[slot] = lw;

  window_set_user_data(lw->window, lw);
  window_set_background_color(lw->window, GColorBlack);
  window_set_window_handlers(lw->window, (WindowHandlers){
    .load = prv_window_load,
    .appear = prv_window_appear,
    .disappear = prv_window_disappear,
    .unload = prv_window_unload,
  });
  // We scroll by touch ourselves (see list_window_handle_touch).
  window_set_touch_bridge_disabled(lw->window, true);
  window_stack_push(lw->window, true);
}
