#include "settings_window.h"
#include "settings.h"
#include "app_info.h"

#define HEADER_HEIGHT 40
#define ROW_HEIGHT 40
#define TEXT_INSET PBL_IF_ROUND_ELSE(20, 6)  // row centred on round: full width there
#define TAP_SLOP_PX 10      // a touch that moves less than this is a tap
#define SIDE_SWIPE_PX 40    // sideways swipe at least this far to go back
#define VALUE_COLOR GColorPictonBlue  // the first water blue
// Version text at the bottom: narrower on round so it wraps onto two lines
// that fit inside the circle near the rim.
#define VERSION_WIDTH PBL_IF_ROUND_ELSE(150, 188)
#define VERSION_BOTTOM PBL_IF_ROUND_ELSE(22, 4)  // gap below the text

// --- Options -------------------------------------------------------------------
// One entry per row. To add a setting, add a row here.

typedef struct {
  const char *label;
  const char *(*value)(void);
  void (*cycle)(void);
} SettingRow;

static const char *prv_vibration_value(void) {
  return settings_vibration_name(settings_vibration());
}

static const SettingRow ROWS[] = {
  { "Vibration", prv_vibration_value, settings_cycle_vibration },
};
#define NUM_ROWS ((int)(sizeof(ROWS) / sizeof(ROWS[0])))

// --- State ---------------------------------------------------------------------

static Window *s_window;
static MenuLayer *s_menu;
static Layer *s_version_layer;
static GFont s_title_font;
static GFont s_label_font;
static GFont s_value_font;
static int16_t s_row_screen_y[NUM_ROWS];  // where each row was last drawn, for taps
static GPoint s_touch_start;
static bool s_touch_moved;

// --- Menu ----------------------------------------------------------------------

static uint16_t prv_num_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return NUM_ROWS;
}

static int16_t prv_cell_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return ROW_HEIGHT;
}

static int16_t prv_header_height(MenuLayer *menu, uint16_t section, void *ctx) {
  return HEADER_HEIGHT;
}

static void prv_draw_header(GContext *ctx, const Layer *cell_layer, uint16_t section, void *ctx2) {
  GRect b = layer_get_bounds(cell_layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, "Settings", s_title_font, GRect(0, (b.size.h - 28) / 2 - 2, b.size.w, 30),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void prv_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *index, void *data) {
  if (index->row >= NUM_ROWS) return;
  const SettingRow *row = &ROWS[index->row];
  GRect b = layer_get_bounds(cell_layer);
  s_row_screen_y[index->row] = layer_convert_point_to_screen(cell_layer, GPoint(0, 0)).y;

  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);

  // Same white outline as the history screens for the selected row.
  if (menu_cell_layer_is_highlighted(cell_layer)) {
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 3);
    graphics_draw_rect(ctx, GRect(1, 1, b.size.w - 2, b.size.h - 3));
    graphics_context_set_stroke_width(ctx, 1);
  }

  int text_w = b.size.w - 2 * TEXT_INSET;
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, row->label, s_label_font,
                     GRect(TEXT_INSET, (b.size.h - 24) / 2 - 6, text_w, 30),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_context_set_text_color(ctx, VALUE_COLOR);
  graphics_draw_text(ctx, row->value(), s_value_font,
                     GRect(TEXT_INSET, (b.size.h - 18) / 2 - 3, text_w, 24),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
}

static void prv_activate(int row) {
  if (row < 0 || row >= NUM_ROWS) return;
  ROWS[row].cycle();
  menu_layer_reload_data(s_menu);
  // Buzz to confirm the change, except when Vibration has just been turned Off.
  if (settings_vibration() != VibrationOff) {
    static const uint32_t tick[] = { 40 };
    vibes_enqueue_custom_pattern((VibePattern){ .durations = tick, .num_segments = 1 });
  }
}

static void prv_select_click(MenuLayer *menu, MenuIndex *index, void *ctx) {
  prv_activate(index->row);
}

// --- Touch ---------------------------------------------------------------------

static int prv_abs(int v) { return v < 0 ? -v : v; }

bool settings_window_is_top(void) {
  return s_window && window_stack_get_top_window() == s_window;
}

void settings_window_handle_touch(const TouchEvent *event) {
  if (!s_menu) return;
  int dx = event->x - s_touch_start.x;
  int dy = event->y - s_touch_start.y;
  switch (event->type) {
    case TouchEvent_Touchdown:
      s_touch_start = GPoint(event->x, event->y);
      s_touch_moved = false;
      break;

    case TouchEvent_PositionUpdate:
      if (prv_abs(dx) >= TAP_SLOP_PX || prv_abs(dy) >= TAP_SLOP_PX) s_touch_moved = true;
      break;

    case TouchEvent_Liftoff:
      if (dx >= SIDE_SWIPE_PX && prv_abs(dx) > prv_abs(dy)) {
        window_stack_pop(true);  // swipe right: back
      } else if (!s_touch_moved && prv_abs(dx) < TAP_SLOP_PX && prv_abs(dy) < TAP_SLOP_PX) {
        // Tap: change the row under the finger (taps on the title do nothing).
        for (int i = 0; i < NUM_ROWS; i++) {
          if (event->y >= s_row_screen_y[i] && event->y < s_row_screen_y[i] + ROW_HEIGHT) {
            menu_layer_set_selected_index(s_menu, MenuIndex(0, i), MenuRowAlignCenter, false);
            prv_activate(i);
            break;
          }
        }
      }
      break;
  }
}

// --- Version ---------------------------------------------------------------------

static const char VERSION_TEXT[] = APP_NAME " version " APP_COMMIT;

static void prv_draw_version(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  GRect box = GRect((b.size.w - VERSION_WIDTH) / 2, 0, VERSION_WIDTH, b.size.h);
  GSize size = graphics_text_layout_get_content_size(VERSION_TEXT, font, box,
                                                     GTextOverflowModeWordWrap,
                                                     GTextAlignmentCenter);
  box.origin.y = b.size.h - VERSION_BOTTOM - size.h - 4;  // 4: font's bottom padding
  box.size.h = size.h + 4;
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, VERSION_TEXT, font, box, GTextOverflowModeWordWrap,
                     GTextAlignmentCenter, NULL);
}

// --- Window --------------------------------------------------------------------

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_title_font = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  s_label_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_value_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  for (int i = 0; i < NUM_ROWS; i++) s_row_screen_y[i] = -1000;  // not drawn yet

  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = prv_num_rows,
    .get_cell_height = prv_cell_height,
    .get_header_height = prv_header_height,
    .draw_header = prv_draw_header,
    .draw_row = prv_draw_row,
    .select_click = prv_select_click,
  });
  menu_layer_set_normal_colors(s_menu, GColorBlack, GColorWhite);
  menu_layer_set_highlight_colors(s_menu, GColorBlack, GColorWhite);
  menu_layer_set_center_focused(s_menu, PBL_IF_ROUND_ELSE(true, false));
  menu_layer_set_click_config_onto_window(s_menu, window);  // UP/DOWN, SELECT, BACK
  layer_add_child(root, menu_layer_get_layer(s_menu));

  // Drawn over the bottom of the menu, which is empty there with one option.
  s_version_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_version_layer, prv_draw_version);
  layer_add_child(root, s_version_layer);
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_version_layer);
  menu_layer_destroy(s_menu);
  s_menu = NULL;
  window_destroy(s_window);
  s_window = NULL;
}

void settings_window_push(void) {
  if (s_window) return;  // already open
  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers){
    .load = prv_window_load,
    .unload = prv_window_unload,
  });
  // Touch is handled in settings_window_handle_touch, so the system mustn't
  // also turn a tap into a SELECT press (that would change the value twice).
  window_set_touch_bridge_disabled(s_window, true);
  window_stack_push(s_window, true);
}
