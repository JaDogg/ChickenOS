/* VECTOR corner tools screen. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/str.h"
#include "macro_synth.h"
#include "preset_file.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "ui_layout.h"
#include "ui_list.h"
#include "ui_style.h"
#include "ui_synth.h"

void ct_enter(void)
{
    ct_row = 0;
    if (ct_amt == 0u) {
        ct_amt = 32;
    }
    ct_dst = (u8)((ms_vec_edit + 1u) & 3u);
    pr_confirm = 0;
    rst_state = 0;
    pf_set_status("");
    state = S_CORNER;
}

static ms_config_t *ct_slot(u32 j)
{
    u8 v = j == 0u ? ms_cfg.dna_save : j == 1u ? ms_cfg.dna_load
         : j == 2u ? ms_cfg.dna_brda : ms_cfg.dna_brdb;

    return &ms_slots[v & 7u];
}

static void ct_voice(const ms_config_t *src)
{
    u32 i;

    for (i = 0; i < PF_ENG_PARAMS; i++) {
        MS_PARAM(&ms_cfg, i) = MS_PARAM(src, i);
    }
    ms_vec_commit();
}

static void ct_run(void)
{
    u32 j = ms_vec_edit & 3u, i;

    pf_names_init();
    if (ct_row == 0u) {
        ms_config_copy(&ct_prev, &ms_cfg);
        ct_undo = (u8)(j + 1u);
        ct_seed += draw_n * 2654435761u + 1u;
        ms_mutate(&ms_cfg, ct_amt, &ct_seed);
        ms_vec_commit();
        pf_set_status("MUTATED");
    } else if (ct_row == 1u) {
        if (ct_undo != j + 1u) {
            pf_set_status("NOTHING TO UNDO");
            return;
        }
        ct_voice(&ct_prev);
        ct_undo = 0;
        pf_set_status("UNDONE");
    } else if (ct_row == 2u) {
        if (ct_slot(ct_dst) == ct_slot(j)) {
            pf_set_status("SAME SLOT");
            return;
        }
        ms_config_copy(ct_slot(ct_dst), &ms_cfg);
        for (i = 0; i < 9u; i++) {
            pf_corner_name[ct_dst][i] = pf_corner_name[j][i];
        }
        ui_slot_rename_user((u8)(u32)(ct_slot(ct_dst) - ms_slots));
        pf_set_status("COPIED");
    } else {
        static const char nm[9] = "INIT____";
        ms_config_t d;

        ms_config_copy(&ct_prev, &ms_cfg);
        ct_undo = (u8)(j + 1u);
        ms_config_defaults(&d);
        ct_voice(&d);
        for (i = 0; i < 9u; i++) {
            pf_corner_name[j][i] = (u8)nm[i];
        }
        pf_set_status("INIT DONE");
    }
}

void ct_key(u32 bit)
{
    if (bit == KEY_UP) {
        ct_row = (u8)((ct_row + 4u) % 5u);
    } else if (bit == KEY_DOWN) {
        ct_row = (u8)((ct_row + 1u) % 5u);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        int d = bit == KEY_RIGHT ? 1 : -1;

        if (ct_row == 0u) {
            int a = (int)ct_amt + 8 * d;

            ct_amt = (u8)(a < 8 ? 8 : a > 127 ? 127 : a);
        } else if (ct_row == 2u) {
            do {
                ct_dst = (u8)((ct_dst + 4 + d) & 3);
            } while (ct_dst == (ms_vec_edit & 3u));
        }
    } else if (bit == KEY_OK && ct_row == 4u) {
        edit_name(3, pf_corner_name[ms_vec_edit & 3u], 0);
    } else if (bit == KEY_OK) {
        ct_run();
    } else if (bit == KEY_CLR || bit == KEY_EDIT) {
        state = S_SYNTH;
    }
}

void draw_corner(void *canvas)
{
    u32 i;
    char c[2] = {0, 0};

    line[0] = 0;
    str_append_lim(line, "CORNER ", LINE_END);
    c[0] = (char)('A' + (ms_vec_edit & 3u));
    str_append_lim(line, c, LINE_END);
    {
        static const char *const OKH[5] = {"OK:MUTATE", "OK:UNDO", "OK:COPY", "OK:INIT", "OK:RENAME"};

        ui_chrome(canvas, launcher_text, line, OKH[ct_row]);
    }
    for (i = 0; i < 5u; i++) {
        int y = UI_CORNER_FIRST_Y + (int)i * UI_LIST_ROW_STEP12;

        line[0] = 0;
        str_append_lim(line, i == 0u ? "MUTATE  AMT " : i == 1u ? "UNDO" : i == 2u ? "COPY TO "
                     : i == 3u ? "INIT VOICE" : "RENAME",
                       LINE_END);
        if (i == 0u) {
            str_append_u32(line, ct_amt);
        } else if (i == 2u) {
            c[0] = (char)('A' + ct_dst);
            str_append_lim(line, c, LINE_END);
        }
        ui_list_pick_row(launcher_text, canvas, y, i == ct_row, 6, line);
    }
    ui_text(launcher_text, canvas, pf_status, 4, 80, G_MID);
    ui_text(launcher_text, canvas,
             ct_row == 0u || ct_row == 2u ? "L/R:SET  CLR:BACK" : "CLR:BACK",
             4, 96, G_DIM);
}