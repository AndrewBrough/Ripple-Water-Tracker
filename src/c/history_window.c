#include "history_window.h"
#include "history.h"
#include "storage.h"
#include "water_style.h"
#include "dev_data.h"

#define ROW_HEIGHT PBL_IF_ROUND_ELSE(48, 44)
#define TEXT_INSET 10        // gap between the screen edge and the text
#define TEXT_BAND 26         // height of the text, for fitting it inside the circle
#define SCROLL_START_PX 10   // vertical movement before a drag starts scrolling
#define CLOSE_SWIPE_PX 40    // swipe right at least this far to close

static Window *s_window;
static MenuLayer *s_menu;
static GFont s_date_font;
static GFont s_count_font;
static HistoryRow *s_rows;
static int s_num_rows;

// Touch scrolling state
typedef enum { TouchNone, TouchScroll, TouchSideways } TouchMode;
static TouchMode s_touch_mode;
static GPoint s_touch_start;
static int s_touch_start_row;

static int prv_abs(int v) { return v < 0 ? -v : v; }

static const char *const MONTHS[] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

// --- Data --------------------------------------------------------------------

static void prv_load_rows(void) {
  storage_check_rollover();
  const DayRecord *today = storage_today();
  int num_real = storage_history_len();

  int capacity = num_real;
#ifdef WATER_DEV_DATA
  capacity += DEV_DATA_DAYS;
#endif
  HistoryRow *records = malloc(sizeof(HistoryRow) * (capacity > 0 ? capacity : 1));
  s_rows = malloc(sizeof(HistoryRow) * HISTORY_MAX_ROWS);
  if (!records || !s_rows) {
    free(records);
    s_num_rows = 0;
    return;
  }

  int n = 0;
#ifdef WATER_DEV_DATA
  // Simulated days go first so any real record for the same day wins.
  n += dev_data_fill(records, DEV_DATA_DAYS, today->date);
#endif
  for (int i = 0; i < num_real; i++) {
    DayRecord rec;
    if (storage_get(i, &rec)) {
      records[n++] = (HistoryRow){ .date = rec.date, .count = rec.count, .goal = rec.goal };
    }
  }

  s_num_rows = history_build_rows(records, n, today->date, today->goal, s_rows, HISTORY_MAX_ROWS);
  free(records);
}

// --- Menu callbacks ----------------------------------------------------------

static uint16_t prv_num_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return s_num_rows;
}

static int16_t prv_cell_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return ROW_HEIGHT;
}

// How far in from the cell's left/right edge the text must start to be fully
// visible. On a round screen that depends on how far the row is from the
// centre, since the visible width shrinks towards the top and bottom.
static int prv_text_inset(const Layer *cell_layer, GRect b) {
#ifdef PBL_ROUND
  GRect screen = layer_get_bounds(window_get_root_layer(s_window));
  int r = screen.size.w / 2;
  int cy = screen.size.h / 2;
  int text_mid = layer_convert_point_to_screen(cell_layer, GPoint(0, b.size.h / 2)).y;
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

static void prv_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *index, void *data) {
  if (index->row >= s_num_rows) return;
  const HistoryRow *row = &s_rows[index->row];
  GRect b = layer_get_bounds(cell_layer);

  // Water, filling left to right exactly like the main screen fills upward.
  WaterFill fill = water_fill_for(row->count, row->goal);
  graphics_context_set_fill_color(ctx, fill.back);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  if (row->count > 0) {
    graphics_context_set_fill_color(ctx, fill.front);
    graphics_fill_rect(ctx, GRect(0, 0, water_fill_length(fill, b.size.w), b.size.h), 0, GCornerNone);
  }

  // Thin divider so neighbouring rows of the same colour stay distinct.
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_draw_line(ctx, GPoint(0, b.size.h - 1), GPoint(b.size.w, b.size.h - 1));

  if (menu_cell_layer_is_highlighted(cell_layer)) {
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 3);
    graphics_draw_rect(ctx, GRect(1, 1, b.size.w - 2, b.size.h - 3));
    graphics_context_set_stroke_width(ctx, 1);
  }

  // "Dec 2" on the left, the count on the right.
  char date_buf[8];
  uint32_t month = row->date / 100 % 100;
  snprintf(date_buf, sizeof(date_buf), "%s %d",
           (month >= 1 && month <= 12) ? MONTHS[month - 1] : "?", (int)(row->date % 100));
  char count_buf[8];
  snprintf(count_buf, sizeof(count_buf), "%u", row->count);

  graphics_context_set_text_color(ctx, GColorWhite);
  int inset = prv_text_inset(cell_layer, b);
  int text_w = b.size.w - 2 * inset;
  graphics_draw_text(ctx, date_buf, s_date_font,
                     GRect(inset, (b.size.h - 24) / 2 - 6, text_w, 30),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_draw_text(ctx, count_buf, s_count_font,
                     GRect(inset, (b.size.h - 26) / 2 - 1, text_w, 30),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
}

// --- Touch -------------------------------------------------------------------

static void prv_select_row(int row) {
  if (row < 0) row = 0;
  if (row > s_num_rows - 1) row = s_num_rows - 1;
  if (row < 0) return;
  if (menu_layer_get_selected_index(s_menu).row != row) {
    menu_layer_set_selected_index(s_menu, MenuIndex(0, row), MenuRowAlignCenter, false);
  }
}

bool history_window_is_top(void) {
  return s_window && window_stack_get_top_window() == s_window;
}

void history_window_handle_touch(const TouchEvent *event) {
  if (!s_menu) return;
  int dx = event->x - s_touch_start.x;
  int dy = event->y - s_touch_start.y;
  switch (event->type) {
    case TouchEvent_Touchdown:
      s_touch_start = GPoint(event->x, event->y);
      s_touch_start_row = menu_layer_get_selected_index(s_menu).row;
      s_touch_mode = TouchNone;
      break;

    case TouchEvent_PositionUpdate:
      if (s_touch_mode == TouchNone) {
        if (prv_abs(dy) >= SCROLL_START_PX && prv_abs(dy) >= prv_abs(dx)) {
          s_touch_mode = TouchScroll;
        } else if (prv_abs(dx) >= SCROLL_START_PX) {
          s_touch_mode = TouchSideways;
        }
      }
      if (s_touch_mode == TouchScroll) {
        // The list follows the finger: drag up to move to older days.
        prv_select_row(s_touch_start_row - dy / ROW_HEIGHT);
      }
      break;

    case TouchEvent_Liftoff:
      if (s_touch_mode == TouchSideways && dx >= CLOSE_SWIPE_PX) {
        window_stack_pop(true);
      }
      s_touch_mode = TouchNone;
      break;
  }
}

// --- Window ------------------------------------------------------------------

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_date_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_count_font = fonts_get_system_font(FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM);
  prv_load_rows();

  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = prv_num_rows,
    .get_cell_height = prv_cell_height,
    .draw_row = prv_draw_row,
  });
  menu_layer_set_normal_colors(s_menu, GColorBlack, GColorWhite);
  menu_layer_set_highlight_colors(s_menu, GColorBlack, GColorWhite);
  menu_layer_set_center_focused(s_menu, PBL_IF_ROUND_ELSE(true, false));
  menu_layer_set_click_config_onto_window(s_menu, window);  // UP/DOWN scroll, BACK closes
  layer_add_child(root, menu_layer_get_layer(s_menu));
}

static void prv_window_unload(Window *window) {
  menu_layer_destroy(s_menu);
  s_menu = NULL;
  free(s_rows);
  s_rows = NULL;
  s_num_rows = 0;
  window_destroy(s_window);
  s_window = NULL;
}

void history_window_push(void) {
  if (s_window) return;  // already open
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers){
    .load = prv_window_load,
    .unload = prv_window_unload,
  });
  // We scroll by touch ourselves (see history_window_handle_touch).
  window_set_touch_bridge_disabled(s_window, true);
  window_stack_push(s_window, true);
}
