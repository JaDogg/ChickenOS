// Shared list and menu row renderers.
#include "ui_list.h"
#include "ui_gfx.h"
#include "ui_layout.h"
#include "ui_style.h"

void ui_list_invert_band(int y, int h)
{
    gfx_fill(UI_LIST_MARGIN_X, y + 2, UI_LIST_INNER_W, h, G_INV_BG);
}

void ui_list_slot_row(UiTextFn t, void *cv, int y, int sel, const char *s, int used)
{
    if (sel) {
        ui_list_invert_band(y, UI_LIST_ROW_H);
        ui_text(t, cv, s, 8, y + 1, G_INV_FG);
    } else {
        ui_text(t, cv, s, 8, y + 1, used ? G_MID : G_DIM);
    }
}

void ui_list_pick_row(UiTextFn t, void *cv, int y, int sel, int tx, const char *s)
{
    if (sel) {
        ui_list_invert_band(y, UI_LIST_ROW_H11);
    }
    ui_text(t, cv, s, tx, y + 2, sel ? G_INV_FG : G_HI);
}

void ui_list_kitcfg_row(UiTextFn t, void *cv, int y, int sel, const char *label, const char *value)
{
    if (sel) {
        gfx_fill(UI_LIST_MARGIN_X, y, UI_LIST_INNER_W, UI_LIST_ROW_H11, G_INV_BG);
    }
    ui_text(t, cv, label, 6, y, sel ? G_INV_FG : G_DIM);
    ui_text(t, cv, value, 50, y, sel ? G_INV_FG : G_HI);
}

void ui_list_caret_row(UiTextFn t, void *cv, int y, int sel, const char *s)
{
    if (sel) {
        ui_text(t, cv, ">", 4, y, G_HI);
    }
    ui_text(t, cv, s, 14, y, sel ? G_HI : G_MID);
}