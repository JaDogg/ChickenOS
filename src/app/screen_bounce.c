/* BOUNCE to WAV screen. */
#include "launcher_state.h"
#include "core/stock.h"
#include "name_edit.h"

#include "bounce.h"
#include "core/str.h"
#include "skipback.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "ui_layout.h"
#include "ui_list.h"
#include "ui_style.h"

static u8 bn_row SEC_DATA;

void draw_bounce(void *canvas)
{
    unsigned st = bn_state();
    unsigned t = bn_frames() / (SB_RATE / 10u);

    ui_chrome(canvas, launcher_text, "BOUNCE",
              st == BN_REC ? "RECORDING" : st == BN_SAVE ? "SAVING"
              : st == BN_NORM ? "NORMALISE" : "OK:NAME");
    line[0] = 0;
    str_append_lim(line, "SCENE ", LINE_END);
    str_append_u32(line, bn_scene() + 1u);
    if (bn_clip) {
        str_append_lim(line, "  TRACK ", LINE_END);
        str_append_u32(line, bn_track() + 1u);
    }
    ui_text(launcher_text, canvas, line, 4, 18, G_HI);
    ui_list_caret_row(launcher_text, canvas, UI_BOUNCE_ROWS_Y0 + 0 * UI_LIST_ROW_STEP11, bn_row == 0u,
                      bn_clip ? "MODE  CLIP" : "MODE  SCENE");
    ui_list_caret_row(launcher_text, canvas, UI_BOUNCE_ROWS_Y0 + 1 * UI_LIST_ROW_STEP11,
                      bn_clip && bn_row == 1u,
                      bn_clip && bn_len_clip ? "LEN   CLIP" : "LEN   SCENE");
    ui_list_caret_row(launcher_text, canvas, UI_BOUNCE_ROWS_Y0 + 2 * UI_LIST_ROW_STEP11, bn_row == 2u,
                      bn_tails ? "TAILS ON" : "TAILS OFF");
    line[0] = 0;
    str_append_u32(line, t / 10u);
    str_append_lim(line, ".", LINE_END);
    str_append_u32(line, t % 10u);
    str_append_lim(line, " s", LINE_END);
    ui_text(launcher_text, canvas, line, 4, 64, G_MID);
    gfx_rect(4, 76, 120, 12, G_FRAME);
    gfx_fill(6, 78, (int)(bn_percent() * 116u / 100u), 8, G_INV_BG);
    ui_text(launcher_text, canvas, bn_status(), 4, 91, G_HI);
    ui_text(launcher_text, canvas, st != BN_IDLE ? "CLR:STOP" : "CLR:BACK", 4, 104, G_DIM);
}

void bounce_key(u32 bit)
{
    if (bn_state() != BN_IDLE) {
        if (bit == KEY_CLR || bit == KEY_STOP || bit == KEY_DELETE) {
            bn_abort();
        }
        return;
    }
    if (bit == KEY_CLR) {
        state = S_MENU;
    } else if (bit == KEY_UP || bit == KEY_DOWN) {
        u8 step = bit == KEY_UP ? 2u : 1u;

        do {
            bn_row = (u8)((bn_row + step) % 3u);
        } while (bn_row == 1u && !bn_clip);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        if (bn_row == 0u) {
            bn_clip = bit == KEY_RIGHT ? 1u : 0u;
        } else if (bn_row == 1u && bn_clip) {
            bn_len_clip = bit == KEY_RIGHT ? 1u : 0u;
        } else if (bn_row == 2u) {
            bn_tails = bit == KEY_RIGHT ? 1u : 0u;
        }
        if (!bn_clip && bn_row == 1u) {
            bn_row = 0u;
        }
        bn_clear();
    } else if (bit == KEY_OK && bn_check()) {
        u8 name[9];

        bn_default_name(name);
        edit_name(NAME_OWNER_BOUNCE, name, 1);
    }
}