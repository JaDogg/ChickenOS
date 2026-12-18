/* Diagnostic counters screen (DIAGNOSTIC_DEBUG builds). */
#include "launcher_state.h"

#include "core/str.h"
#include "fx_audition.h"
extern unsigned fx_audition_installed, fx_audition_why, fx_audition_active, fx_audition_try, fx_audition_hits;
#include "ui_gfx.h"
#include "ui_synth.h"
#include "ui_style.h"

#ifdef DIAGNOSTIC_DEBUG

void draw_diag(void *canvas)
{
    static const char H[] = "0123456789ABCDEF";
    int y;
    int i;

    ui_chrome(canvas, launcher_text, "DIAG", "CLR:BACK");
    y = 16;
    line[0] = 0;
    str_append_lim(line, "PAD H", LINE_END);
    {
        u32 v = pad_hits & 0xFFFFu;
        for (i = 3; i >= 0; i--) {
            char t[2];

            t[0] = H[(v >> ((u32)i * 4u)) & 0xFu];
            t[1] = 0;
            str_append_lim(line, t, LINE_END);
        }
    }
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    str_append_lim(line, "B4 ", LINE_END);
    str_append_hex(line, pad_b4);
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    str_append_lim(line, "A6 ", LINE_END);
    str_append_hex(line, pad_a6);
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    str_append_lim(line, "ENC ", LINE_END);
    str_append_u32(line, (u32)(enc_last + 1));
    str_append_lim(line, enc_d < 0 ? " -" : " +", LINE_END);
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    str_append_lim(line, "FX I", LINE_END);
    str_append_u32(line, fx_audition_installed);
    str_append_lim(line, " W", LINE_END);
    str_append_u32(line, fx_audition_why);
    str_append_lim(line, " A", LINE_END);
    str_append_u32(line, fx_audition_active);
    str_append_lim(line, " T", LINE_END);
    str_append_u32(line, fx_audition_try);
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    str_append_lim(line, "FXHIT ", LINE_END);
    str_append_u32(line, fx_audition_hits);
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    str_append_lim(line, "ST", LINE_END);
    str_append_u32(line, state);
    str_append_lim(line, " K", LINE_END);
    str_append_u32(line, key_hits);
    ui_text(launcher_text,canvas, line, 4, y, G_MID);
    y += 10;
    ui_text(launcher_text,canvas, "CHICKEN-OS " CHICKEN_BUILD, 4, y, G_DIM);
}

#endif