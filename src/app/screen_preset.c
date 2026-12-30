/* Vector and engine preset list screens. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/str.h"
#include "macro_synth.h"
#include "preset_file.h"
#include "ui_gfx.h"
#include "synth_factory_presets.h"
#include "ui_list.h"
#include "ui_style.h"
#include "ui_synth.h"
#include "ui_synth_tab.h"

int on_engine_presets(void)
{
    return tab == SPIC_VEC && sub == ST_VEC_PRESET_PAGE;
}

static void slot_label(u32 s)
{
    line[0] = 0;
    str_append_u32(line, s + 1u);
    str_append_lim(line, " ", LINE_END);
    str_append_lim(line, (pf_used >> s) & 1u
                     ? (pf_slot_name[s][0] ? pf_slot_name[s] : "(NO NAME)") : "----",
                   LINE_END);
    {
        u32 n = str_len(line);

        while (n > 0u && line[n - 1u] == '_') {
            line[--n] = 0;
        }
    }
}

static void preset_foot(void *canvas, int y)
{
    if (pr_confirm) {
        ui_text(launcher_text, canvas, pr_confirm == CONFIRM_SAVE ? "OVERWRITE? OK/CLR" : "DELETE? OK/CLR", 4, y, G_HI);
    } else {
        ui_text(launcher_text, canvas, pf_status, 4, y, G_MID);
    }
    ui_text(launcher_text, canvas, "A:SAVE C:NAME FN+CLR", 4, y + 10, G_DIM);
}

static void engine_foot(void *canvas, int y)
{
    if (pr_confirm) {
        ui_text(launcher_text, canvas, pr_confirm == CONFIRM_SAVE ? "OVERWRITE? OK/CLR" : "DELETE? OK/CLR", 4, y, G_HI);
    } else {
        ui_text(launcher_text, canvas, pf_status, 4, y, G_MID);
    }
    ui_text(launcher_text, canvas, "A:SAVE C:NAME FN+CLR", 4, y + 10, G_DIM);
}

void draw_preset(void *canvas)
{
    u8 top = (u8)(pr_row < 3u ? 0u : (pr_row > PF_SLOTS - 3u ? PF_SLOTS - 6u : pr_row - 3u));
    u8 i;

    for (i = 0; i < 7u; i++) {
        u8 r = (u8)(top + i);

        if (r == 0u) {
            line[0] = 0;
            str_append_lim(line, rst_state == 1u ? "RESET? OK AGAIN"
                         : rst_state == 2u ? "RESET DONE" : "RESET SYNTH",
                           LINE_END);
        } else {
            slot_label((u32)(r - 1u));
        }
        ui_list_slot_row(launcher_text, canvas, UI_LIST_FIRST_Y + (int)i * UI_LIST_ROW_STEP,
                         r == pr_row, line, r == 0u || (pf_used >> (r - 1u)) & 1);
    }
    preset_foot(canvas, 86);
}

static u8 confirm_key(u32 *bit)
{
    u8 conf = pr_confirm;

    if (!conf) {
        return CONFIRM_NONE;
    }
    pr_confirm = 0;
    if (*bit == KEY_OK) {
        *bit = 0xFFu;
        return conf;
    }
    if (*bit == KEY_CLR) {
        *bit = 0xFFu;
        return CONFIRM_NONE;
    }
    *bit = 0xFFu;
    return CONFIRM_NONE;
}

void preset_key(u32 bit, u8 rst)
{
    u8 yes = confirm_key(&bit);
    u8 slot;
    int used;

    if (bit == 0xFFu && yes == CONFIRM_NONE) {
        return;
    }
    if (bit == KEY_UP) {
        rst_state = 0;
        pr_row = (u8)(pr_row == 0u ? PF_SLOTS : pr_row - 1u);
    } else if (bit == KEY_DOWN) {
        rst_state = 0;
        pr_row = (u8)(pr_row < PF_SLOTS ? pr_row + 1u : 0u);
    }
    if (pr_row == 0u) {
        if (bit == KEY_OK) {
            if (rst == 1u) {
                reset_synth();
                tab = SPIC_PRE;
                rst_state = 2;
            } else {
                rst_state = 1;
            }
        }
        return;
    }
    slot = (u8)(pr_row - 1u);
    used = (pf_used >> slot) & 1;
    if (yes == CONFIRM_SAVE || (bit == KEY_ENC_A && !used)) {
        (void)pf_save(PF_VECTOR, slot);
        pf_scan(PF_VECTOR);
    } else if (yes == CONFIRM_DELETE) {
        (void)pf_delete(PF_VECTOR, slot);
        pf_scan(PF_VECTOR);
    } else if (bit == KEY_OK) {
        (void)pf_load(PF_VECTOR, slot);
    } else if (bit == KEY_ENC_A) {
        pr_confirm = CONFIRM_SAVE;
    } else if (bit == KEY_DELETE) {
        if (!used) {
            pf_set_status("EMPTY");
        } else {
            pr_confirm = CONFIRM_DELETE;
        }
    } else if (bit == KEY_ENC_C) {
        if (!used) {
            pf_set_status("EMPTY");
        } else {
            edit_name(NAME_OWNER_VECTOR_PRESET, (const u8 *)pf_slot_name[slot], 0);
        }
    }
}

void pr_enter(void)
{
    pf_names_init();
    pf_scan(PF_VECTOR);
    pf_status[0] = 0;
    pr_confirm = 0;
    rst_state = 0;
}

void ep_enter(void)
{
    pf_names_init();
    pf_scan(PF_ENGINE);
    pf_status[0] = 0;
    pr_confirm = 0;
    rst_state = 0;
}

void draw_engine_presets(void *canvas)
{
    u8 top = (u8)(ep_row < 3u ? 0u : (ep_row > EP_ROWS - 4u ? EP_ROWS - 7u : ep_row - 3u));
    u8 i;

    for (i = 0; i < 7u; i++) {
        u8 r = (u8)(top + i);
        int used = 1;

        if (r < UI_PRESET_COUNT) {
            line[0] = 0;
            str_append_lim(line, "* ", LINE_END);
            str_append_lim(line, ui_preset_name(r), LINE_END);
        } else {
            slot_label(r - UI_PRESET_COUNT);
            used = (pf_used >> (r - UI_PRESET_COUNT)) & 1;
        }
        ui_list_slot_row(launcher_text, canvas, UI_LIST_FIRST_Y + (int)i * UI_LIST_ROW_STEP,
                         r == ep_row, line, used);
    }
    engine_foot(canvas, 86);
}

void ep_key(u32 bit)
{
    u8 yes = confirm_key(&bit);
    u8 factory;
    u8 slot;
    int used;

    if (bit == 0xFFu && yes == CONFIRM_NONE) {
        return;
    }
    if (bit == KEY_UP) {
        rst_state = 0;
        ep_row = (u8)(ep_row == 0u ? EP_ROWS - 1u : ep_row - 1u);
        return;
    }
    if (bit == KEY_DOWN) {
        rst_state = 0;
        ep_row = (u8)((ep_row + 1u) % EP_ROWS);
        return;
    }
    factory = ep_row < UI_PRESET_COUNT;
    slot = factory ? 0u : (u8)(ep_row - UI_PRESET_COUNT);
    used = !factory && ((pf_used >> slot) & 1);
    if (yes == CONFIRM_SAVE || (bit == KEY_ENC_A && !used)) {
        if (factory) {
            (void)pf_save_first_free(PF_ENGINE);
        } else {
            (void)pf_save(PF_ENGINE, slot);
        }
        pf_scan(PF_ENGINE);
    } else if (yes == CONFIRM_DELETE) {
        (void)pf_delete(PF_ENGINE, slot);
        pf_scan(PF_ENGINE);
    } else if (bit == KEY_OK) {
        if (factory) {
            pf_load_factory(ep_row);
        } else if (!used) {
            pf_set_status("EMPTY");
        } else {
            (void)pf_load(PF_ENGINE, slot);
        }
    } else if (bit == KEY_ENC_A) {
        pr_confirm = CONFIRM_SAVE;
    } else if (bit == KEY_DELETE) {
        if (factory) {
            pf_set_status("READ ONLY");
        } else if (!used) {
            pf_set_status("EMPTY");
        } else {
            pr_confirm = CONFIRM_DELETE;
        }
    } else if (bit == KEY_ENC_C) {
        if (factory) {
            pf_set_status("READ ONLY");
        } else if (!used) {
            pf_set_status("EMPTY");
        } else {
            edit_name(NAME_OWNER_ENGINE_PRESET, (const u8 *)pf_slot_name[slot], 0);
        }
    }
}

void reset_synth(void)
{
    ms_config_defaults(&ms_cfg);
    ui_synth_init();
    pf_names_reset();
    tab = 0;
    sub = 0;
    ep_row = 0;
}