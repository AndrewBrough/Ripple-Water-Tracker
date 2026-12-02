#include "list_window.h"
#include "water_style.h"

#define ROW_HEIGHT PBL_IF_ROUND_ELSE(48, 44)
#define TEXT_INSET 10        // gap between the screen edge and the text
#define TEXT_BAND 26         // height of the text, for fitting it inside the circle
#define TEXT_GAP 8           // minimum space between the label and the value
#define SCROLL_START_PX 10   // vertical movement before a drag starts scrolling
#define SIDE_SWIPE_PX 40     // sideways swipe at least this far to navigate
#define MAX_OPEN 4           // list screens that can be stacked at once

typedef enum { TouchNone, TouchScroll, TouchSideways } TouchMode;

typedef struct {
  Window *window;
  MenuLayer *menu;
  ListRow *rows;
  int num_rows;
  ListWindowActions actions;
  TouchMode touch_mode;
  GPoint touch_start;
  int touch_start_row;
} ListWindow;

static ListWindow *s_open[MAX_OPEN];
static GFont s_label_font;
static GFont s_value_font;

static int prv_abs(int v) { return v < 0 ? -v : v; }

// --- Drawing -----------------------------------------------------------------

// How far in from the cell's left/right edge the text must start to be fully
// visible. On a round screen that depends on how far the row is from the
// centre, since the visible width shrinks towards the top and bottom.
static int prv_text_inset(ListWindow *lw, const Layer *cell_layer, GRect b) {
#ifdef PBL_ROUND
  GRect screen = layer_get_bounds(window_get_root_layer(lw->window));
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

static uint16_t prv_num_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return ((ListWindow *)ctx)->num_rows;
}

static int16_t prv_cell_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return ROW_HEIGHT;
}

static void prv_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *index, void *data) {
  ListWindow *lw = data;
  if (index->row >= lw->num_rows) return;
  const ListRow *row = &lw->rows[index->row];
  GRect b = layer_get_bounds(cell_layer);

  // Water, filling left to right exactly like the main screen fills upward.
  WaterFill fill = water_fill_for_tenths(row->tenths, row->goal);
  graphics_context_set_fill_color(ctx, fill.back);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  if (row->tenths > 0) {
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

  graphics_context_set_text_color(ctx, GColorWhite);
  int inset = prv_text_inset(lw, cell_layer, b);
  int text_w = b.size.w - 2 * inset;

  // Near the round rim the row gets too narrow for both texts; rather than
  // let them overlap, leave that row's text off until it scrolls nearer.
  GRect measure = GRect(0, 0, b.size.w, 30);
  int label_w = graphics_text_layout_get_content_size(
      row->label, s_label_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w;
  int value_w = graphics_text_layout_get_content_size(
      row->value, s_value_font, measure, GTextOverflowModeFill, GTextAlignmentLeft).w;
  if (label_w + TEXT_GAP + value_w > text_w) return;

  graphics_draw_text(ctx, row->label, s_label_font,
                     GRect(inset, (b.size.h - 24) / 2 - 6, text_w, 30),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_draw_text(ctx, row->value, s_value_font,
                     GRect(inset, (b.size.h - 26) / 2 - 1, text_w, 30),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
}

static void prv_select_click(MenuLayer *menu, MenuIndex *index, void *ctx) {
  ListWindow *lw = ctx;
  if (lw->actions.next) lw->actions.next();
}

// --- Touch -------------------------------------------------------------------

static ListWindow *prv_find(Window *window) {
  for (int i = 0; i < MAX_OPEN; i++) {
    if (s_open[i] && s_open[i]->window == window) return s_open[i];
  }
  return NULL;
}

static void prv_select_row(ListWindow *lw, int row) {
  if (row > lw->num_rows - 1) row = lw->num_rows - 1;
  if (row < 0) row = 0;
  if (lw->num_rows == 0) return;
  if (menu_layer_get_selected_index(lw->menu).row != row) {
    menu_layer_set_selected_index(lw->menu, MenuIndex(0, row), MenuRowAlignCenter, false);
  }
}

bool list_window_is_top(void) {
  return prv_find(window_stack_get_top_window()) != NULL;
}

void list_window_handle_touch(const TouchEvent *event) {
  ListWindow *lw = prv_find(window_stack_get_top_window());
  if (!lw || !lw->menu) return;
  int dx = event->x - lw->touch_start.x;
  int dy = event->y - lw->touch_start.y;
  switch (event->type) {
    case TouchEvent_Touchdown:
      lw->touch_start = GPoint(event->x, event->y);
      lw->touch_start_row = menu_layer_get_selected_index(lw->menu).row;
      lw->touch_mode = TouchNone;
      break;

    case TouchEvent_PositionUpdate:
      if (lw->touch_mode == TouchNone) {
        if (prv_abs(dy) >= SCROLL_START_PX && prv_abs(dy) >= prv_abs(dx)) {
          lw->touch_mode = TouchScroll;
        } else if (prv_abs(dx) >= SCROLL_START_PX) {
          lw->touch_mode = TouchSideways;
        }
      }
      if (lw->touch_mode == TouchScroll) {
        // The list follows the finger: drag up to move further down the list.
        prv_select_row(lw, lw->touch_start_row - dy / ROW_HEIGHT);
      }
      break;

    case TouchEvent_Liftoff:
      if (lw->touch_mode == TouchSideways) {
        if (dx >= SIDE_SWIPE_PX) {
          window_stack_pop(true);  // swipe right: back
        } else if (dx <= -SIDE_SWIPE_PX && lw->actions.next) {
          lw->actions.next();      // swipe left: next screen
        }
      }
      lw->touch_mode = TouchNone;
      break;
  }
}

// --- Window ------------------------------------------------------------------

static void prv_window_load(Window *window) {
  ListWindow *lw = window_get_user_data(window);
  Layer *root = window_get_root_layer(window);
  s_label_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_value_font = fonts_get_system_font(FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM);

  lw->menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(lw->menu, lw, (MenuLayerCallbacks){
    .get_num_rows = prv_num_rows,
    .get_cell_height = prv_cell_height,
    .draw_row = prv_draw_row,
    .select_click = prv_select_click,
  });
  menu_layer_set_normal_colors(lw->menu, GColorBlack, GColorWhite);
  menu_layer_set_highlight_colors(lw->menu, GColorBlack, GColorWhite);
  menu_layer_set_center_focused(lw->menu, PBL_IF_ROUND_ELSE(true, false));
  menu_layer_set_click_config_onto_window(lw->menu, window);  // UP/DOWN scroll, BACK closes
  layer_add_child(root, menu_layer_get_layer(lw->menu));
}

static void prv_window_unload(Window *window) {
  ListWindow *lw = window_get_user_data(window);
  for (int i = 0; i < MAX_OPEN; i++) {
    if (s_open[i] == lw) s_open[i] = NULL;
  }
  menu_layer_destroy(lw->menu);
  free(lw->rows);
  window_destroy(window);
  free(lw);
}

void list_window_push(ListRow *rows, int num_rows, ListWindowActions actions) {
  int slot = -1;
  for (int i = 0; i < MAX_OPEN; i++) {
    if (!s_open[i]) { slot = i; break; }
  }
  ListWindow *lw = slot >= 0 ? calloc(1, sizeof(ListWindow)) : NULL;
  if (!lw) {
    free(rows);
    return;
  }
  lw->rows = rows;
  lw->num_rows = rows ? num_rows : 0;
  lw->actions = actions;
  lw->window = window_create();
  s_open[slot] = lw;

  window_set_user_data(lw->window, lw);
  window_set_background_color(lw->window, GColorBlack);
  window_set_window_handlers(lw->window, (WindowHandlers){
    .load = prv_window_load,
    .unload = prv_window_unload,
  });
  // We scroll by touch ourselves (see list_window_handle_touch).
  window_set_touch_bridge_disabled(lw->window, true);
  window_stack_push(lw->window, true);
}
