/* Eight-character name editor: buffer, draw, and keys. */
#include "name_edit.h"

#include "launcher_state.h"
#include "macro_synth.h"
#include "preset_file.h"
#include "smf.h"
#include "smf_util.h"
#include "skipback.h"
#include "bounce.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "synth_factory_presets.h"
#include "ui_style.h"
#include "ui_synth_tab.h"

/* Stock PROJECT RENAME grid (12 columns, read off the stock UI). Each key is
 * a (main, shifted) pair: letters are upper/lower, the rest swap symbols.
 * A ' ' in the shifted set is a dead key. Row 4: SHF DEL SPACE OK. */
#define GK_ROWS 4u
static const char *const GK_MAIN[GK_ROWS] = {"1234567890&'", "QWERTYUIOP()", "ASDFGHJKL+-=", "ZXCVBNM,._!#"};
static const char *const GK_ALT[GK_ROWS] = {"1234567890\"@", "qwertyuiop[]", "asdfghjkl;{}", "zxcvbnm$%`^ "};
static const u8 GK_LEN[GK_ROWS] = {12, 12, 12, 12};
enum { SP_SHF = 0, SP_DEL, SP_SPACE, SP_OK, SP_COUNT };
static const u8 SP_START[SP_COUNT] = {0, 2, 5, 9};
static u8 gk_row, gk_col, name_shift, name_fs;
static u8 *ne_buf;
static u8 *ne_cur;
static u8 ne_orig[NE_NAME_LEN + 1u], ne_orig_cur; /* entry snapshot: CANCEL restores it */

u8 ne_up_ch(u8 c)
{
    return (c >= 'a' && c <= 'z') ? (u8)(c - 32) : c;
}

void ne_set_cstr(const char *s, u8 *buf, u8 *cur)
{
    u32 i = 0;

    while (i < NE_NAME_LEN && s[i] != 0) {
        buf[i] = (u8)s[i];
        i++;
    }
    while (i < NE_NAME_LEN) {
        buf[i] = (u8)'_';
        i++;
    }
    buf[NE_NAME_LEN] = 0;
    *cur = 0;
}

void ne_load_pad(u8 *buf, u8 *cur, const u8 *src)
{
    u32 i;
    int end = 0;

    for (i = 0; i < NE_NAME_LEN; i++) {
        end |= !src[i];
        buf[i] = end ? (u8)'_' : src[i];
    }
    buf[NE_NAME_LEN] = 0;
    *cur = 0;
}

static void bind(u8 *buf, u8 *cur)
{
    ne_buf = buf;
    ne_cur = cur;
}

static void snap_orig(void)
{
    u32 i;

    for (i = 0; i < NE_NAME_LEN; i++) {
        ne_orig[i] = ne_buf[i];
    }
    ne_orig_cur = (u8)(*ne_cur > NE_NAME_LEN - 1u ? 0u : *ne_cur);
}

void name_edit_bind(u8 *buf, u8 *cur, u8 is_filename)
{
    bind(buf, cur);
    name_fs = is_filename;
    gk_row = gk_col = name_shift = 0;
    if (*ne_cur > NE_NAME_LEN - 1u) {
        *ne_cur = 0;
    }
    snap_orig();
}

/* usable here: any char, except FAT-illegal ones in filename mode */
static int ch_ok(u8 c)
{
    const char *bad = "\"*+,./:;<=>?[\\]|";

    while (name_fs && *bad) {
        if ((u8)*bad++ == c) {
            return 0;
        }
    }
    return 1;
}

static void ensure_bound(void)
{
    if (name_owner == NAME_OWNER_SMF) {
        bind(smf_name_base, &smf_name_cursor);
    } else if (name_owner == NAME_OWNER_SMF_PART) {
        bind(su_name, &su_ncur);
    } else if (name_owner == NAME_OWNER_KIT) {
        bind(ms_render.name_base, &ms_render.name_cursor);
    } else if (name_owner == NAME_OWNER_SYNTH || name_owner == NAME_OWNER_SYNTH_FILE) {
        bind(ms_render.synth_name, &ms_render.name_cursor);
    } else if (ne_buf != pr_name) {
        bind(pr_name, &pr_ncur);
    }
}

static void name_move(int d)
{
    if (d > 0 && *ne_cur < NE_NAME_LEN - 1u) {
        (*ne_cur)++;
    } else if (d < 0 && *ne_cur > 0u) {
        (*ne_cur)--;
    }
}

/* type c at the cursor (overwrite), then advance */
static void name_put(u8 c)
{
    ne_buf[*ne_cur] = c;
    name_move(1);
}

/* V turn: the other half of the current char's key (case or symbol) */
static void name_swap(void)
{
    u8 *b = ne_buf + *ne_cur;
    u32 r, k;

    if (*b == '_') {
        return;
    }
    for (r = 0; r < GK_ROWS; r++) {
        for (k = 0; k < GK_LEN[r]; k++) {
            if ((u8)GK_MAIN[r][k] == *b) {
                if (GK_ALT[r][k] != ' ' && ch_ok((u8)GK_ALT[r][k])) {
                    *b = (u8)GK_ALT[r][k];
                }
                return;
            }
            if ((u8)GK_ALT[r][k] == *b && *b != ' ') {
                if (ch_ok((u8)GK_MAIN[r][k])) {
                    *b = (u8)GK_MAIN[r][k];
                }
                return;
            }
        }
    }
}

static int name_empty(void)
{
    u32 i;

    for (i = 0; i < NE_NAME_LEN; i++) {
        if (ne_buf[i] != '_') {
            return 0;
        }
    }
    return 1;
}

static void name_backspace(void)
{
    u32 i;

    if (ne_buf[*ne_cur] == '_' && *ne_cur > 0u) {
        (*ne_cur)--;
    }
    for (i = *ne_cur; i < NE_NAME_LEN - 1u; i++) {
        ne_buf[i] = ne_buf[i + 1u];
    }
    ne_buf[NE_NAME_LEN - 1u] = '_';
}

static void name_clr(void)
{
    u32 i;

    for (i = 0; i < NE_NAME_LEN; i++) {
        ne_buf[i] = '_';
    }
    *ne_cur = 0;
}

static u8 sp_of(u8 col)
{
    return col < 2u ? SP_SHF : col < 5u ? SP_DEL : col < 9u ? SP_SPACE : SP_OK;
}

static u8 gk_clamp(u8 row, u8 col)
{
    return (row < GK_ROWS && col >= GK_LEN[row]) ? (u8)(GK_LEN[row] - 1u) : col;
}

static void grid_move(u32 bit)
{
    if (bit == KEY_UP || bit == KEY_DOWN) {
        gk_row = (u8)((gk_row + (bit == KEY_DOWN ? 1u : GK_ROWS)) % (GK_ROWS + 1u));
        gk_col = gk_clamp(gk_row, gk_col);
    } else if (gk_row < GK_ROWS) {
        u8 n = GK_LEN[gk_row];

        gk_col = (u8)(bit == KEY_RIGHT ? (gk_col + 1u) % n : (gk_col + n - 1u) % n);
    } else {
        u8 s = (u8)((sp_of(gk_col) + (bit == KEY_RIGHT ? 1u : SP_COUNT - 1u)) % SP_COUNT);

        gk_col = SP_START[s];
    }
}

static const char *owner_hint(void)
{
    /* the physical OK types a character; the right AUX key (SELR) commits */
    return name_owner >= NAME_OWNER_KIT && name_owner != NAME_OWNER_SKIPBACK && name_owner != NAME_OWNER_BOUNCE && name_owner != NAME_OWNER_SMF_PART && name_owner != NAME_OWNER_SYNTH_FILE ? "SELR:DONE" : "SELR:SAVE";
}

static void key_cell(void *canvas, int x, int y, int w, const char *s, int on, u8 fg, u8 frame)
{
    if (on) {
        gfx_fill(x, y, w, 12, G_INV_BG);
        fg = G_INV_FG;
    } else {
        gfx_rect(x, y, w, 12, frame);
    }
    ui_text_c(launcher_text, canvas, s, x, w, y + 1, fg);
}

void name_draw(void *canvas)
{
    u32 i, r, k;

    ensure_bound();
    ui_chrome(canvas, launcher_text, "NAME", owner_hint());
    for (i = 0; i < NE_NAME_LEN; i++) {
        int x = 8 + (int)i * 14;
        u8 ch = ne_buf[i];

        line[0] = (char)(ch == '_' ? ' ' : ch);
        line[1] = 0;
        if (i == (u32)*ne_cur) {
            gfx_fill(x, 16, 12, 14, G_INV_BG);
            ui_text(launcher_text, canvas, line, x + 3, 18, G_INV_FG);
        } else {
            gfx_rect(x, 16, 12, 14, G_FRAME);
            ui_text(launcher_text, canvas, line, x + 3, 18, G_HI);
        }
    }
    if (name_owner < NAME_OWNER_CORNER || name_owner == NAME_OWNER_SKIPBACK || name_owner == NAME_OWNER_BOUNCE || name_owner == NAME_OWNER_SMF_PART
        || name_owner == NAME_OWNER_SYNTH_FILE) {
        ui_text(launcher_text, canvas, name_owner == NAME_OWNER_SMF || name_owner == NAME_OWNER_SMF_PART ? ".mid" : (name_owner == NAME_OWNER_KIT ? ".stk" : ".wav"),
                8 + (int)NE_NAME_LEN * 14 - 26, 32, G_DIM);
    }
    for (r = 0; r < GK_ROWS; r++) {
        for (k = 0; k < GK_LEN[r]; k++) {
            int on = (r == gk_row && k == gk_col);
            char c = name_shift ? GK_ALT[r][k] : GK_MAIN[r][k];

            line[0] = c;
            line[1] = 0;
            key_cell(canvas, 4 + (int)k * 10, 45 + (int)r * 13, 10, line, on,
                     ch_ok((u8)c) ? G_HI : G_GRID, G_GRID);
        }
    }
    for (k = 0; k < SP_COUNT; k++) {
        static const char *const LAB[4] = {"SHF", "DEL", "SPACE", "OK"};
        static const u8 W[4] = {2, 3, 4, 3};
        int on = (gk_row == GK_ROWS && sp_of(gk_col) == k);
        u8 fg = (k == SP_SHF && name_shift) ? G_HI : k == SP_OK ? G_HI : G_MID;

        key_cell(canvas, 4 + SP_START[k] * 10, 97, W[k] * 10, LAB[k], on, fg,
                 (k == SP_OK || (k == SP_SHF && name_shift)) ? G_HI : G_FRAME);
    }
}

void name_knob(int encoder, int delta)
{
    ensure_bound();
    if (delta == 0) {
        return;
    }
    if (encoder == 0) {
        name_move(delta > 0 ? 1 : -1);
    } else if (encoder == ENC_VALUE) {
        name_swap();
    }
}

static void name_finish(u32 bit)
{
    u32 i;

    if (bit == KEY_OK && name_empty()) {
        return; /* never commit an all-blank name */
    }
    if (bit == KEY_CANCEL) {
        for (i = 0; i < NE_NAME_LEN; i++) {
            ne_buf[i] = ne_orig[i];
        }
        *ne_cur = ne_orig_cur;
    }
    if (name_owner == NAME_OWNER_SYNTH_FILE) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            ms_render_apply_name();
            state = S_SYNTH;
        }
        return;
    }
    if (name_owner == NAME_OWNER_SMF_PART) {
        if (bit == KEY_OK) {
            state = su_commit() == 1 ? S_ASK : su_back;
        } else if (bit == KEY_CANCEL) {
            state = su_back;
        }
        return;
    }
    if (name_owner == NAME_OWNER_SMF) {
        if (bit == KEY_OK) {
            state = smf_commit() == 1 ? S_ASK : S_SMF;
        } else if (bit == KEY_CANCEL) {
            state = S_SMF;
        }
    } else if (name_owner == NAME_OWNER_CORNER) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                u32 i;

                for (i = 0; i < NE_NAME_LEN + 1u; i++) {
                    pf_corner_name[ms_vec_edit & (PF_CORNERS - 1u)][i] = ne_buf[i];
                }
            }
            state = S_CORNER; /* RENAME is on the corner tools screen */
        }
    } else if (name_owner == NAME_OWNER_SKIPBACK) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                sb_save(ne_buf);
            }
            state = S_SKIP;
        }
    } else if (name_owner == NAME_OWNER_BOUNCE) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                bn_start(ne_buf);
            }
            state = S_BOUNCE;
        }
    } else if (name_owner == NAME_OWNER_ENGINE_PRESET || name_owner == NAME_OWNER_VECTOR_PRESET) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            unsigned bank = name_owner == NAME_OWNER_ENGINE_PRESET ? PF_ENGINE : PF_VECTOR;
            u8 slot = (u8)(name_owner == NAME_OWNER_ENGINE_PRESET ? ep_row - UI_PRESET_COUNT : pr_row - 1u);

            pf_status[0] = 0;
            if (bit == KEY_OK) {
                (void)pf_rename(bank, slot, ne_buf);
                pf_scan(bank);
            }
            state = S_SYNTH;
        }
    } else if (name_owner == NAME_OWNER_KIT) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            kit_dirty |= bit == KEY_OK;
            state = S_KITCFG;
        }
    } else if (bit == KEY_OK) {
        ms_render_begin(&ms_cfg);
        state = ms_render.state == MS_R_OVERWRITE_ASK ? S_ASK : S_SYNTH;
    } else if (bit == KEY_CANCEL) {
        state = S_SYNTH;
    }
}


static void grid_enter(void)
{
    if (gk_row < GK_ROWS) {
        u8 c = (u8)(name_shift ? GK_ALT[gk_row][gk_col] : GK_MAIN[gk_row][gk_col]);

        if (c != ' ' && ch_ok(c)) {
            name_put(c);
        }
        return;
    }
    switch (sp_of(gk_col)) {
    case SP_SHF:
        name_shift ^= 1u;
        break;
    case SP_DEL:
        name_backspace();
        break;
    case SP_SPACE:
        name_put('_');
        break;
    default:
        name_finish(KEY_OK);
        break;
    }
}

void name_key(u32 bit)
{
    ensure_bound();
    if (bit == KEY_CLR && name_empty()) {
        bit = KEY_CANCEL; /* CLR is back: empty name leaves */
    }
    if (bit == KEY_UP || bit == KEY_DOWN || bit == KEY_LEFT || bit == KEY_RIGHT) {
        grid_move(bit);
    } else if (bit == KEY_SELR) {
        name_finish(KEY_OK); /* right AUX "OK", as in stock */
    } else if (bit == KEY_OK) {
        grid_enter();
    } else if (bit == KEY_ENC_A) {
        name_put('_');
    } else if (bit == 0u) {
        name_backspace();
    } else if (bit == KEY_VPRESS) {
        name_shift ^= 1u;
    } else if (bit == KEY_CLR) {
        name_backspace();
    } else if (bit == KEY_DELETE) {
        name_clr(); /* FUNC+CLR wipes the whole name */
    } else if (bit == KEY_CANCEL) {
        name_finish(bit);
    }
}

void edit_name(u8 owner, const u8 *src, u8 is_filename)
{
    name_owner = owner;
    name_fs = is_filename;
    if (owner == NAME_OWNER_SMF) {
        bind(smf_name_base, &smf_name_cursor);
    } else if (owner == NAME_OWNER_KIT) {
        bind(ms_render.name_base, &ms_render.name_cursor);
    } else {
        bind(pr_name, &pr_ncur);
    }
    ne_load_pad(ne_buf, ne_cur, src);
    gk_row = gk_col = name_shift = 0;
    snap_orig();
    state = S_NAME;
}