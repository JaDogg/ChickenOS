/* SKIPBACK buffer screen. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/str.h"
#include "skipback.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "ui_style.h"

/* Short label for the launcher SKIPBACK row (REC/HELD, else ""). */
const char *skip_state_label(void)
{
    u32 st = sb_state();

    return st == SB_REC ? "REC" : st == SB_HELD ? "HELD" : "";
}

void draw_skip(void *canvas)
{
    u32 st = sb_state();

    ui_chrome(canvas, launcher_text, "SKIPBACK",
              st == SB_OFF ? "OK:START" : st == SB_REC ? "OK:KEEP"
              : st == SB_HELD ? "OK:NAME" : "SAVING");
    ui_text(launcher_text,canvas, st == SB_OFF ? "OFF" : st == SB_REC ? "RECORDING" : st == SB_HELD ? "HELD" : "WRITING WAV", 4, 18, G_HI);
    gfx_rect(4, 34, 120, 12, G_FRAME);
    gfx_fill(6, 36, (int)(st == SB_SAVING ? sb_percent() * 116u / 100u
                          : st == SB_OFF ? 0u : sb_filled() / (SB_FRAMES / 116u)), 8, G_INV_BG);
    line[0] = 0;
    str_append_u32(line, st == SB_OFF ? 0u : sb_filled() / SB_RATE);
    str_append_lim(line, " / ", LINE_END);
    str_append_u32(line, SB_SECS);
    str_append_lim(line, " s", LINE_END);
    ui_text(launcher_text,canvas, line, 4, 52, G_MID);
    ui_text(launcher_text,canvas, sb_status(), 4, 66, G_HI);
    line[0] = 0;
    str_append_lim(line, "BLOCKS ", LINE_END);
    str_append_u32(line, sb_blocks());
    ui_text(launcher_text,canvas, line, 4, 80, G_DIM);
    if (st == SB_SAVING) {
        ui_text(launcher_text,canvas, "CLR:STOP", 4, 104, G_DIM);
    } else {
        ui_text(launcher_text,canvas, st == SB_OFF ? "records all output"
                  : st == SB_REC ? "OK freezes buffer"
                  : st == SB_HELD ? "FUNC+CLR:DISCARD" : "", 4, 93, G_DIM);
        ui_text(launcher_text,canvas, "CLR:BACK", 4, 104, G_DIM);
    }
}

void skip_key(u32 bit)
{
    if (sb_state() == SB_SAVING) {
        if (bit == KEY_CLR || bit == KEY_STOP || bit == KEY_DELETE) {
            sb_abort();
        }
        return;
    }
    if (bit == KEY_OK) {
        if (sb_state() == SB_OFF) {
            sb_start();
        } else if (sb_state() == SB_REC) {
            if (sb_filled() == 0u) {
                sb_hold_hint();
                return;
            }
            {
                u8 name[9];
                u32 k;

                sb_hold();
                for (k = 0; k < 8u; k++) {
                    name[k] = k < 3u ? (u8)"SKP"[k] : (u8)'_';
                }
                name[8] = 0;
                edit_name(NAME_OWNER_SKIPBACK, name, 1);
            }
        } else if (sb_state() == SB_HELD) {
            u8 name[9];
            u32 k;

            for (k = 0; k < 8u; k++) {
                name[k] = k < 3u ? (u8)"SKP"[k] : (u8)'_';
            }
            name[8] = 0;
            edit_name(NAME_OWNER_SKIPBACK, name, 1);
        }
    } else if (bit == KEY_DELETE) {
        sb_stop();
    } else if (bit == KEY_CLR) {
        sb_abort();
        state = S_MENU;
    }
}