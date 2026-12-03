#include "menu_drag.h"

enum { ModeNone, ModeScroll, ModeSideways };

static int prv_abs(int v) { return v < 0 ? -v : v; }

void menu_drag_init(MenuDrag *drag, MenuLayer *menu, int16_t row_height, uint16_t num_rows) {
  *drag = (MenuDrag){ .menu = menu, .row_height = row_height, .num_rows = num_rows,
                      .mode = ModeNone };
}

static void prv_select_row(MenuDrag *drag, int row) {
  if (drag->num_rows == 0) return;
  if (row > drag->num_rows - 1) row = drag->num_rows - 1;
  if (row < 0) row = 0;
  if (menu_layer_get_selected_index(drag->menu).row != row) {
    menu_layer_set_selected_index(drag->menu, MenuIndex(0, row), MenuRowAlignCenter, false);
  }
}

MenuDragResult menu_drag_handle(MenuDrag *drag, const TouchEvent *event) {
  if (!drag->menu) return MenuDragNothing;
  int dx = event->x - drag->start.x;
  int dy = event->y - drag->start.y;
  switch (event->type) {
    case TouchEvent_Touchdown:
      drag->start = GPoint(event->x, event->y);
      drag->start_row = menu_layer_get_selected_index(drag->menu).row;
      drag->mode = ModeNone;
      break;

    case TouchEvent_PositionUpdate:
      if (drag->mode == ModeNone) {
        if (prv_abs(dy) >= MENU_DRAG_START_PX && prv_abs(dy) >= prv_abs(dx)) {
          drag->mode = ModeScroll;
        } else if (prv_abs(dx) >= MENU_DRAG_START_PX) {
          drag->mode = ModeSideways;
        }
      }
      if (drag->mode == ModeScroll) {
        // The list follows the finger: drag up to move further down the list.
        prv_select_row(drag, drag->start_row - dy / drag->row_height);
      }
      break;

    case TouchEvent_Liftoff: {
      uint8_t mode = drag->mode;
      drag->mode = ModeNone;
      if (mode == ModeSideways) {
        if (dx >= MENU_DRAG_SWIPE_PX) return MenuDragSwipeRight;
        if (dx <= -MENU_DRAG_SWIPE_PX) return MenuDragSwipeLeft;
      } else if (mode == ModeNone && prv_abs(dx) < MENU_DRAG_START_PX &&
                 prv_abs(dy) < MENU_DRAG_START_PX) {
        return MenuDragTap;
      }
      break;
    }
  }
  return MenuDragNothing;
}

bool menu_drag_is_scrolling(const MenuDrag *drag) {
  return drag->mode == ModeScroll;
}
