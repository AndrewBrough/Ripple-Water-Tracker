#include "settings_window.h"
#include "settings.h"
#include "app_info.h"
#include "menu_drag.h"

#define HEADER_HEIGHT 40
#define ROW_HEIGHT 40
#define TEXT_INSET PBL_IF_ROUND_ELSE(10, 6)  // gap from the edge (round: from the rim)
#define TEXT_BAND 26                          // text height, for fitting it in the circle
#define VALUE_COLOR GColorPictonBlue  // the first water blue
// The version text is the list's last row, so it scrolls with the options
// and never covers them. Narrower on round so it wraps onto two lines that
// fit inside the circle.
#define VERSION_WIDTH PBL_IF_ROUND_ELSE(150, 188)
#define VERSION_MIN_HEIGHT 56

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

static const char *prv_unit_value(void) {
  return units_get(settings_unit())->name;
}

// e.g. "Medium 2.5L", "Large 101oz", "Small 8 glasses", or "Medium 10" with
// no unit: the goal's size and its amount in the current display unit.
static const char *prv_goal_value(void) {
  static char buf[32];
  const UnitDef *unit = units_get(settings_unit());
  char amount[12];
  units_format(unit, settings_goal_ml(), unit->decimals, true, amount, sizeof(amount));
  const char *label = units_label_for(unit, amount);
  const char *sep = unit->label_pos == UnitLabelBelow ? " " : "";  // "8 glasses", "2.5L"
  snprintf(buf, sizeof(buf), "%s %s%s%s", settings_goal_name(settings_goal()), amount, sep,
           label);
  return buf;
}

static const SettingRow ROWS[] = {
  { "Vibration", prv_vibration_value, settings_cycle_vibration },
  { "Units", prv_unit_value, settings_cycle_unit },
  { "Goal", prv_goal_value, settings_cycle_goal },
};
#define NUM_ROWS ((int)(sizeof(ROWS) / sizeof(ROWS[0])))

// --- State ---------------------------------------------------------------------

static Window *s_window;
static MenuLayer *s_menu;
static int16_t s_screen_h;
static int16_t s_screen_w;
static GFont s_title_font;
static GFont s_label_font;
static GFont s_value_font;
static int16_t s_row_screen_y[NUM_ROWS];  // where each row was last drawn, for taps
static MenuDrag s_drag;  // touch scrolling, taps and swipes (menu_drag.c)

// --- Menu ----------------------------------------------------------------------

// Rows 0..NUM_ROWS-1 are options; row NUM_ROWS is the version text.
static uint16_t prv_num_rows(MenuLayer *menu, uint16_t section, void *ctx) {
  return NUM_ROWS + 1;
}

static int16_t prv_version_height(void) {
#ifdef PBL_ROUND
  return VERSION_MIN_HEIGHT;
#else
  // Stretch to the bottom of the screen so the text sits there.
  int16_t rest = s_screen_h - HEADER_HEIGHT - NUM_ROWS * ROW_HEIGHT;
  return rest > VERSION_MIN_HEIGHT ? rest : VERSION_MIN_HEIGHT;
#endif
}

static int16_t prv_cell_height(MenuLayer *menu, MenuIndex *index, void *ctx) {
  return index->row < NUM_ROWS ? ROW_HEIGHT : prv_version_height();
}

// The version row can't be selected.
static void prv_selection_will_change(MenuLayer *menu, MenuIndex *new_index, MenuIndex old_index,
                                      void *ctx) {
  if (new_index->row >= NUM_ROWS) new_index->row = NUM_ROWS - 1;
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

#ifdef PBL_ROUND
static int prv_abs(int v) { return v < 0 ? -v : v; }  // only the round text inset needs it
#endif

// How far in from the row's edges the text starts. On round screens rows
// away from the middle are narrower, so the text moves in to stay inside the
// circle (same approach as the history list).
static int prv_text_inset(int cell_screen_y, int cell_h) {
#ifdef PBL_ROUND
  int r = s_screen_w / 2;
  int mid = cell_screen_y + cell_h / 2 - s_screen_h / 2;
  int dy = prv_abs(mid) + TEXT_BAND / 2;
  if (dy >= r) return s_screen_w / 2;
  int target = r * r - dy * dy, half = 0;
  while ((half + 1) * (half + 1) <= target) half++;
  return (r - half) + TEXT_INSET;
#else
  return TEXT_INSET;
#endif
}

static const char VERSION_TEXT[] = APP_NAME " version " APP_COMMIT;

static void prv_draw_version(GContext *ctx, GRect b) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_14);
  GRect box = GRect((b.size.w - VERSION_WIDTH) / 2, 0, VERSION_WIDTH, b.size.h);
  GSize size = graphics_text_layout_get_content_size(VERSION_TEXT, font, box,
                                                     GTextOverflowModeWordWrap,
                                                     GTextAlignmentCenter);
  // Rectangular: at the bottom of the screen. Round: just under the options.
  box.origin.y = PBL_IF_ROUND_ELSE(8, b.size.h - size.h - 8);
  box.size.h = size.h + 4;
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, VERSION_TEXT, font, box, GTextOverflowModeWordWrap,
                     GTextAlignmentCenter, NULL);
}

static void prv_draw_row(GContext *ctx, const Layer *cell_layer, MenuIndex *index, void *data) {
  if (index->row >= NUM_ROWS) {
    prv_draw_version(ctx, layer_get_bounds(cell_layer));
    return;
  }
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

  int inset = prv_text_inset(s_row_screen_y[index->row], b.size.h);
  int text_w = b.size.w - 2 * inset;
  // Near the round rim a row can be too narrow for both texts; like the
  // history list, leave its text off until it scrolls nearer the middle.
  GRect measure = GRect(0, 0, b.size.w, 30);
  int need = graphics_text_layout_get_content_size(row->label, s_label_font, measure,
                                                   GTextOverflowModeFill, GTextAlignmentLeft).w +
             8 +
             graphics_text_layout_get_content_size(row->value(), s_value_font, measure,
                                                   GTextOverflowModeFill, GTextAlignmentLeft).w;
  if (need > text_w) return;
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, row->label, s_label_font,
                     GRect(inset, (b.size.h - 24) / 2 - 6, text_w, 30),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_context_set_text_color(ctx, VALUE_COLOR);
  graphics_draw_text(ctx, row->value(), s_value_font,
                     GRect(inset, (b.size.h - 18) / 2 - 3, text_w, 24),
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

bool settings_window_is_top(void) {
  return s_window && window_stack_get_top_window() == s_window;
}

void settings_window_handle_touch(const TouchEvent *event) {
  if (!s_menu) return;
  // Same dragging as the history screens (menu_drag.c).
  switch (menu_drag_handle(&s_drag, event)) {
    case MenuDragSwipeRight:
      window_stack_pop(true);  // back
      break;
    case MenuDragTap:
      // Change the row under the finger (taps on the title or version do nothing).
      for (int i = 0; i < NUM_ROWS; i++) {
        if (event->y >= s_row_screen_y[i] && event->y < s_row_screen_y[i] + ROW_HEIGHT) {
          menu_layer_set_selected_index(s_menu, MenuIndex(0, i), MenuRowAlignCenter, false);
          prv_activate(i);
          break;
        }
      }
      break;
    default:
      break;
  }
}

// --- Window --------------------------------------------------------------------

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_screen_h = layer_get_bounds(root).size.h;
  s_screen_w = layer_get_bounds(root).size.w;
  s_title_font = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  s_label_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_value_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  for (int i = 0; i < NUM_ROWS; i++) s_row_screen_y[i] = -1000;  // not drawn yet

  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_drag_init(&s_drag, s_menu, ROW_HEIGHT, NUM_ROWS);  // options only, not the version
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = prv_num_rows,
    .get_cell_height = prv_cell_height,
    .get_header_height = prv_header_height,
    .draw_header = prv_draw_header,
    .draw_row = prv_draw_row,
    .select_click = prv_select_click,
    .selection_will_change = prv_selection_will_change,
  });
  menu_layer_set_normal_colors(s_menu, GColorBlack, GColorWhite);
  menu_layer_set_highlight_colors(s_menu, GColorBlack, GColorWhite);
  menu_layer_set_center_focused(s_menu, PBL_IF_ROUND_ELSE(true, false));
  menu_layer_set_click_config_onto_window(s_menu, window);  // UP/DOWN, SELECT, BACK
  layer_add_child(root, menu_layer_get_layer(s_menu));
}

static void prv_window_unload(Window *window) {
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
