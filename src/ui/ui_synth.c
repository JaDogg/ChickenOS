/* SYNTH screen: init, layout, encoders, presets, and drawing. */
#include "macro_synth.h"
#include "ui_gfx.h"
#include "synth_factory_presets.h"
#include "ui_synth.h"
#include "name_edit.h"
#include "ui_pic.h"
#include "ui_style.h"
#include "ui_synth_tab.h"
#include "preset_file.h"
#include "fx_audition.h"
#include "launcher_state.h"
#include "wav_kit.h"

/* The filter LFO's rate and depth show on two pages but are one value. */
static u8 shared_param(u8 pi)
{
    if (pi == PI_FLT_LFORATE) return PI_FLFO_RATE;
    if (pi == PI_FLFO_DEPTH) return PI_FLT_LFOD;
    return pi;
}

/* LFO DEST is a label: each page has a fixed target (PIT, AMP, CUT, MRPH). */
static u8 is_dest(u8 pi)
{
    return pi == PI_PLFO_DEST || pi == PI_ALFO_DEST || pi == PI_FLFO_DEST || pi == PI_MLFO_DEST;
}

/* Bar fill 0..127: stepped params (enum, slot, on/off) span their own range. */
u8 synth_bar127(u8 pi, u8 v)
{
    u8 mx = synth_pmax(pi);

    if (mx >= 127u || mx == 0u) {
        return v > 127u ? 127u : v;
    }
    if (v > mx) {
        v = mx;
    }
    return (u8)((u32)v * 127u / mx);
}

void ui_synth_init(void)
{
    ui_preset_seed();
    ms_vec_init();
}

/* Stock look: title and a full rule on top (the speaker icon sits above it),
 * a rule and a divider for the function bar below. The firmware draws the
 * back arrow into the left cell itself, so only the right cell is ours.
 * A glyph covers rows y+2 .. y+9 of the y we pass to text(). */
void ui_chrome(void *canvas, UiTextFn text, const char *title, const char *hint)
{
    if (text) {
        ui_title(text, canvas, title, 0, 0, 1, 0, 1);
        ui_fnbar(text, canvas, 0, hint);
    }
}

static const u8 PIC_MAP[ST_NTAB] = {
    PIC_NONE, PIC_OSC, PIC_FM, PIC_NOISE, PIC_MIX, PIC_FILTER,
    PIC_ENV, PIC_ENV, PIC_ENV, PIC_LFO, PIC_OUT, PIC_NONE
};

static u8 focus_enc;

u8 ui_synth_focus(void)
{
    return focus_enc;
}

u8 ui_synth_npage(u8 tab)
{
    return tab < ST_NTAB ? STABS[tab].npage : 1u;
}

/* a corner name other than the "CORNER_x" default (or not yet set) */
static int corner_named(u32 j)
{
    static const char def[] = "CORNER_";
    u32 k;

    if (!pf_corner_name[j][0]) {
        return 0;
    }
    for (k = 0; k < 7u; k++) {
        if (pf_corner_name[j][k] != (u8)def[k]) {
            return 1;
        }
    }
    return 0;
}

/* "A BEL": keeps every tab name clear of the firmware's speaker icon */
#define TITLE_CHARS 5u

/* "A BASS": corner letter and its name, else the preset's; out >= 12 bytes */
static void corner_label(u32 i, char *out)
{
    u8 sl = i == 0u ? ms_cfg.vec_a : i == 1u ? ms_cfg.vec_b
          : i == 2u ? ms_cfg.vec_c : ms_cfg.vec_d;
    u32 k;

    out[0] = (char)('A' + i);
    out[1] = ' ';
    out[2] = 0;
    if (corner_named(i)) {
        for (k = 0; k < PF_NAME; k++) {
            u8 ch = pf_corner_name[i][k];

            out[2 + k] = (char)(ch == '_' ? ' ' : ch);
        }
        out[2 + PF_NAME] = 0;
    } else {
        ui_str_append(out, ui_preset_name(sl));
    }
}

void ui_synth_draw(void *canvas, u8 tab, u8 page, UiTextFn text)
{
    const stab_t *tb;
    u32 i;
    u8 np;

    if (tab >= ST_NTAB) {
        tab = 0;
    }
    tb = &STABS[tab];
    np = tb->npage;
    if (page >= np) {
        page = 0;
    }
    if (tb->pic == SPIC_PRE) {
        ui_title(text, canvas, "VEC PRESETS", 0, page, np, tab, ST_NTAB);
    } else if (tb->pic == SPIC_VEC && page == ST_VEC_PRESET_PAGE) {
        ui_title(text, canvas, "ENG PRESETS", 0, page, np, tab, ST_NTAB);
    } else if (tb->pic == SPIC_VEC || tb->pic == SPIC_OUT) {
        ui_title(text, canvas, "SYNTH", tb->name, page, np, tab, ST_NTAB);
    } else {
        /* a voice page: say which corner the knobs edit */
        char who[12];
        u32 n;

        corner_label(ms_vec_edit & 3u, who);
        for (n = 0; n < TITLE_CHARS && who[n]; n++) {
        }
        who[n] = 0;
        while (n > 1u && who[n - 1u] == ' ') {
            who[--n] = 0;
        }
        ui_title(text, canvas, who, tb->name, page, np, tab, ST_NTAB);
    }
    if (tb->pic == SPIC_PRE || (tb->pic == SPIC_VEC && page == ST_VEC_PRESET_PAGE)) {
        /* the launcher draws the preset lists */
        ui_fnbar(text, canvas, "<>", "OK:LOAD");
        ui_indicators(text, canvas, page, np, tab, ST_NTAB);
        return;
    }
    ui_fnbar(text, canvas, "<>",
             tb->pic == SPIC_OUT ? (ms_render.state == MS_R_RENDERING ? "CLR:STOP" : "OK/EDIT") : tb->pic == SPIC_VEC ? "OK/EDIT" :
             np > 1u ? "OK:PAGE" : "");
    ui_indicators(text, canvas, page, np, tab, ST_NTAB);
    if (tb->pic == SPIC_ENV_A || tb->pic == SPIC_ENV_F || tb->pic == SPIC_ENV_M) {
        pic_env((const u8 *)&ms_cfg, tb->pi[0][0], focus_enc);
    } else if (tb->pic == SPIC_FILTER) {
        pic_filter((const u8 *)&ms_cfg);
    } else if (tb->pic == SPIC_LFO) {
        pic_lfo((const u8 *)&ms_cfg, PI_PLFO_WAVE + 4 * (int)page);
    } else if (tb->pic == SPIC_MIX) {
        pic_mix((const u8 *)&ms_cfg);
    } else if (PIC_MAP[tab] != PIC_NONE) {
        ui_draw_picture(PIC_MAP[tab], text, canvas);
    }
    if (tb->pic == SPIC_VEC) {
        static char lab[4][12];
        int px = 5 + (int)(((u32)ms_cfg.vec_x * 52u) >> 7);
        int py = 17 + (int)(((u32)ms_cfg.vec_y * 48u) >> 7);

        gfx_rect(4, 16, 56, 52, 6);
        gfx_dots_h(4, 59, 42, 3);
        /* box corners: X mixes left->right, Y top->bottom (vec_wxy) */
        for (i = 0; i < 4u; i++) {
            char c[2] = {(char)('A' + i), 0};

            text(canvas, c, (i & 1u) ? 51 : 7, (i & 2u) ? 56 : 16,
                 i == ms_vec_edit ? 15 : 6);
        }
        if (ms_cfg.vec_xdepth != 64u || ms_cfg.vec_ydepth != 64u) {
            int qx = 5 + (int)(((u32)ms_vec_x * 52u) >> 7);
            int qy = 17 + (int)(((u32)ms_vec_y * 48u) >> 7);
            gfx_rect(px - 2, py - 2, 5, 5, 8); /* rest point, hollow */
            gfx_fill(qx - 2, qy - 2, 5, 5, 15);
        } else {
            gfx_fill(px - 2, py - 2, 5, 5, 15);
        }
        for (i = 0; i < 4u; i++) {
            corner_label(i, lab[i]);
            if (i == ms_vec_edit) {
                ui_inv(text, canvas, lab[i], 64, 62, 18 + (int)i * 12);
            } else {
                text(canvas, lab[i], 64, 18 + (int)i * 12, 8);
            }
        }
    }
    for (i = 0; i < 4u; i++) {
        u8 pi = tb->pi[page][i];
        u8 v;
        char val[10];

        if (pi == ST_NP) {
            continue;
        }
        /* On the LFO tab the page number is the target: PIT, AMP, CUT. */
        if (!synth_pused(shared_param(pi))) {
            ui_knob_off(text, canvas, (int)i, synth_plab(pi));
            continue;
        }
        v = is_dest(pi) ? page : MS_PARAM(&ms_cfg, shared_param(pi));
        synth_val_text(val, pi, v);
        ui_knob_col(text, canvas, (int)i, synth_plab(pi), val, is_dest(pi) ? 0xFFu : synth_bar127(pi, v),
                    PMETA[pi].kind == K_SIGNED || PMETA[pi].kind == K_CENTS,
                    i == focus_enc);
    }
}

u8 ui_synth_pmax(u8 pi)
{
    return synth_pmax(pi);
}

/* The OSC2 bytes (fm_*) mean something else in every engine. After ENG changes, put them all back to
 * that engine's start values and keep each inside its own min/max. */
void ui_synth_osc2_reset(void)
{
    static const u8 PI[7] = {PI_FM_RATIO, PI_FM_INDEX, PI_FM_FDBK, PI_FM_WAVE, PI_FM_MODLVL, PI_FM_DETUNE, PI_FM_4OP};
    ms_config_t d;
    u8 i;

    ms_config_defaults(&d);
    if (ms_cfg.osc2_engine == MS_OSC2_FM) {
        ms_cfg.fm_ratio = d.fm_ratio;
        ms_cfg.fm_index = d.fm_index;
        ms_cfg.fm_fdbk = d.fm_fdbk;
        ms_cfg.fm_wave = d.fm_wave;
        ms_cfg.fm_modlvl = d.fm_modlvl;
    } else {
        ms_cfg.fm_ratio = 0;  /* WV: WAVA 0.  CHIP: WAVE 0 */
        ms_cfg.fm_index = 0;  /* WV: MORF 0.  CHIP: CRSH off */
        ms_cfg.fm_fdbk = ms_cfg.osc2_engine == MS_OSC2_CHIP ? 76u : 0u; /* WV: WARP 0.  CHIP: DUTY 50% */
        ms_cfg.fm_wave = 0;   /* WV: WAVB 0.  CHIP: LFSR 0 */
        ms_cfg.fm_modlvl = 0; /* WV: XFAD.  CHIP: PULS */
    }
    ms_cfg.fm_detune = d.fm_detune;
    ms_cfg.fm_oct = d.fm_oct;
    ms_cfg.fm_level = d.fm_level;
    for (i = 0; i < 7u; i++) {
        u8 hi = ui_synth_pmax(PI[i]);

        if (MS_PARAM(&ms_cfg, PI[i]) > hi) {
            MS_PARAM(&ms_cfg, PI[i]) = hi;
        }
    }
}

void ui_synth_knob(u8 tab, u8 page, u8 enc, int delta)
{
    u8 pi;
    int v, hi, d;

    if (delta == 0) {
        return;
    }
    if (tab == SPIC_PRE || (tab == SPIC_VEC && page == ST_VEC_PRESET_PAGE)) {
        pr_confirm = 0;
        rst_state = 0;
    }
    if (tab >= ST_NTAB || page >= STABS[tab].npage || enc > 3u) {
        return;
    }
    focus_enc = enc;
    pi = STABS[tab].pi[page][enc];
    if (pi == ST_NP || is_dest(pi)) {
        return;
    }
    pi = shared_param(pi);
    if (!synth_pused(pi)) {
        return;
    }
    hi = (int)ui_synth_pmax(pi);
    d = delta > 0 ? 1 : -1;
    if (synth_pkind(pi) != K_ENUM && synth_pkind(pi) != K_ONOFF) {
        d = (delta > 3 || delta < -3) ? delta * 4 : delta;
    }
    if (pi == PI_VEC_A || pi == PI_VEC_B || pi == PI_VEC_C || pi == PI_VEC_D) {
        pf_corner_pick((u8)(pi == PI_VEC_A ? 0u : pi == PI_VEC_B ? 1u : pi == PI_VEC_C ? 2u : 3u),
                       delta > 0 ? 1 : -1);
        return;
    }
    v = (int)MS_PARAM(&ms_cfg, pi) + d;
    if (v < 0) {
        v = 0;
    }
    if (v > hi) {
        v = hi;
    }
    if (pi == PI_OSC2_ENG && v != (int)ms_cfg.osc2_engine) {
        MS_PARAM(&ms_cfg, pi) = (u8)v;
        ui_synth_osc2_reset();
    }
    MS_PARAM(&ms_cfg, pi) = (u8)v;

}

void ui_synth_screen_key(u32 bit)
{
    u8 np = ui_synth_npage(tab);
    u8 rst = rst_state;

    rst_state = 0;
    if (tab == SPIC_PRE && bit != KEY_LEFT && bit != KEY_RIGHT
        && (bit != KEY_CLR || pr_confirm || rst)) {
        if (bit == KEY_CLR) {
            pr_confirm = 0;
        } else {
            preset_key(bit, rst);
        }
        return;
    }
    if (on_engine_presets() && bit != KEY_LEFT && bit != KEY_RIGHT
        && bit != KEY_EDIT && (bit != KEY_CLR || pr_confirm)) {
        ep_key(bit);
        return;
    }
    if (bit == KEY_UP) {
        sub = (u8)(sub > 0u ? sub - 1u : np - 1u);
    } else if (bit == KEY_DOWN) {
        sub = (u8)(sub + 1u < np ? sub + 1u : 0u);
    } else if (bit == KEY_LEFT) {
        tab = (u8)(tab == 0u ? ST_NTAB - 1u : tab - 1u);
        sub = 0;
    } else if (bit == KEY_RIGHT) {
        tab = (u8)((tab + 1u) % ST_NTAB);
        sub = 0;
    } else if (bit == KEY_OK) {
        if (tab == SPIC_OUT) {
            do_action(ACT_RENDER);
        } else if (tab == SPIC_VEC) {
            ms_vec_set_edit((u8)((ms_vec_edit + 1u) & 3u));
        } else if (np > 1u) {
            sub = (u8)(sub + 1u < np ? sub + 1u : 0u);
        }
    } else if (bit == KEY_EDIT && tab == SPIC_VEC) {
        pr_confirm = 0;
        rst_state = 0;
        ct_enter();
    } else if (bit == KEY_EDIT && tab == SPIC_OUT && ms_render.state != MS_R_RENDERING) {
        name_owner = NAME_OWNER_SYNTH_FILE;
        name_edit_bind(ms_render.synth_name, &ms_render.name_cursor, 1);
        state = S_NAME;
    } else if (bit == KEY_CLR) {
        ms_render_abort();
        fx_audition_restore();
        state = S_MENU;
    }
    if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        pr_confirm = 0;
    }
    if (tab == SPIC_PRE && sub == 0u && (bit == KEY_LEFT || bit == KEY_RIGHT)) {
        pr_enter();
    }
}

void ui_synth_value_turn(int delta)
{
    u32 next = delta > 0 ? KEY_DOWN : KEY_UP;
    u32 more = delta > 0 ? KEY_RIGHT : KEY_LEFT;

    if (delta == 0) {
        return;
    }
    if (state == S_MENU) {
        menu_key(next);
    } else if (state == S_WAV) {
        wk_move(delta > 0 ? 1 : -1);
    } else if (state == S_SMF) {
        smf_key(delta > 0 ? KEY_UP : KEY_DOWN);
    } else if (state == S_KITCFG) {
        if (kit_row < KIT_ROW_FILE || kit_row > KIT_ROW_BUILD) {
            kitcfg_key(more);
        } else {
            kitcfg_key(next);
        }
    } else if (state == S_BOUNCE) {
        bounce_key(more);
    } else if (state == S_CORNER) {
        ct_key(ct_row == 0u || ct_row == 2u ? more : next);
    } else if (state == S_SYNTH) {
        if (on_engine_presets()) {
            rst_state = 0;
            ep_key(next);
        } else if (tab == SPIC_PRE) {
            rst_state = 0;
            preset_key(next, 0);
        } else {
            u8 enc = tab == SPIC_VEC && sub == 0u ? ms_vec_edit : ui_synth_focus();

            ui_synth_knob(tab, sub, enc, delta);
        }
    }
}
