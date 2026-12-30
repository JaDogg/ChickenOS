/* EXTRA launcher for SmplTrek 3.2.174 — hooks, menu, and screen dispatch. */
#include <stdint.h>

#include "bounce.h"
#include "core/str.h"
#include "fx_audition.h"
#include "launcher_state.h"
#include "macro_synth.h"
#include "name_edit.h"
#include "skipback.h"
#include "settings.h"
#include "slice_ui.h"
#include "smf.h"
#include "smf_util.h"
#include "ui_gfx.h"
#include "ui_icons.h"
#include "ui_layout.h"
#include "ui_list.h"
#include "ui_style.h"
#include "ui_synth.h"
#include "ui_synth_tab.h"

static u8 pads_lit;
static u32 last_draw_tick;

static void light_pads(int on)
{
    int i;

    for (i = 0; i < (int)SMPLTREK_PAD_COUNT; i++) {
        PAD_RGB_SET(i, PAD_RGB_TURN_OFF, PAD_RGB_TURN_OFF,
                    on ? PAD_RGB_TURN_ON : PAD_RGB_TURN_OFF);
    }
    pads_lit = (u8)on;
}

extern u8 __far_start[], __far_end[];

static u32 load_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* Leaving with a half-typed synth WAV name puts the old one back. */
static void drop_unsaved_name(void)
{
    if (state == S_NAME && (name_owner == NAME_OWNER_SYNTH || name_owner == NAME_OWNER_SYNTH_FILE)) {
        name_key(KEY_CANCEL);
    }
}

static void fresh_entry_check(void)
{
    u32 now = CLOCK_MS;

    if (now - last_draw_tick > 600u && last_draw_tick != 0u && magic == CHICKEN_INIT_MAGIC) {
        drop_unsaved_name();
        if (ms_render.state == MS_R_RENDERING) {
            ms_render_abort();
        } else if (ms_render.state == MS_R_OVERWRITE_ASK) {
            ms_overwrite_cancel();
        }
        fx_audition_restore();
        bn_abort();
        sb_abort();
        func_held = 0;
        name_owner = NAME_OWNER_SYNTH;
        pr_confirm = CONFIRM_NONE;
        rst_state = 0;
        state = S_MENU;
        menu_row = 0;
        tab = 0;
        sub = 0;
    }
    last_draw_tick = now;
}

static void ensure_init(void)
{
    volatile u8 *z;

    if (magic == CHICKEN_INIT_MAGIC) {
        return;
    }
    for (z = __far_start; z < __far_end; z++) {
        *z = 0;
    }
    ms_config_defaults(&ms_cfg);
    ms_render_init();
    ms_render_arm_defaults();
    state = S_MENU;
    tab = 0;
    sub = 0;
    smf_init();
    ms_set_file_exists_fn(smf_file_exists);
    ui_synth_init();
    st_load();
    magic = CHICKEN_INIT_MAGIC;
    CACHE_WBINV(PAYLOAD_BASE, PAYLOAD_CACHE_BYTES, CACHE_TYPE_ALL, 1);
}

static void draw_menu(void *canvas)
{
    static const struct { u8 icon; const char *name, *d1, *d2; } MENU[MENU_N] = {
        {ICON_SYNTH, "SYNTH",       "vector synth",       "render to WAV"},
        {ICON_MIDI,  "SMF EXPORT",  "track + scene",      "to Pool/SMF .mid"},
        {ICON_MIDI,  "SMF UTIL",    "trim / append",      "Pool/SMF .mid files"},
        {ICON_MIDI,  "SMF GEN",     "chords bass melody", "new .mid part"},
        {ICON_SYNTH, "STK KIT",     "synth/WAV to scale", "to Pool/Kit .stk"},
        {ICON_SYNTH, "SKIPBACK",    "keep last 16 s",     "to Pool/Audio .wav"},
        {ICON_SYNTH, "BOUNCE",      "clip or scene",      "to Pool/Audio .wav"},
        {ICON_DISK,  "SETTINGS",    "global options",     "normalise renders"},
        {ICON_INFO,  "INFORMATION", "versions + patches", "build info"},
#ifdef DIAGNOSTIC_DEBUG
        {ICON_INFO,  "DIAG",        "device counters",    "key + pad hits"},
#else
        {ICON_INFO,  "Build " CHICKEN_BUILD, "Chicken OS", ""},
#endif
    };
    const char *d2;
    u32 i, k;

    ui_chrome(canvas, launcher_text, "Chicken OS", "OK:OPEN");
    for (k = 0; k < (MENU_N < UI_MENU_ROWS ? MENU_N : UI_MENU_ROWS); k++) {
        int y = UI_MENU_FIRST_Y + (int)k * UI_LIST_ROW_STEP11;

        i = k + (menu_row < UI_MENU_ROWS ? 0u : menu_row - (UI_MENU_ROWS - 1u));
        if (i == menu_row) {
            ui_list_invert_band(y, UI_LIST_ROW_H11);
            ui_icon(MENU[i].icon, 6, y + 2, G_INV_FG);
            ui_text(launcher_text, canvas, MENU[i].name, 20, y + 2, G_INV_FG);
            ui_icon(ICON_ARR_R, 116, y + 2, G_INV_FG);
        } else {
            ui_icon(MENU[i].icon, 6, y + 2, G_DIM);
            ui_text(launcher_text, canvas, MENU[i].name, 20, y + 2, G_MID);
        }
        if (i == ROW_SKIP) {
            ui_text(launcher_text, canvas, skip_state_label(), 86, y + 2,
                    i == menu_row ? G_INV_FG : G_HI);
        }
    }
    gfx_dots_h(2, 125, UI_MENU_DIVIDER_Y, G_GRID);
    d2 = MENU[menu_row].d2;
    if (menu_row == ROW_KIT && ms_render.status[0] == 'K') {
        d2 = ms_render.status;
    }
    if (menu_row == ROW_BOUNCE && sb_state() != SB_OFF) {
        d2 = "SKIPBACK IS ON";
    }
    ui_text(launcher_text, canvas, MENU[menu_row].d1, 4, UI_MENU_DIVIDER_Y, G_DIM);
    ui_text(launcher_text, canvas, d2, 4, 104, G_DIM);
}

void draw_ask(void *canvas)
{
    const char *file;

    ui_chrome(canvas, launcher_text, "OVERWRITE?", "OK:REPL");
    gfx_fill(8, 30, 112, 56, G_BG);
    gfx_rect(8, 30, 112, 56, G_HI);
    gfx_rect(9, 31, 110, 54, G_FRAME);
    ui_icon(ICON_WARN, 14, 36, G_HI);
    ui_text(launcher_text, canvas, "OVERWRITE?", 26, 34, G_HI);
    if (name_owner == NAME_OWNER_SMF || name_owner == NAME_OWNER_SMF_PART) {
        str_path_build_trim(line, "", name_owner == NAME_OWNER_SMF_PART ? (const char *)su_name : (const char *)smf_name_base,
                            1u, ".mid");
        file = line;
    } else {
        file = ms_render.filename;
        if (ms_render.kit) {
            str_path_build_trim(line, "", (const char *)ms_render.name_base, 0u, ".stk");
            file = line;
        }
    }
    ui_text_c(launcher_text, canvas, file, 8, 112, 48, G_MID);
    ui_text(launcher_text, canvas, "CLR", 16, 66, G_DIM);
    ui_text(launcher_text, canvas, "KEEP", 40, 66, G_MID);
    gfx_fill(70, 66, 46, 11, G_INV_BG);
    ui_text(launcher_text, canvas, "OK:REPL", 71, 66, G_INV_FG);
}

void ask_key(u32 bit)
{
    if (name_owner == NAME_OWNER_SMF_PART) {
        if (bit == KEY_OK) {
            su_overwrite_yes();
            state = su_back;
        } else if (bit == KEY_CLR) {
            su_overwrite_no();
            state = S_NAME;
        }
        return;
    }
    if (name_owner == NAME_OWNER_SMF) {
        if (bit == KEY_OK) {
            smf_overwrite_yes();
            state = S_SMF;
        } else if (bit == KEY_CLR) {
            smf_overwrite_no();
            state = S_NAME;
        }
        return;
    }
    if (bit == KEY_OK) {
        u8 kit = ms_render.kit;

        ms_overwrite_confirm();
        state = kit ? S_KIT : S_SYNTH;
    } else if (bit == KEY_CLR) {
        u8 kit = ms_render.kit;

        ms_overwrite_cancel();
        if (!kit) { /* the editor was not open before: CANCEL must restore this name */
            name_edit_bind(ms_render.synth_name, &ms_render.name_cursor, 1);
        }
        state = kit ? S_KITCFG : S_NAME;
    }
}

static void service(void)
{
    sb_step();
    bn_step();
    if (state != S_SYNTH) {
        fx_audition_restore();
    }
    if (ms_ring.active) {
        ms_audition_step();
        aud_peak = ms_audition_peak();
    }
    if (ms_render.state == MS_R_RENDERING) {
        (void)ms_render_step();
    }
    if (state == S_SLICE) {
        sui_step();
    }
}

/* Debug capture only: the stock screen object our draw hook was called on,
 * its vtable and its child pointer. Changes nothing in the stock UI. */
static void record_stock_screen_ptrs(void *self)
{
    self_seen = (u32)self;
    if (self_seen >= OS_RAM_BASE) {
        vt_seen = *(u32 *)self;
        child_seen = *(u32 *)((u8 *)self + 8);
    }
}

void menu_key(u32 bit)
{
    if (menu_row >= MENU_N) {
        menu_row = 0;
    }
    if (bit == KEY_UP) {
        menu_row = (u8)(menu_row == 0u ? MENU_N - 1u : menu_row - 1u);
    } else if (bit == KEY_DOWN) {
        menu_row = (u8)(menu_row == MENU_N - 1u ? 0u : menu_row + 1u);
    } else if (bit == KEY_OK) {
        if (menu_row == ROW_INFO) {
            state = S_INFO;
        } else if (menu_row == ROW_SET) {
            settings_enter();
            state = S_SETTINGS;
        } else if (menu_row == ROW_SYNTH) {
            state = S_SYNTH;
            ms_audition_clear();
            if (on_engine_presets()) {
                ep_enter();
            } else if (tab == SPIC_PRE) {
                pr_enter();
            }
        } else if (menu_row == ROW_SMF) {
            smf_init();
            smf_pick_init();
            state = S_SMF;
        } else if (menu_row == ROW_UTIL) {
            util_enter();
        } else if (menu_row == ROW_GEN) {
            gen_enter();
        } else if (menu_row == ROW_KIT) {
            kitcfg_enter();
        } else if (menu_row == ROW_SKIP) {
            state = S_SKIP;
        } else if (menu_row == ROW_BOUNCE && sb_state() == SB_OFF) {
            bn_clear();
            state = S_BOUNCE;
#ifdef DIAGNOSTIC_DEBUG
        } else if (menu_row == ROW_LAST) {
            state = S_DIAG;
#endif
        }
    }
}

int c_draw(void *self, void *canvas)
{
    enter_n++;
    ensure_init();
    record_stock_screen_ptrs(self);
    fresh_entry_check();
    service();
    draw_n++;
    if (state == S_INFO) {
        return 0;
    }
    clear_oled();
    if (state != S_SYNTH && pads_lit) {
        light_pads(0);
    }
    if (state == S_MENU) {
        draw_menu(canvas);
    } else if (state == S_SYNTH) {
        if (!pads_lit) {
            light_pads(1);
        }
        ui_synth_draw(canvas, tab, sub, launcher_text);
        if (on_engine_presets()) {
            draw_engine_presets(canvas);
        } else if (tab == SPIC_PRE) {
            draw_preset(canvas);
        }
    } else if (state == S_SMF) {
        draw_smf(canvas);
    } else if (state == S_UTIL) {
        draw_util(canvas);
    } else if (state == S_GEN) {
        draw_gen(canvas);
    } else if (state == S_NAME) {
        name_draw(canvas);
    } else if (state == S_ASK) {
        draw_ask(canvas);
#ifdef DIAGNOSTIC_DEBUG
    } else if (state == S_DIAG) {
        draw_diag(canvas);
#endif
    } else if (state == S_KIT) {
        draw_kit(canvas);
    } else if (state == S_KITCFG) {
        draw_kitcfg(canvas);
    } else if (state == S_WAV) {
        draw_wav(canvas);
    } else if (state == S_SLICE) {
        sui_draw(canvas, launcher_text);
    } else if (state == S_CORNER) {
        draw_corner(canvas);
    } else if (state == S_SKIP) {
        draw_skip(canvas);
    } else if (state == S_BOUNCE) {
        draw_bounce(canvas);
    } else if (state == S_SETTINGS) {
        draw_settings(canvas);
    }
    leave_n++;
    return 0;
}

int c_body(void *self, void *canvas)
{
    ensure_init();
    body_n++;
    ORIG_BODY(self, canvas);
    return 0;
}

static int key_event(void *self, void *ev)
{
    const u8 *p;
    u16 kind;
    u32 lo;
    u32 hi;
    u32 bit;
    u32 mask;

    ensure_init();
    p = (const u8 *)ev;
    key_hits++;
    kind = (u16)p[12] | ((u16)p[13] << 8);
    key_kind = kind;
    key_lo = load_u32(p + 4);
    key_hi = load_u32(p + 8);
    lo = load_u32(p + 4);
    hi = load_u32(p + 8);
    if (hi == 0u && (lo & (1u << KEY_FUNC)) != 0u) {
        func_held = kind == 1u;
    }
    if (hi != 0u || lo == 0u || (lo & (lo - 1u)) != 0u) {
        if (kind == 1u && (state == S_ASK || state == S_NAME)) {
            return 0;
        }
        return ORIG_KEY(self, ev);
    }
    bit = 0;
    mask = lo;
    while (mask > 1u) {
        mask >>= 1;
        bit++;
    }
    if (bit == KEY_FUNC) {
        func_held = kind == 1u;
    }
    if (kind != 1u) {
        if (consumed & lo) {
            consumed &= ~lo;
            return 0;
        }
        return ORIG_KEY(self, ev);
    }
    if (bit == KEY_HOME) {
        drop_unsaved_name();
        if (state == S_SYNTH) {
            fx_audition_restore();
        }
        if (ms_render.state == MS_R_OVERWRITE_ASK) {
            ms_overwrite_cancel();
        }
        if (ms_render.state == MS_R_RENDERING) {
            ms_render_abort();
        }
        bn_abort();
        sb_abort();
        func_held = 0;
        name_owner = NAME_OWNER_SYNTH;
        pr_confirm = CONFIRM_NONE;
        rst_state = 0;
        state = S_MENU;
        menu_row = 0;
        return ORIG_KEY(self, ev);
    }
    if (bit == KEY_SELR && state != S_NAME) {
        bit = KEY_OK;
    }
    if (bit == KEY_VPRESS && state != S_NAME) {
        bit = KEY_OK;
    }
    if (bit == KEY_CLR && func_held &&
        (state == S_NAME || state == S_BOUNCE || state == S_SYNTH || state == S_SKIP)) {
        bit = KEY_DELETE;
    }
    /* left soft key: one screen back (from the menu, stock back leaves Chicken OS) */
    if (bit == KEY_SELL) {
        bit = state == S_NAME ? KEY_CANCEL : KEY_CLR;
    }
    if (state == S_MENU) {
        if (bit == KEY_CLR) {
            if (ms_render.kit && ms_render.state == MS_R_RENDERING) {
                ms_render_abort();
                consumed |= lo;
                return 0;
            }
            return ORIG_KEY(self, ev);
        }
        consumed |= lo;
        menu_key(bit);
        return 0;
    }
    if (state == S_INFO) {
        if (bit == KEY_CLR) {
            consumed |= lo;
            state = S_MENU;
            return 0;
        }
        return ORIG_KEY(self, ev);
    }
    consumed |= lo;
    if (state == S_SYNTH) {
        ui_synth_screen_key(bit);
        return 0;
    }
    if (state == S_SMF) {
        smf_key(bit);
        return 0;
    }
    if (state == S_GEN) {
        gen_key(bit);
        return 0;
    }
    if (state == S_UTIL) {
        util_key(bit);
        return 0;
    }
    if (state == S_KIT) {
        if (bit == KEY_CLR) {
            if (ms_render.state == MS_R_RENDERING) {
                ms_render_abort();
            }
            state = S_MENU;
        } else if (bit == KEY_OK && ms_render.state == MS_R_ERROR) {
            state = S_KITCFG;
        }
        return 0;
    }
    if (state == S_KITCFG) {
        kitcfg_key(bit);
        return 0;
    }
#ifdef DIAGNOSTIC_DEBUG
    if (state == S_DIAG) {
        if (bit == KEY_CLR) {
            state = S_MENU;
        }
        return 0;
    }
#endif
    if (state == S_WAV) {
        wav_key(bit);
        return 0;
    }
    if (state == S_SLICE) {
        slice_key(bit);
        return 0;
    }
    if (state == S_CORNER) {
        ct_key(bit);
        return 0;
    }
    if (state == S_BOUNCE) {
        bounce_key(bit);
        return 0;
    }
    if (state == S_SKIP) {
        skip_key(bit);
        return 0;
    }
    if (state == S_SETTINGS) {
        settings_key(bit);
        return 0;
    }
    if (state == S_NAME) {
        name_key(bit);
        return 0;
    }
    ask_key(bit);
    return 0;
}

/* Stock closes the page on the left soft key unless the handler returns 1. */
int c_key(void *self, void *ev)
{
    const u8 *p = (const u8 *)ev;
    int rc = key_event(self, ev);

    if (p[12] == 1u && p[13] == 0u && load_u32(p + 8) == 0u &&
        load_u32(p + 4) == (1u << KEY_SELL) && (consumed & (1u << KEY_SELL))) {
        return 1;
    }
    return rc;
}

int c_knob(void *self, int encoder, int delta)
{
    (void)self;
    ensure_init();
#ifdef DIAGNOSTIC_DEBUG
    enc_last = encoder;
    enc_d = delta;
#endif
    if (state == S_NAME && delta != 0) {
        name_knob(encoder, delta);
        return 0;
    }
    if (state == S_SLICE && delta != 0) {
        sui_knob(encoder, delta, func_held);
        return 0;
    }
    if (state == S_GEN && encoder == ENC_VALUE && delta != 0) {
        gen_value(delta);
        return 0;
    }
    if (state == S_SETTINGS && encoder == ENC_VALUE && delta != 0) {
        settings_value_turn(delta);
        return 0;
    }
    if (encoder == ENC_VALUE && delta != 0) {
        ui_synth_value_turn(delta);
        return 0;
    }
    if (state != S_SYNTH || encoder < 0 || encoder > 3 || delta == 0) {
        return 0;
    }
    ui_synth_knob(tab, sub, (u8)encoder, delta);
    return 0;
}

int c_pad(void *self, int b4, int a6)
{
    int idx = -1;
    int vel = 0;

    (void)self;
    ensure_init();
    if (state == S_SYNTH) {
        fx_audition_install();
    }
    pad_hits++;
    pad_b4 = (u32)b4;
    pad_a6 = (u32)a6;
    if (pad_b4 >= OS_RAM_BASE) {
        u32 *msg = (u32 *)pad_b4;
        u32 i;

        if (pad_hits == 1u) {
            for (i = 0; i < 8u; i++) {
                pad_msg[i] = msg[i];
            }
        }
        if (msg[1] < MS_PAD_COUNT && msg[2] <= 127u) {
            idx = (int)msg[1];
            vel = (int)msg[2];
        }
    }
    if (idx >= 0 && vel == 0) {
        ms_note_off((u8)MS_PAD_NOTES[idx]);
    }
    if (idx < 0 || state != S_SYNTH) {
        return 0;
    }
    pad_note = MS_PAD_NOTES[idx];
    PAD_RGB_SET(idx, PAD_RGB_TURN_OFF, vel == 0 ? PAD_RGB_TURN_OFF : PAD_RGB_HIT,
                vel == 0 ? PAD_RGB_TURN_ON : PAD_RGB_TURN_OFF);
    if (vel == 0) {
        ms_note_off((u8)pad_note);
    } else {
        if (vel < 0) {
            vel = -vel;
        }
        if (vel > 127) {
            vel = 100;
        }
        ms_note_on((u8)pad_note, (u8)vel);
    }
    return 0;
}