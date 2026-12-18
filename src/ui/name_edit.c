/* Eight-character name editor: buffer, draw, and keys. */
#include "name_edit.h"

#include "launcher_state.h"
#include "macro_synth.h"
#include "preset_file.h"
#include "smf.h"
#include "skipback.h"
#include "bounce.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "synth_factory_presets.h"
#include "ui_style.h"
#include "ui_synth_tab.h"

static const char *const NAME_ROWS[5] = {"ABCDEFGH", "IJKLMNOPQ", "RSTUVWXYZ", "0123456789", "$_#-"};
static u8 name_row, name_lower;
static u8 *ne_buf;
static u8 *ne_cur;

u8 ne_up_ch(u8 c)
{
    return (c >= 'a' && c <= 'z') ? (u8)(c - 32) : c;
}

void ne_set_cstr(const char *s, u8 *buf, u8 *cur)
{
    u32 i = 0;

    while (i < 8u && s[i] != 0) {
        buf[i] = (u8)s[i];
        i++;
    }
    while (i < 8u) {
        buf[i] = (u8)'_';
        i++;
    }
    buf[8] = 0;
    *cur = 0;
}

void ne_load_pad(u8 *buf, u8 *cur, const u8 *src)
{
    u32 i;
    int end = 0;

    for (i = 0; i < 8u; i++) {
        end |= !src[i];
        buf[i] = end ? (u8)'_' : src[i];
    }
    buf[8] = 0;
    *cur = 0;
}

void name_edit_bind(u8 *buf, u8 *cur)
{
    ne_buf = buf;
    ne_cur = cur;
}

static void ensure_bound(void)
{
    if (name_owner == 1u) {
        name_edit_bind(smf_name_base, &smf_name_cursor);
    } else if (name_owner == 2u || name_owner == 0u) {
        name_edit_bind(ms_render.name_base, &ms_render.name_cursor);
    } else if (ne_buf != pr_name) {
        name_edit_bind(pr_name, &pr_ncur);
    }
}

static void name_move(int d)
{
    if (d > 0 && *ne_cur < 7u) {
        (*ne_cur)++;
    } else if (d < 0 && *ne_cur > 0u) {
        (*ne_cur)--;
    }
}

static void name_step(int d)
{
    u8 *b = ne_buf + *ne_cur;
    const char *row = NAME_ROWS[name_row];
    u32 len = 0, idx = 0, k;
    u8 c = ne_up_ch(*b);
    int found = 0;

    while (row[len]) {
        len++;
    }
    for (k = 0; k < len; k++) {
        if ((u8)row[k] == c) {
            idx = k;
            found = 1;
        }
    }
    if (found) {
        idx = (u32)((int)idx + d + (int)len * 8) % len;
    } else {
        idx = len / 2u;
    }
    c = (u8)row[idx];
    if (name_lower && c >= 'A' && c <= 'Z') {
        c = (u8)(c + 32);
    }
    *b = c;
}

static void name_row_turn(int d)
{
    name_row = (u8)((name_row + (d > 0 ? 1u : 4u)) % 5u);
}

static void name_case_toggle(void)
{
    u8 *b = ne_buf + *ne_cur;

    name_lower ^= 1u;
    if (name_lower && *b >= 'A' && *b <= 'Z') {
        *b = (u8)(*b + 32);
    } else if (!name_lower && *b >= 'a' && *b <= 'z') {
        *b = (u8)(*b - 32);
    }
}

static void name_ins(void)
{
    u8 c = *ne_cur;
    u32 i;

    for (i = 7u; i > (u32)c; i--) {
        ne_buf[i] = ne_buf[i - 1u];
    }
    ne_buf[c] = '_';
}

static void name_del(void)
{
    u8 c = *ne_cur;
    u32 i;

    for (i = (u32)c; i < 7u; i++) {
        ne_buf[i] = ne_buf[i + 1u];
    }
    ne_buf[7] = '_';
}

static int name_empty(void)
{
    u32 i;

    for (i = 0; i < 8u; i++) {
        if (ne_buf[i] != '_') {
            return 0;
        }
    }
    return 1;
}

static void name_backspace(void)
{
    if (ne_buf[*ne_cur] == '_' && *ne_cur > 0u) {
        (*ne_cur)--;
    }
    name_del();
}

static void name_clr(void)
{
    u32 i;

    for (i = 0; i < 8u; i++) {
        ne_buf[i] = '_';
    }
    *ne_cur = 0;
}

void name_draw(void *canvas)
{
    u32 i;

    ensure_bound();
    u8 cur = *ne_cur;
    u8 ch;

    ui_chrome(canvas, launcher_text, "NAME",
              name_owner == 1u ? "OK EXPORT" : name_owner == 5u ? "OK SAVE"
              : name_owner == 6u ? "OK BOUNCE" : (name_owner >= 2u ? "OK DONE" : "OK RENDER"));
    for (i = 0; i < 8u; i++) {
        int x = 8 + (int)i * 14;
        int y = 34;

        ch = ne_buf[i];
        line[0] = (char)(ch == '_' ? ' ' : ch);
        line[1] = 0;
        if (i == (u32)cur) {
            gfx_fill(x, y, 12, 14, G_INV_BG);
            ui_text(launcher_text,canvas, line, x + 3, y + 2, G_INV_FG);
        } else {
            gfx_rect(x, y, 12, 14, G_FRAME);
            ui_text(launcher_text,canvas, line, x + 3, y + 2, G_HI);
        }
    }
    if (name_owner < 3u || name_owner >= 5u) {
        ui_text(launcher_text,canvas, name_owner == 1u ? ".mid" : (name_owner == 2u ? ".stk" : ".wav"),
                      8 + 8 * 14 - 18, 52, G_DIM);
    }
    ui_text(launcher_text,canvas, "A:INS CLR:DEL", 4, 64, G_DIM);
    ui_text(launcher_text,canvas, "A:CUR B:ROW V:CHAR", 4, 76, G_DIM);
    ui_text_c(launcher_text, canvas, NAME_ROWS[name_row], 0, 128, 92, G_MID);
    ui_text(launcher_text,canvas, name_lower ? "abc" : "ABC", 4, 104, G_DIM);
}

void name_knob(int encoder, int delta)
{
    ensure_bound();
    if (delta == 0) {
        return;
    }
    if (encoder == 0) {
        name_move(delta > 0 ? 1 : -1);
    } else if (encoder == 1) {
        name_row_turn(delta);
    } else {
        name_step(delta > 0 ? 1 : -1);
    }
}

void name_key(u32 bit)
{
    ensure_bound();
    if (bit == KEY_CLR && name_empty()) {
        bit = KEY_CANCEL;
    }
    if (bit == KEY_LEFT) {
        name_move(-1);
    } else if (bit == KEY_RIGHT) {
        name_move(1);
    } else if (bit == KEY_UP) {
        name_step(1);
    } else if (bit == KEY_DOWN) {
        name_step(-1);
    } else if (bit == KEY_ENC_A) {
        name_ins();
    } else if (bit == KEY_DELETE) {
        name_clr();
    } else if (bit == KEY_VPRESS) {
        name_case_toggle();
    } else if (bit == KEY_CLR) {
        name_backspace();
    } else if (name_owner == 1u) {
        if (bit == KEY_OK) {
            state = smf_commit() == 1 ? S_ASK : S_SMF;
        } else if (bit == KEY_CANCEL) {
            state = S_SMF;
        }
    } else if (name_owner == 3u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                u32 i;

                for (i = 0; i < 9u; i++) {
                    pf_corner_name[ms_vec_edit & 3u][i] = ne_buf[i];
                }
            }
            state = S_SYNTH;
        }
    } else if (name_owner == 5u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                sb_save(ne_buf);
            }
            state = S_SKIP;
        }
    } else if (name_owner == 6u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                bn_start(ne_buf);
            }
            state = S_BOUNCE;
        }
    } else if (name_owner == 4u || name_owner == 7u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            unsigned bank = name_owner == 4u ? PF_ENGINE : PF_VECTOR;
            u8 slot = (u8)(name_owner == 4u ? ep_row - UI_PRESET_COUNT : pr_row - 1u);

            pf_status[0] = 0;
            if (bit == KEY_OK) {
                (void)pf_rename(bank, slot, ne_buf);
                pf_scan(bank);
            }
            state = S_SYNTH;
        }
    } else if (name_owner == 2u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            kit_dirty = 1;
            state = S_KITCFG;
        }
    } else if (bit == KEY_OK) {
        ms_render_begin(&ms_cfg);
        state = ms_render.state == MS_R_OVERWRITE_ASK ? S_ASK : S_SYNTH;
    } else if (bit == KEY_CANCEL) {
        state = S_SYNTH;
    }
}

void edit_name(u8 owner, const u8 *src)
{
    name_owner = owner;
    if (owner == 1u) {
        name_edit_bind(smf_name_base, &smf_name_cursor);
    } else if (owner == 2u) {
        name_edit_bind(ms_render.name_base, &ms_render.name_cursor);
    } else {
        name_edit_bind(pr_name, &pr_ncur);
    }
    ne_load_pad(ne_buf, ne_cur, src);
    state = S_NAME;
}