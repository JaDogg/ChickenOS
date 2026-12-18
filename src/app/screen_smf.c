/* EXPORT SMF screen. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/str.h"
#include "smf.h"
#include "smf_seq.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "ui_icons.h"
#include "ui_style.h"

void draw_smf(void *canvas)
{
    u32 i;
    u8 inv;
    u8 icon;
    const char *st;

    ui_chrome(canvas, launcher_text, "EXPORT SMF", "OK NAME");
    if (smf_src_kind != 0xFFu) {
        ui_text(launcher_text,canvas, "PROJECT SEQUENCE", 4, 18, G_DIM);
        line[0] = 0;
        str_append_lim(line, seq_track_name(smf_src_kind), LINE_END);
        str_append_lim(line, seq_track_inst(smf_src_kind) ? " INST S" : " DRUM S", LINE_END);
        str_append_u32(line, smf_src_seq + 1u);
        ui_text(launcher_text,canvas, line, 4, 32, G_HI);
        line[0] = 0;
        str_append_lim(line, "NOTES ", LINE_END);
        str_append_u32(line, smf_src_notes);
        ui_text(launcher_text,canvas, line, 4, 46, G_MID);
        ui_text(launcher_text,canvas, "UP/DN SCENE  L/R TRK", 4, 60, G_DIM);
    } else {
        ui_text(launcher_text,canvas, "NO TRACKS FOUND", 4, 32, G_HI);
        ui_text(launcher_text,canvas, "OPEN A PROJECT", 4, 46, G_DIM);
        return;
    }
    st = smf_status;
    inv = 0;
    icon = ICON_MIDI;
    if (st[0] == 'S' && st[1] == 'M' && st[2] == 'F' && st[3] == ' ') {
        if (st[4] == 'W' || st[4] == 'E') {
            inv = 1;
            icon = st[4] == 'W' ? ICON_OK : ICON_WARN;
        }
    } else if (st[0] == 'T' || st[0] == 'K') {
        inv = 1;
        icon = ICON_WARN;
    }
    ui_icon(icon, 4, 78, G_HI);
    if (inv) {
        ui_inv(launcher_text, canvas, smf_status, 20, 104, 78);
    } else {
        ui_text(launcher_text,canvas, smf_status, 20, 78, G_MID);
    }
    line[0] = 0;
    for (i = 0; i < 8u; i++) {
        char one[2];

        one[0] = (char)smf_name_base[i];
        one[1] = 0;
        str_append_lim(line, one, LINE_END);
    }
    str_append_lim(line, ".mid", LINE_END);
    for (i = 0; line[i]; i++) {
        if (i >= 20u) {
            line[20] = 0;
            break;
        }
    }
    ui_text(launcher_text,canvas, line, 4, 96, G_DIM);
    line[0] = 0;
    str_append_lim(line, seq_track_name(smf_src_kind), LINE_END);
    str_append_lim(line, seq_track_inst(smf_src_kind) ? " INST S" : " DRUM S", LINE_END);
    str_append_u32(line, smf_src_seq + 1u);
    str_append_lim(line, " N", LINE_END);
    str_append_u32(line, smf_src_notes);
    ui_text(launcher_text,canvas, line, 4, 87, G_MID);
}

void smf_key(u32 bit)
{
    if (bit == KEY_OK && smf_src_kind < SEQ_KINDS) {
        name_owner = 1;
        smf_name_default();
        name_edit_bind(smf_name_base, &smf_name_cursor, 1);
        state = S_NAME;
    } else if (bit == KEY_UP) {
        smf_pick_move(0, 1);
    } else if (bit == KEY_DOWN) {
        smf_pick_move(0, -1);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        smf_pick_move(1, 0);
    } else if (bit == KEY_CLR) {
        state = S_MENU;
    }
}