/* Global SETTINGS screen. */
#include "launcher_state.h"
#include "settings.h"

#include "ui_gfx.h"
#include "ui_layout.h"
#include "ui_list.h"
#include "ui_style.h"
#include "ui_synth.h"

enum { SET_ROW_NORM = 0, SET_ROW_LVL, SET_ROWS };
#define SET_VALUE_X 80

static u8 set_row SEC_DATA;
static u8 set_snap_norm SEC_DATA;
static u8 set_snap_level SEC_DATA;
static u8 set_err SEC_DATA;

static const char *norm_label(void)
{
    return st_normalise ? "ON" : "OFF";
}

static const char *level_label(void)
{
    static const char *const LVL[ST_LEVELS] = {"0 dB", "-1 dB", "-3 dB", "-6 dB"};

    return LVL[st_level < ST_LEVELS ? st_level : ST_LEVEL_DEFAULT];
}

static void set_try_save(void)
{
    if (st_normalise == set_snap_norm && st_level == set_snap_level) {
        set_err = 0u;
        return;
    }
    if (st_save() != 0) {
        set_err = 1u;
        return;
    }
    set_err = 0u;
    set_snap_norm = st_normalise;
    set_snap_level = st_level;
}

static void norm_delta(int d)
{
    u8 v = st_normalise;

    if (d > 0) {
        if (v < 1u) {
            st_normalise = 1u;
        }
    } else if (d < 0 && v > 0u) {
        st_normalise = 0u;
    }
    set_try_save();
}

static void level_delta(int d)
{
    u8 v = st_level;

    if (d > 0) {
        if (v + 1u < ST_LEVELS) {
            st_level = (u8)(v + 1u);
        }
    } else if (d < 0 && v > 0u) {
        st_level = (u8)(v - 1u);
    }
    set_try_save();
}

void settings_enter(void)
{
    set_row = 0u;
    set_snap_norm = st_normalise;
    set_snap_level = st_level;
    set_err = 0u;
}

/* like ui_list_kitcfg_row, with the values clear of the longer labels */
static void set_row_draw(void *canvas, int y, int sel, const char *label, const char *value)
{
    if (sel) {
        gfx_fill(UI_LIST_MARGIN_X, y, UI_LIST_INNER_W, UI_LIST_ROW_H11, G_INV_BG);
    }
    ui_text(launcher_text, canvas, label, 6, y, sel ? G_INV_FG : G_DIM);
    ui_text(launcher_text, canvas, value, SET_VALUE_X, y, sel ? G_INV_FG : G_HI);
}

void draw_settings(void *canvas)
{
    int y0 = UI_KITCFG_FIRST_Y;

    ui_chrome(canvas, launcher_text, "SETTINGS", "");
    set_row_draw(canvas, y0, set_row == SET_ROW_NORM, "NORMALISE", norm_label());
    set_row_draw(canvas, y0 + UI_LIST_ROW_STEP11, set_row == SET_ROW_LVL,
                 "NORM LEVEL", level_label());
    if (set_err) {
        ui_text(launcher_text, canvas, "SAVE ERR", 4, 90, G_HI);
    }
    ui_text(launcher_text, canvas, "CLR:BACK", 4, 104, G_DIM);
}

void settings_key(u32 bit)
{
    if (bit == KEY_CLR) {
        state = S_MENU;
    } else if (bit == KEY_UP) {
        set_row = (u8)(set_row == 0u ? SET_ROWS - 1u : set_row - 1u);
    } else if (bit == KEY_DOWN) {
        set_row = (u8)(set_row >= SET_ROWS - 1u ? 0u : set_row + 1u);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        int d = bit == KEY_RIGHT ? 1 : -1;

        if (set_row == SET_ROW_NORM) {
            norm_delta(d);
        } else {
            level_delta(d);
        }
    } else if (bit == KEY_OK) {
        if (set_row == SET_ROW_NORM) {
            st_normalise ^= 1u;
        } else {
            st_level = (u8)((st_level + 1u) % ST_LEVELS);
        }
        set_try_save();
    }
}

void settings_value_turn(int delta)
{
    if (delta == 0) {
        return;
    }
    if (set_row == SET_ROW_NORM) {
        norm_delta(delta > 0 ? 1 : -1);
    } else {
        level_delta(delta > 0 ? 1 : -1);
    }
}