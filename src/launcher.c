/* EXTRA launcher for SmplTrek 3.2.174.
 * AppSystemInfo becomes a two-item menu (Information, Synth). Information
 * is the stock system-info page. Synth is the macro engine in
 * macro_synth.c. Hooks: slot 15 draw, slot 14 body, slot 4 keys,
 * slot 7 encoders, slot 8 pads. Stock key/body/title run only when this
 * file calls them. */
#include <stdint.h>

#include "fx_audition.h"
extern unsigned fx_audition_installed, fx_audition_why, fx_audition_active, fx_audition_try, fx_audition_hits;
#include "macro_synth.h"
#include "smf.h"
#include "smf_seq.h"
#include "ui_gfx.h"
#include "ui_icons.h"
#include "ui_style.h"
#include "ui_synth.h"
#include "ui_synth_tab.h"
#include "ui_presets.h"
#include "preset_file.h"
#include "shared.h"
#include "kit_notes.h"
#include "slice_ui.h"
#include "wav_kit.h"
#include "skipback.h"
#include "bounce.h"

typedef void (*pad_rgb_fn)(int pad, int r, int g, int b);
#define PAD_RGB_SET ((pad_rgb_fn)0xC15F3068u)
static u8 pads_lit; /* SYNTH page pad lights painted */
static void light_pads(int on)
{
    int i;
    for (i = 0; i < 15; i++) {
        PAD_RGB_SET(i, 0, 0, on ? 2 : 0);
    }
    pads_lit = (u8)on;
}

typedef struct { int x; int y; } Point;
typedef void (*draw_fn)(void *self, void *canvas);
typedef int (*key_fn)(void *self, void *ev);
typedef void (*cache_fn)(u32 addr, u32 size, u32 type, int wait);
typedef void (*text_fn)(void *canvas, const char *text, const Point *pos,
                        int grey, int mode);

#define ORIG_TITLE ((draw_fn)0xC1666DA0u)
#define ORIG_BODY  ((draw_fn)0xC1666DB4u)
#define ORIG_KEY   ((key_fn)0xC1667100u)
#define DRAW_TEXT  ((text_fn)0xC166F4E0u)
#define CACHE_WBINV ((cache_fn)0xC16ACA00u)

#define KEY_UP 17u
#define KEY_RIGHT 18u
#define KEY_OK 23u
#define KEY_LEFT 24u
#define KEY_DOWN 25u
#define KEY_CLR 30u
#define KEY_SELR 9u
#define KEY_EDIT 28u
#define KEY_FUNC 19u
/* knob push switch bits, per the stock test page map (KNOBS) */
#define KEY_VPRESS 4u
#define KEY_HOME 27u
#define KEY_STOP 29u
#define KEY_ENC_A 1u /* SAVE / insert */
#define KEY_ENC_C 2u /* RENAME */
#define KEY_DELETE 32u /* FUNC+CLR, not a real key bit */
#define KEY_CANCEL 33u /* CLR on an empty name */
#define ENC_VALUE 4

/* Fixed tag (no __DATE__: replay and browser patcher bytes must match). */
#define CHICKEN_BUILD "R34"

enum { S_MENU = 0, S_INFO, S_SYNTH, S_SMF, S_NAME, S_ASK, S_DIAG, S_KIT, S_KITCFG, S_RES9, S_WAV, S_CORNER, S_SKIP, S_SLICE, S_BOUNCE };
/* EXTRA menu rows. The last one shows the build tag; with -DDIAGNOSTIC_DEBUG
 * in CFLAGS it is the DIAG screen instead. */
enum { ROW_SYNTH = 0, ROW_SMF, ROW_KIT, ROW_SKIP, ROW_BOUNCE, ROW_INFO, ROW_LAST, MENU_N };

static u32 magic;
static u32 consumed; /* key bits whose press the launcher swallowed */
static u8 state;
static u8 menu_row;
static u8 tab;
static u8 sub;
static u8 name_owner; /* 0 synth, 1 smf, 2 stk kit, 3 corner name, 4 engine preset */
static u8 pr_name[9], pr_ncur;
static u8 kit_scale, kit_root, kit_oct, kit_row, kit_dirty, kit_chord;
static u8 kit_src; /* SAMPLE NOTE: pitch class of the picked WAV */
static u8 ct_row, ct_amt, ct_dst, ct_undo; /* corner tools; ct_undo: corner + 1 */
static ms_config_t ct_prev;
static uint32_t ct_seed;
static u8 pr_row, pr_confirm; /* PRESETS list: cursor, CONFIRM_* pending */
static u8 ep_row;              /* engine preset page: built-ins, then card slots */
static u8 rst_state;           /* RESET SYNTH row: 1 confirm, 2 done */
static u8 func_held;
enum { CONFIRM_NONE = 0, CONFIRM_SAVE, CONFIRM_DELETE };
#define EP_ROWS (UI_PRESET_COUNT + PF_SLOTS)
static char line[32];
static Point pt;

u32 pad_hits;
u32 pad_b4;
u32 pad_a6;
u32 pad_note;
u32 pad_msg[8];
u32 aud_peak;
u32 key_hits;
u32 key_kind;
u32 key_lo;
u32 key_hi;
u32 body_n;
u32 draw_n;
u32 enter_n;
u32 leave_n;
u32 self_seen;
u32 vt_seen;
u32 child_seen;

static u32 load_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

#define G_CLOCK_TICKS (*(volatile u32 *)0xC16F3EE4u) /* SYS/BIOS ms ticks */
static u32 last_draw_tick;

/* EXTRA keeps no state between visits: a draw gap means the page was left
 * (stock draws ~25 Hz while it is up), so the next visit starts clean. */
static void fresh_entry_check(void)
{
    u32 now = G_CLOCK_TICKS;

    if (now - last_draw_tick > 600u && last_draw_tick != 0u && magic == 0x4D53524Fu) {
        if (ms_render.state == MS_R_RENDERING) {
            ms_render_abort();
        } else if (ms_render.state == MS_R_OVERWRITE_ASK) {
            ms_overwrite_cancel();
        }
        fx_audition_restore();
        bn_abort();
        sb_abort();
        func_held = 0;
        state = S_MENU;
        menu_row = 0;
        tab = 0;
        sub = 0;
    }
    last_draw_tick = now;
}

extern u8 __far_start[], __far_end[]; /* payload.ld */

static void ensure_init(void)
{
    volatile u8 *z;

    if (magic == 0x4D53524Fu) {
        return;
    }
    /* nobody loads .far: on hardware it holds whatever was in SDRAM */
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
    magic = 0x4D53524Fu;
    CACHE_WBINV(0xC3F00000u, 0x20000u, 0x7fffu, 1);
}

static void clear_oled(void)
{
    u32 *p = (u32 *)0xC14B8400u;
    u32 i;
    for (i = 0; i < 2048u; i++) {
        p[i] = 0;
    }
}

static void text(void *canvas, const char *s, int x, int y, int grey)
{
    pt.x = x;
    pt.y = y;
    DRAW_TEXT(canvas, s, &pt, grey, 1);
}

static void launcher_text(void *canvas, const char *s, int x, int y, int grey)
{
    text(canvas, s, x, y, grey);
}

/* every caller builds into line[]; longer text is cut */
static void append(char *d, const char *s)
{
    while (*d) {
        d++;
    }
    while (*s && d < line + sizeof line - 1u) {
        *d++ = *s++;
    }
    *d = 0;
}

#ifdef DIAGNOSTIC_DEBUG
static void hex(char *d, u32 v)
{
    static const char H[] = "0123456789ABCDEF";
    int i;

    for (i = 7; i >= 0; i--) {
        char t[2];

        t[0] = H[(v >> ((u32)i * 4u)) & 0xFu];
        t[1] = 0;
        append(d, t);
    }
}
#endif

static void dec(char *d, u32 v)
{
    char tmp[11];
    int t = 0;
    u32 n = v;

    if (n == 0u) {
        append(d, "0");
        return;
    }
    while (n) {
        tmp[t++] = (char)('0' + (n % 10u));
        n /= 10u;
    }
    while (t > 0) {
        char one[2];

        one[0] = tmp[--t];
        one[1] = 0;
        append(d, one);
    }
}


static u8 up_ch(u8 c);

static void append_n(char *d, const char *s, u32 max)
{
    char one[2];
    u32 i;

    one[1] = 0;
    for (i = 0; i < max && s[i]; i++) {
        one[0] = s[i];
        append(d, one);
    }
}

static void do_action(u8 act)
{
    if (act == ACT_NONE || ms_render.state == MS_R_RENDERING) {
        return;
    } else if (act == ACT_RENDER) {
        name_owner = 0; /* a stale owner would make the ask popup drive the SMF flow */
        ms_render_begin(&ms_cfg);
        if (ms_render.state == MS_R_OVERWRITE_ASK) {
            state = S_ASK;
        }
    }
}

static void draw_menu(void *canvas)
{
    static const struct { u8 icon; const char *name, *d1, *d2; } MENU[MENU_N] = {
        {ICON_SYNTH, "SYNTH",       "vector synth",       "render to WAV"},
        {ICON_MIDI,  "EXPORT SMF",  "track + scene",      "to Pool/SMF .mid"},
        {ICON_SYNTH, "STK KIT",     "synth/WAV to scale", "to Pool/Kit .stk"},
        {ICON_SYNTH, "SKIPBACK",    "keep last 16 s",     "to Pool/Audio .wav"},
        {ICON_SYNTH, "BOUNCE",      "clip or scene",      "to Pool/Audio .wav"},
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
    for (k = 0; k < (MENU_N < 7u ? MENU_N : 7u); k++) { /* up to 7 rows fit */
        int y = 14 + (int)k * 11;

        i = k + (menu_row < 7u ? 0u : menu_row - 6u);
        if (i == menu_row) {
            gfx_fill(2, y + 2, 124, 11, G_INV_BG);
            ui_icon(MENU[i].icon, 6, y + 2, G_INV_FG);
            text(canvas, MENU[i].name, 20, y + 2, G_INV_FG);
            ui_icon(ICON_ARR_R, 116, y + 2, G_INV_FG);
        } else {
            ui_icon(MENU[i].icon, 6, y + 2, G_DIM);
            text(canvas, MENU[i].name, 20, y + 2, G_MID);
        }
    }
    gfx_dots_h(2, 125, 93, G_GRID);
    d2 = MENU[menu_row].d2;
    if (menu_row == ROW_KIT && ms_render.status[0] == 'K') {
        d2 = ms_render.status;
    }
    if (menu_row == ROW_BOUNCE && sb_state() != SB_OFF) {
        d2 = "SKIPBACK IS ON"; /* shared buffer: OK does nothing */
    }
    text(canvas, MENU[menu_row].d1, 4, 93, G_DIM);
    text(canvas, d2, 4, 104, G_DIM);
}

static void reset_synth(void);

static void pr_enter(void)
{
    pf_names_init();
    pf_scan(PF_VECTOR);
    pf_status[0] = 0;
    pr_confirm = 0;
}

/* 8-char name for the editor, '_' padded */
static void edit_name(u8 owner, const u8 *src)
{
    u32 i;
    int end = 0;

    for (i = 0; i < 8u; i++) {
        end |= !src[i];
        pr_name[i] = end ? (u8)'_' : src[i];
    }
    pr_name[8] = 0;
    pr_ncur = 0;
    name_owner = owner;
    state = S_NAME;
}

static void list_row(void *canvas, int y, int sel, int used)
{
    if (sel) {
        gfx_fill(2, y + 2, 124, 10, G_INV_BG);
        text(canvas, line, 8, y + 1, G_INV_FG);
    } else {
        text(canvas, line, 8, y + 1, used ? G_MID : G_DIM);
    }
}

static void slot_label(u32 s)
{
    line[0] = 0;
    dec(line, s + 1u);
    append(line, " ");
    append(line, (pf_used >> s) & 1u
                     ? (pf_slot_name[s][0] ? pf_slot_name[s] : "(NO NAME)") : "----");
}

/* status / confirm line and the key hint under a preset list */
static void preset_foot(void *canvas, int y)
{
    if (pr_confirm) {
        text(canvas, pr_confirm == CONFIRM_SAVE ? "OVERWRITE? OK/CLR" : "DELETE? OK/CLR", 4, y, G_HI);
    } else {
        text(canvas, pf_status, 4, y, G_MID);
    }
    text(canvas, "A:SAVE C:NAME FN+CLR", 4, y + 10, G_DIM);
}

/* PRESET tab: row 0 = RESET SYNTH, rows 1.. = the vector preset slots */
static void draw_preset(void *canvas)
{
    u8 top = (u8)(pr_row < 3u ? 0u : (pr_row > PF_SLOTS - 3u ? PF_SLOTS - 6u : pr_row - 3u));
    u8 i;

    for (i = 0; i < 7u; i++) {
        u8 r = (u8)(top + i);

        if (r == 0u) {
            line[0] = 0;
            append(line, rst_state == 1u ? "RESET? OK AGAIN"
                         : rst_state == 2u ? "RESET DONE" : "RESET SYNTH");
        } else {
            slot_label((u32)(r - 1u));
        }
        list_row(canvas, 14 + (int)i * 10, r == pr_row, r == 0u || (pf_used >> (r - 1u)) & 1);
    }
    preset_foot(canvas, 86); /* same rows as the engine list: clear of the page pips */
}

/* a pending confirm takes the next key: OK = yes, anything else = no.
 * Returns the confirm that was accepted, CONFIRM_NONE if there was none. */
static u8 confirm_key(u32 *bit)
{
    u8 conf = pr_confirm;

    pr_confirm = 0;
    if (conf && *bit == KEY_OK) {
        *bit = 0xFFu;
        return conf;
    }
    if (conf && *bit == KEY_CLR) {
        *bit = 0xFFu;
    }
    return CONFIRM_NONE;
}

static void preset_key(u32 bit, u8 rst)
{
    u8 yes = confirm_key(&bit);
    u8 slot;
    int used;

    if (bit == KEY_UP) {
        pr_row = (u8)(pr_row == 0u ? PF_SLOTS : pr_row - 1u);
    } else if (bit == KEY_DOWN) {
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
        pf_scan(PF_VECTOR); /* refresh names; keeps the status */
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
            edit_name(7, (const u8 *)pf_slot_name[slot]);
        }
    }
}

static int on_engine_presets(void)
{
    return tab == SPIC_VEC && sub == ST_VEC_PRESET_PAGE;
}

/* (re)read the card: pf_used is shared with the vector screen */
static void ep_enter(void)
{
    pf_names_init();
    pf_scan(PF_ENGINE);
    pf_status[0] = 0;
    pr_confirm = 0;
}

static void draw_engine_presets(void *canvas)
{
    u8 top = (u8)(ep_row < 3u ? 0u : (ep_row > EP_ROWS - 4u ? EP_ROWS - 7u : ep_row - 3u));
    u8 i;

    for (i = 0; i < 7u; i++) {
        u8 r = (u8)(top + i);
        int used = 1;

        if (r < UI_PRESET_COUNT) {
            line[0] = 0;
            append(line, "* ");
            append(line, ui_preset_name(r));
        } else {
            slot_label(r - UI_PRESET_COUNT);
            used = (pf_used >> (r - UI_PRESET_COUNT)) & 1;
        }
        list_row(canvas, 14 + (int)i * 10, r == ep_row, used);
    }
    preset_foot(canvas, 86);
}

static void ep_key(u32 bit)
{
    u8 yes = confirm_key(&bit);
    u8 factory;
    u8 slot;
    int used;

    if (bit == KEY_UP) {
        if (ep_row > 0u) {
            ep_row--;
        } else {
            sub = ST_VEC_PRESET_PAGE - 1u;
        }
        return;
    }
    if (bit == KEY_DOWN) {
        if (ep_row + 1u < EP_ROWS) {
            ep_row++;
        } else {
            sub = ST_VEC_PRESET_PAGE - 1u;
        }
        return;
    }
    factory = ep_row < UI_PRESET_COUNT;
    slot = factory ? 0u : (u8)(ep_row - UI_PRESET_COUNT);
    used = !factory && ((pf_used >> slot) & 1);
    if (yes == CONFIRM_SAVE || (bit == KEY_ENC_A && !used)) {
        if (factory) {
            (void)pf_save_first_free(PF_ENGINE); /* built-ins are never written */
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
            edit_name(4, (const u8 *)pf_slot_name[slot]);
        }
    }
}

static void reset_synth(void)
{
    ms_config_defaults(&ms_cfg);
    ui_synth_init(); /* reseeds the 8 slots and the corner map */
    pf_names_reset();
    tab = 0;
    sub = 0;
    ep_row = 0;
}

static void start_kit(void);
static void draw_kitcfg(void *canvas);
static void draw_wav(void *canvas);
static u8 kit_slice; /* STK KIT from WAV: PADS: SLICE */
static void draw_corner(void *canvas);

static void draw_kit(void *canvas)
{
    u32 pad = ms_render.kit_pad;
    u32 w;

    ui_chrome(canvas, launcher_text, "STK KIT", "CLR:BACK");
    line[0] = 0;
    append(line, (const char *)ms_render.name_base);
    append(line, ".stk");
    text(canvas, line, 4, 20, G_HI);
    text(canvas, "to Pool/Kit", 4, 34, G_DIM);
    gfx_rect(4, 52, 120, 12, G_FRAME);
    if (ms_render.state == MS_R_RENDERING) {
        w = (pad * 116u) / 15u;
        gfx_fill(6, 54, (int)w, 8, G_INV_BG);
        line[0] = 0;
        append(line, "PAD ");
        dec(line, pad + 1u);
        append(line, "/15");
        text(canvas, line, 4, 72, G_MID);
        text(canvas, "CLR:STOP", 4, 92, G_DIM);
    } else if (ms_render.status[0] == 'K' && ms_render.status[4] == 'D') {
        gfx_fill(6, 54, 116, 8, G_INV_BG);
        text(canvas, "DONE - 15 PADS", 4, 72, G_HI);
        text(canvas, "load in drum kit pool", 4, 92, G_DIM);
    } else {
        text(canvas, ms_render.status, 4, 72, G_MID);
    }
}

#ifdef DIAGNOSTIC_DEBUG
static int enc_last = -1, enc_d;

static void draw_diag(void *canvas)
{
    static const char H[] = "0123456789ABCDEF";
    int y;
    int i;

    ui_chrome(canvas, launcher_text, "DIAG", "CLR:BACK");
    y = 16;
    line[0] = 0;
    append(line, "PAD H");
    {
        u32 v = pad_hits & 0xFFFFu;
        for (i = 3; i >= 0; i--) {
            char t[2];

            t[0] = H[(v >> ((u32)i * 4u)) & 0xFu];
            t[1] = 0;
            append(line, t);
        }
    }
    text(canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    append(line, "B4 ");
    hex(line, pad_b4);
    text(canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    append(line, "A6 ");
    hex(line, pad_a6);
    text(canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    append(line, "ENC ");
    dec(line, (u32)(enc_last + 1));
    append(line, enc_d < 0 ? " -" : " +");
    text(canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    append(line, "FX I");
    dec(line, fx_audition_installed);
    append(line, " W");
    dec(line, fx_audition_why);
    append(line, " A");
    dec(line, fx_audition_active);
    append(line, " T");
    dec(line, fx_audition_try);
    text(canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    append(line, "FXHIT ");
    dec(line, fx_audition_hits);
    text(canvas, line, 4, y, G_MID);
    y += 10;
    line[0] = 0;
    append(line, "ST");
    dec(line, state);
    append(line, " K");
    dec(line, key_hits);
    text(canvas, line, 4, y, G_MID);
    y += 10;
    text(canvas, "CHICKEN-OS " CHICKEN_BUILD, 4, y, G_DIM);
}

#endif

static void draw_smf(void *canvas)
{
    u32 i;
    u32 vis = 0;
    u8 inv;
    u8 icon;
    const char *st;

    ui_chrome(canvas, launcher_text, "EXPORT SMF", "OK NAME");
    if (smf_src_kind != 0xFFu) {
        text(canvas, "PROJECT SEQUENCE", 4, 18, G_DIM);
        line[0] = 0;
        append(line, seq_track_name(smf_src_kind));
        append(line, seq_track_inst(smf_src_kind) ? " INST S" : " DRUM S");
        dec(line, smf_src_seq + 1u);
        text(canvas, line, 4, 32, G_HI);
        line[0] = 0;
        append(line, "NOTES ");
        dec(line, smf_src_notes);
        text(canvas, line, 4, 46, G_MID);
        text(canvas, "UP/DN SCENE  L/R TRK", 4, 60, G_DIM);
    } else {
        text(canvas, "NO TRACKS FOUND", 4, 32, G_HI);
        text(canvas, "OPEN A PROJECT", 4, 46, G_DIM);
        return;
    }
    (void)vis;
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
        text(canvas, smf_status, 20, 78, G_MID);
    }
    line[0] = 0;
    for (i = 0; i < 8u; i++) {
        char one[2];

        one[0] = (char)smf_name_base[i];
        one[1] = 0;
        append(line, one);
    }
    append(line, ".mid");
    for (i = 0; line[i]; i++) {
        if (i >= 20u) {
            line[20] = 0;
            break;
        }
    }
    text(canvas, line, 4, 96, G_DIM);
    line[0] = 0;
    append(line, seq_track_name(smf_src_kind));
    append(line, seq_track_inst(smf_src_kind) ? " INST S" : " DRUM S");
    dec(line, smf_src_seq + 1u);
    append(line, " N");
    dec(line, smf_src_notes);
    text(canvas, line, 4, 87, G_MID);
}

static const char *const NAME_ROWS[5] = {"ABCDEFGH", "IJKLMNOPQ", "RSTUVWXYZ", "0123456789", "$_#-"};
static u8 name_row, name_lower;

static u8 *nbuf(void) { return name_owner >= 3u ? pr_name : name_owner == 1u ? smf_name_base : ms_render.name_base; }
static u8 *ncur(void) { return name_owner >= 3u ? &pr_ncur : name_owner == 1u ? &smf_name_cursor : &ms_render.name_cursor; }

static u8 up_ch(u8 c) { return (c >= 'a' && c <= 'z') ? (u8)(c - 32) : c; }

static void name_move(int d)
{
    u8 *c = ncur();

    if (d > 0 && *c < 7u) {
        (*c)++;
    } else if (d < 0 && *c > 0u) {
        (*c)--;
    }
}

/* value knob: step within the current row; a char outside the row starts
 * at the row's middle char. The row only changes with knob B. */
static void name_step(int d)
{
    u8 *b = nbuf() + *ncur();
    const char *row = NAME_ROWS[name_row];
    u32 len = 0, idx = 0, k;
    u8 c = up_ch(*b);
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
    u8 *b = nbuf() + *ncur();

    name_lower ^= 1u;
    if (name_lower && *b >= 'A' && *b <= 'Z') {
        *b = (u8)(*b + 32);
    } else if (!name_lower && *b >= 'a' && *b <= 'z') {
        *b = (u8)(*b - 32);
    }
}

static void name_ins(void)
{
    u8 *b = nbuf();
    u8 c = *ncur();
    u32 i;

    for (i = 7u; i > (u32)c; i--) {
        b[i] = b[i - 1u];
    }
    b[c] = '_';
}

static void name_del(void)
{
    u8 *b = nbuf();
    u8 c = *ncur();
    u32 i;

    for (i = (u32)c; i < 7u; i++) {
        b[i] = b[i + 1u];
    }
    b[7] = '_';
}

static int name_empty(void)
{
    u32 i;

    for (i = 0; i < 8u; i++) {
        if (nbuf()[i] != '_') {
            return 0;
        }
    }
    return 1;
}

/* CLR: delete at the cursor; on a blank, step left and delete */
static void name_backspace(void)
{
    u8 *c = ncur();

    if (nbuf()[*c] == '_' && *c > 0u) {
        (*c)--;
    }
    name_del();
}

static void name_clr(void)
{
    u8 *b = nbuf();
    u32 i;

    for (i = 0; i < 8u; i++) {
        b[i] = '_';
    }
    *ncur() = 0;
}

static u8 name_char(u32 i)
{
    if (name_owner >= 3u) {
        return pr_name[i];
    }
    if (name_owner == 1u) {
        return smf_name_base[i];
    }
    return ms_render.name_base[i];
}

static u8 name_cursor(void)
{
    if (name_owner >= 3u) {
        return pr_ncur;
    }
    if (name_owner == 1u) {
        return smf_name_cursor;
    }
    return ms_render.name_cursor;
}

static void draw_name(void *canvas)
{
    u32 i;
    u8 cur;
    u8 ch;

    ui_chrome(canvas, launcher_text, "NAME", name_owner == 1u ? "OK EXPORT" : name_owner == 5u ? "OK SAVE" : name_owner == 6u ? "OK BOUNCE" : (name_owner >= 2u ? "OK DONE" : "OK RENDER"));
    cur = name_cursor();
    for (i = 0; i < 8u; i++) {
        int x = 8 + (int)i * 14;
        int y = 34;

        ch = name_char(i);
        line[0] = (char)(ch == '_' ? ' ' : ch);
        line[1] = 0;
        if (i == (u32)cur) {
            gfx_fill(x, y, 12, 14, G_INV_BG);
            text(canvas, line, x + 3, y + 2, G_INV_FG);
        } else {
            gfx_rect(x, y, 12, 14, G_FRAME);
            text(canvas, line, x + 3, y + 2, G_HI);
        }
    }
    if (name_owner < 3u || name_owner >= 5u) {
        text(canvas, name_owner == 1u ? ".mid" : (name_owner == 2u ? ".stk" : ".wav"), 8 + 8 * 14 - 18, 52, G_DIM);
    }
    text(canvas, "A:INS CLR:DEL", 4, 64, G_DIM);
    text(canvas, "A:CUR B:ROW V:CHAR", 4, 76, G_DIM);
    ui_text_c(launcher_text, canvas, NAME_ROWS[name_row], 0, 128, 92, G_MID);
    text(canvas, name_lower ? "abc" : "ABC", 4, 104, G_DIM);
}

static void draw_ask(void *canvas)
{
    const char *file;

    ui_chrome(canvas, launcher_text, "OVERWRITE?", "OK YES");
    gfx_fill(8, 30, 112, 56, G_BG);
    gfx_rect(8, 30, 112, 56, G_HI);
    gfx_rect(9, 31, 110, 54, G_FRAME);
    ui_icon(ICON_WARN, 14, 36, G_HI);
    text(canvas, "OVERWRITE?", 26, 34, G_HI);
    if (name_owner == 1u) {
        line[0] = 0;
        append(line, (const char *)smf_name_base);
        append(line, ".mid");
        file = line;
    } else {
        file = ms_render.filename;
        if (ms_render.kit) {
            line[0] = 0;
            append(line, (const char *)ms_render.name_base);
            append(line, ".stk");
            file = line;
        }
    }
    ui_text_c(launcher_text, canvas, file, 8, 112, 48, G_MID);
    text(canvas, "CLR", 16, 66, G_DIM);
    text(canvas, "KEEP", 40, 66, G_MID);
    gfx_fill(70, 66, 46, 11, G_INV_BG);
    text(canvas, "OK:REPL", 71, 66, G_INV_FG);
}

static void draw_skip(void *canvas)
{
    u32 st = sb_state();

    ui_chrome(canvas, launcher_text, "SKIPBACK",
              st == SB_OFF ? "OK:START" : st == SB_REC ? "OK:HOLD" : st == SB_HELD ? "OK:NAME" : "SAVING");
    text(canvas, st == SB_OFF ? "OFF" : st == SB_REC ? "RECORDING" : st == SB_HELD ? "HELD" : "WRITING WAV", 4, 18, G_HI);
    gfx_rect(4, 34, 120, 12, G_FRAME);
    gfx_fill(6, 36, (int)(st == SB_SAVING ? sb_percent() * 116u / 100u
                          : st == SB_OFF ? 0u : sb_filled() / (SB_FRAMES / 116u)), 8, G_INV_BG);
    line[0] = 0;
    dec(line, st == SB_OFF ? 0u : sb_filled() / SB_RATE);
    append(line, " / ");
    dec(line, SB_SECS);
    append(line, " s");
    text(canvas, line, 4, 52, G_MID);
    text(canvas, sb_status(), 4, 66, G_HI);
    line[0] = 0;
    append(line, "BLOCKS ");
    dec(line, sb_blocks());
    text(canvas, line, 4, 80, G_DIM);
    if (st != SB_SAVING) { /* CLR keys are ignored while the WAV is written */
        text(canvas, st == SB_OFF ? "records all output" : st == SB_HELD ? "FUNC+CLR:DISCARD" : "FUNC+CLR:STOP", 4, 93, G_DIM);
        text(canvas, "CLR:BACK", 4, 104, G_DIM);
    }
}

static void skip_key(u32 bit)
{
    if (bit == KEY_OK) {
        if (sb_state() == SB_OFF) {
            sb_start();
        } else if (sb_state() != SB_SAVING) {
            u8 name[9];

            sb_hold();
            {
                u32 k;

                for (k = 0; k < 8u; k++) {
                    name[k] = k < 3u ? (u8)"SKP"[k] : (u8)'_';
                }
                name[8] = 0;
            }
            edit_name(5u, name);
        }
    } else if (sb_state() == SB_SAVING) {
        return;
    } else if (bit == KEY_DELETE) {
        sb_stop();
    } else if (bit == KEY_CLR) {
        sb_abort();
        state = S_MENU;
    }
}

static u8 bn_row __attribute__((section(".data"))); /* MODE, LEN, TAILS */

static void bounce_row(void *canvas, u32 row, const char *s)
{
    int y = 30 + 11 * (int)row;

    if (row == bn_row) {
        text(canvas, ">", 4, y, G_HI);
    }
    text(canvas, s, 14, y, row == bn_row ? G_HI : G_MID);
}

static void draw_bounce(void *canvas)
{
    unsigned st = bn_state();
    unsigned t = bn_frames() / (SB_RATE / 10u);

    ui_chrome(canvas, launcher_text, "BOUNCE",
              st == BN_REC ? "RECORDING" : st == BN_SAVE ? "SAVING" : "OK:NAME");
    line[0] = 0;
    append(line, "SCENE ");
    dec(line, bn_scene() + 1u);
    if (bn_clip) {
        append(line, "  TRACK ");
        dec(line, bn_track() + 1u);
    }
    text(canvas, line, 4, 18, G_HI);
    bounce_row(canvas, 0, bn_clip ? "MODE  CLIP" : "MODE  SCENE");
    bounce_row(canvas, 1, bn_clip && bn_len_clip ? "LEN   CLIP" : "LEN   SCENE");
    bounce_row(canvas, 2, bn_tails ? "TAILS ON" : "TAILS OFF");
    line[0] = 0;
    dec(line, t / 10u);
    append(line, ".");
    dec(line, t % 10u);
    append(line, " s");
    text(canvas, line, 4, 64, G_MID);
    gfx_rect(4, 76, 120, 12, G_FRAME);
    gfx_fill(6, 78, (int)(bn_percent() * 116u / 100u), 8, G_INV_BG);
    text(canvas, bn_status(), 4, 91, G_HI);
    text(canvas, st != BN_IDLE ? "CLR:STOP" : "CLR:BACK", 4, 104, G_DIM);
}

static void bounce_key(u32 bit)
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
        bn_row = (u8)((bn_row + (bit == KEY_UP ? 2u : 1u)) % 3u);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        if (bn_row != 1u || bn_clip) { /* a whole scene has only one length */
            unsigned char *v = bn_row == 0u ? &bn_clip : bn_row == 1u ? &bn_len_clip : &bn_tails;

            *v ^= 1u;
        }
        bn_clear();
    } else if (bit == KEY_OK && bn_check()) {
        u8 name[9];

        bn_default_name(name);
        edit_name(6u, name);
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

static void remember(void *self)
{
    self_seen = (u32)self;
    if (self_seen >= 0xC0000000u) {
        vt_seen = *(u32 *)self;
        child_seen = *(u32 *)((u8 *)self + 8);
    }
}

int c_draw(void *self, void *canvas)
{
    enter_n++;
    ensure_init();
    remember(self);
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
    } else if (state == S_NAME) {
        draw_name(canvas);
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

static const char *const KIT_SC_NAME[37] = {
    "CHROMATIC","MAJOR","MINOR","HARM MINOR","MELOD MINOR","DORIAN","PHRYGIAN",
    "LYDIAN","MIXOLYDIAN","LOCRIAN","SUPER LOC","MAJOR BLUES","MINOR BLUES",
    "DIMINISHED","COM DIM","MAJOR PENT","MINOR PENT","RAGA1","RAGA2","RAGA3",
    "ARABIC","SPANISH","GYPSY","MINOR GYPSY","EGYPTIAN","HAWAIIAN","PELOG",
    "HIRAJOSHI","IN-SEN","IWATO","KUMOI","MIYAKO","RYUKYU","CHINESE",
    "WHOLE TONE","WHOLE HALF","5TH INTERVAL"};
static const char KIT_ROOT[12][3] = {"C","CS","D","DS","E","F","FS","G","GS","A","AS","B"}; /* file-name safe */
static const char KIT_ROOT_SHOW[12][3] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

/* name = scale(1: 0-9,A-Z,_ = index) + root(1-2) + oct(1) + hash letters */
static void kit_name_auto(void)
{
    char n[9], h[6];
    u32 i = 0, k = 0;

    n[i++] = kit_scale < 10u ? (char)('0' + kit_scale)
           : kit_scale < 36u ? (char)('A' + kit_scale - 10u) : '_';
    for (k = 0; KIT_ROOT[kit_root][k]; k++) {
        n[i++] = KIT_ROOT[kit_root][k];
    }
    n[i++] = (char)('0' + kit_oct);
    if (ms_wav.on) {
        const char *w = wk_picked();

        for (k = 0; i < 8u && w[k] && w[k] != '.'; k++) {
            u8 c = up_ch((u8)w[k]);

            n[i++] = (char)((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_');
        }
        while (i < 8u) {
            n[i++] = '_';
        }
    } else {
        ms_param_hash4(h);
        h[4] = (char)('A' + ((u32)(h[0] - 'A') * 7u + (u32)(h[3] - 'A')) % 26u); /* 5th letter */
        for (k = 0; i < 8u; k++) {
            n[i++] = h[k];
        }
    }
    if (kit_chord) {
        n[7] = '-';
    }
    n[8] = 0;
    ms_name_set(n);
}

static void kitcfg_enter(void)
{
    u32 sc = *(volatile u8 *)SCALE_ADDR;

    kit_scale = (u8)(sc > 36u ? 1u : sc);
    kit_root = (u8)(ms_cfg.rnd_pitch % 12u);
    kit_oct = (u8)(ms_cfg.rnd_pitch / 12u);
    if (kit_oct > 0u) {
        kit_oct--;
    }
    if (kit_oct > 8u) {
        kit_oct = 8u;
    }
    kit_row = 0;
    kit_src = 0;
    kit_dirty = 0;
    kit_slice = 0;
    kit_chord = 0;
    ms_wav.on = 0;
    kit_name_auto();
    state = S_KITCFG;
}

/* PADS row: synth NOTES/CHORDS; WAV PITCH/CHORDS/SLICE */
static void pads_turn(int d)
{
    u32 m;

    if (!ms_wav.on) {
        kit_chord ^= 1u;
        return;
    }
    m = (u32)((kit_slice ? 2 : kit_chord) + 3 + d) % 3u;
    kit_slice = (u8)(m == 2u);
    kit_chord = (u8)(m == 1u);
}

static void draw_kitcfg(void *canvas)
{
    u32 i;
    u32 rows = ms_wav.on ? 9u : 8u;

    ui_chrome(canvas, launcher_text, "STK KIT", "OK:NEXT");
    for (i = 0; i < rows; i++) {
        int y = 13 + (int)i * 10;
        int sel = i == kit_row;
        const char *label = "";

        if (sel) {
            gfx_fill(2, y, 124, 10, G_INV_BG);
        }
        line[0] = 0;
        if (i == 0u) {
            label = "SCALE";
            append(line, KIT_SC_NAME[kit_scale]);
        } else if (i == 1u) {
            label = "ROOT";
            append(line, KIT_ROOT_SHOW[kit_root]);
        } else if (i == 2u) {
            label = "OCTAVE";
            dec(line, kit_oct);
        } else if (i == 3u) {
            label = "FILE";
            append(line, (const char *)ms_render.name_base);
            append(line, ".stk");
        } else if (i == 4u) { /* the action row is a button, not a setting */
            if (!sel) {
                gfx_rect(2, y, 124, 10, G_FRAME);
            }
            text(canvas, "BUILD KIT", 37, y, sel ? G_INV_FG : G_HI);
            continue;
        } else if (i == 5u) {
            label = ms_wav.on ? "WAV" : "FROM";
            if (ms_wav.on) {
                append_n(line, wk_picked(), 12u);
            } else {
                append(line, "SYNTH");
            }
        } else if (i == 6u) {
            label = "PADS";
            append(line, ms_wav.on && kit_slice ? "SLICE"
                                  : kit_chord ? "CHORDS"
                                  : ms_wav.on ? "PITCH" : "NOTES");
        } else if (i == 7u) {
            label = "CHOKE";
            append(line, ms_kit_choke ? "ON (MONO)" : "OFF");
        } else {
            label = "SAMPLE";
            append(line, KIT_ROOT_SHOW[kit_src]);
        }
        text(canvas, label, 6, y, sel ? G_INV_FG : G_DIM);
        text(canvas, line, 50, y, sel ? G_INV_FG : G_HI);
    }
    text(canvas, kit_row == 5u ? "OK:PICK WAV L/R:SYNTH"
                 : kit_row == 8u ? "NOTE OF THE WAV"
                 : ms_wav.on ? (kit_slice ? "BUILD: PICK SLICES"
                              : kit_chord ? "WAV = CHORD ROOT" : "WAV = PAD 1 PITCH")
                 : "L/R:CHANGE", 4, 105, G_DIM);
}

static void draw_wav(void *canvas)
{
    u32 n = wk_count(), cur = wk_cursor(), i;
    u32 first = cur >= WK_ROWS ? cur - (WK_ROWS - 1u) : 0u;

    ui_chrome(canvas, launcher_text, "PICK WAV", "OK:OPEN");
    for (i = 0; i < WK_ROWS && first + i < n; i++) {
        int y = 14 + (int)i * 12;

        if (first + i == cur) {
            gfx_fill(2, y + 2, 124, 11, G_INV_BG);
        }
        line[0] = 0;
        append_n(line, wk_name(first + i), 20u);
        text(canvas, line, 5, y + 2, first + i == cur ? G_INV_FG : G_HI);
    }
    if (!n) {
        text(canvas, "NO WAV FILES HERE", 5, 30, G_MID);
    }
    text(canvas, wk_status()[0] ? wk_status() : "48K 16BIT MONO/ST", 4, 90, wk_status()[0] ? G_HI : G_DIM);
    text(canvas, "CLR:BACK", 4, 101, G_DIM);
}

static void slice_key(u32 bit);

static void wav_key(u32 bit)
{
    if (bit == KEY_UP) {
        wk_move(-1);
    } else if (bit == KEY_DOWN) {
        wk_move(1);
    } else if (bit == KEY_OK) {
        if (wk_select()) {
            sui_reset();
            if (!kit_dirty) {
                kit_name_auto();
            }
            kit_row = 4; /* BUILD KIT */
            state = S_KITCFG;
        }
    } else if (bit == KEY_CLR) {
        if (!wk_back()) {
            if (!kit_dirty) {
                kit_name_auto(); /* a rejected pick dropped the old source */
            }
            state = S_KITCFG;
        }
    }
}

static void kitcfg_key(u32 bit)
{
    u8 last = ms_wav.on ? 8u : 7u;

    if (bit == KEY_UP) {
        kit_row = (u8)(kit_row == 0u ? last : kit_row - 1u);
    } else if (bit == KEY_DOWN) {
        kit_row = (u8)(kit_row >= last ? 0u : kit_row + 1u);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        int d = bit == KEY_RIGHT ? 1 : -1;

        if (kit_row == 0u) {
            kit_scale = (u8)((kit_scale + 37 + d) % 37);
        } else if (kit_row == 1u) {
            kit_root = (u8)((kit_root + 12 + d) % 12);
        } else if (kit_row == 2u) {
            kit_oct = (u8)((kit_oct + 9 + d) % 9);
        } else if (kit_row == 5u) {
            ms_wav.on = 0;
        } else if (kit_row == 6u) {
            pads_turn(d);
        } else if (kit_row == 7u) {
            ms_kit_choke ^= 1u;
        } else if (kit_row == 8u) {
            kit_src = (u8)((kit_src + 12 + d) % 12);
        }
        if ((kit_row < 3u || kit_row == 5u || kit_row == 6u) && !kit_dirty) {
            kit_name_auto();
        }
    } else if (bit == KEY_OK) {
        if (kit_row == 3u) {
            name_owner = 2;
            state = S_NAME;
        } else if (kit_row == 4u) {
            if (ms_wav.on && kit_slice) {
                sui_open();
                state = S_SLICE;
            } else {
                ms_wav.slices = 0;
                start_kit();
            }
        } else if (kit_row == 5u) {
            wk_open();
            state = S_WAV;
        } else if (kit_row == 6u) {
            pads_turn(1);
            if (!kit_dirty) {
                kit_name_auto();
            }
        } else if (kit_row == 7u) {
            ms_kit_choke ^= 1u;
        } else if (kit_row < 8u) {
            kit_row++;
        }
    } else if (bit == KEY_CLR) {
        state = S_MENU;
    }
}

static void slice_key(u32 bit)
{
    if (bit == KEY_UP) {
        sui_key(SUI_UP);
    } else if (bit == KEY_DOWN) {
        sui_key(SUI_DOWN);
    } else if (bit == KEY_LEFT) {
        sui_key(SUI_LEFT);
    } else if (bit == KEY_RIGHT) {
        sui_key(SUI_RIGHT);
    } else if (bit == KEY_OK) {
        sui_commit();
        start_kit();
    } else if (bit == KEY_CLR) {
        state = S_KITCFG;
    }
}

/* STK KIT: 15 pads from the chosen scale + start octave (chosen root), each the current synth patch. No divisions. */
static void start_kit(void)
{
    u8 notes[45];
    u8 iv[12];
    u32 p, k, len;
    u32 root = (u32)kit_root + 12u * ((u32)kit_oct + 1u);

    len = kit_intervals(STOCK_SCALES[kit_scale], iv);
    for (k = 0; k < 3u; k++) {
        for (p = 0; p < 15u; p++) {
            u32 deg = p + 2u * k; /* triad: every other scale step */
            u32 n = root + iv[deg % len] + 12u * (deg / len);

            notes[k * 15u + p] = (u8)(n > 127u ? 127u : n);
        }
    }
    if (ms_wav.on && ms_wav.slices) { /* slices play at original pitch: notes only label pads */
        for (p = 0; p < 15u; p++) {
            notes[p] = (u8)(60u + p);
        }
    }
    ms_kit_shift = 0;
    if (ms_wav.on && !ms_wav.slices) {
        ms_kit_shift = kit_sample_shift(kit_root, kit_src);
    }
    name_owner = 0; /* stale SMF owner made the ask popup drive the SMF flow */
    ms_kit_begin(notes, kit_chord && !(ms_wav.on && ms_wav.slices) ? 3u : 1u);
    state = ms_render.state == MS_R_OVERWRITE_ASK ? S_ASK : S_KIT;
}

static void menu_key(u32 bit)
{
    if (bit == KEY_UP) {
        menu_row = (u8)(menu_row == 0u ? MENU_N - 1u : menu_row - 1u);
    } else if (bit == KEY_DOWN) {
        menu_row = (u8)(menu_row == MENU_N - 1u ? 0u : menu_row + 1u);
    } else if (bit == KEY_OK) {
        if (menu_row == ROW_INFO) {
            state = S_INFO;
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

static void smf_key(u32 bit)
{
    if (bit == KEY_OK && smf_src_kind < SEQ_KINDS) {
        name_owner = 1;
        smf_name_default();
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

/* Corner tools (FUNC on the VECTOR tab): act on the corner being edited. */
static void ct_enter(void)
{
    ct_row = 0;
    if (ct_amt == 0u) {
        ct_amt = 32;
    }
    ct_dst = (u8)((ms_vec_edit + 1u) & 3u);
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

static void ct_key(u32 bit)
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
        edit_name(3, pf_corner_name[ms_vec_edit & 3u]);
    } else if (bit == KEY_OK) {
        ct_run();
    } else if (bit == KEY_CLR || bit == KEY_EDIT) {
        state = S_SYNTH;
    }
}

static void draw_corner(void *canvas)
{
    u32 i;
    char c[2] = {0, 0};

    line[0] = 0;
    append(line, "CORNER ");
    c[0] = (char)('A' + (ms_vec_edit & 3u));
    append(line, c);
    ui_chrome(canvas, launcher_text, line, "OK:DO");
    for (i = 0; i < 5u; i++) {
        int y = 16 + (int)i * 12;

        if (i == ct_row) {
            gfx_fill(2, y + 2, 124, 11, G_INV_BG);
        }
        line[0] = 0;
        append(line, i == 0u ? "MUTATE  AMT " : i == 1u ? "UNDO" : i == 2u ? "COPY TO "
                     : i == 3u ? "INIT VOICE" : "RENAME");
        if (i == 0u) {
            dec(line, ct_amt);
        } else if (i == 2u) {
            c[0] = (char)('A' + ct_dst);
            append(line, c);
        }
        text(canvas, line, 6, y + 2, i == ct_row ? G_INV_FG : G_HI);
    }
    text(canvas, pf_status, 4, 80, G_MID);
    text(canvas, "L/R:SET  CLR:BACK", 4, 96, G_DIM);
}

static void synth_key(u32 bit)
{
    u8 np = ui_synth_npage(tab);
    u8 rst = rst_state;

    rst_state = 0; /* any other key cancels the reset confirm */
    if (tab == SPIC_PRE && bit != KEY_LEFT && bit != KEY_RIGHT
        && (bit != KEY_CLR || pr_confirm || rst)) {
        if (bit == KEY_CLR) {
            pr_confirm = 0; /* CLR cancels a pending confirm and stays */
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
        ct_enter();
    } else if (bit == KEY_CLR) {
        ms_render_abort(); /* no-op when nothing renders */
        fx_audition_restore();
        state = S_MENU;
    }
    if (on_engine_presets() && (bit == KEY_UP || bit == KEY_DOWN)) {
        ep_row = (u8)(bit == KEY_UP ? EP_ROWS - 1u : 0u); /* arrived on the list */
        ep_enter();
    }
    if (tab == SPIC_PRE && sub == 0u && (bit == KEY_LEFT || bit == KEY_RIGHT)) {
        pr_enter(); /* arrived on the PRESET tab */
    }
}

static void name_key(u32 bit)
{
    if (bit == KEY_CLR && name_empty()) {
        bit = KEY_CANCEL; /* nothing left to delete: CLR backs out */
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
                    pf_corner_name[ms_vec_edit & 3u][i] = pr_name[i];
                }
            }
            state = S_SYNTH;
        }
    } else if (name_owner == 5u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                sb_save(pr_name);
            }
            state = S_SKIP;
        }
    } else if (name_owner == 6u) {
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            if (bit == KEY_OK) {
                bn_start(pr_name);
            }
            state = S_BOUNCE;
        }
    } else if (name_owner == 4u || name_owner == 7u) { /* rename a preset */
        if (bit == KEY_OK || bit == KEY_CANCEL) {
            unsigned bank = name_owner == 4u ? PF_ENGINE : PF_VECTOR;
            u8 slot = (u8)(name_owner == 4u ? ep_row - UI_PRESET_COUNT : pr_row - 1u);

            pf_status[0] = 0;
            if (bit == KEY_OK) {
                (void)pf_rename(bank, slot, pr_name);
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

static void ask_key(u32 bit)
{
    if (name_owner == 1u) {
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
        state = kit ? S_KITCFG : S_NAME;
    }
}

int c_key(void *self, void *ev)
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
    if (hi != 0u || lo == 0u || (lo & (lo - 1u)) != 0u) {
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
        /* release of a key whose press we consumed: stock never saw the
         * press, so it must not see the release (it beeps on that) */
        if (consumed & lo) {
            consumed &= ~lo;
            return 0;
        }
        return ORIG_KEY(self, ev);
    }
    if (bit == KEY_HOME) {
        /* stock leaves EXTRA via HOME (FUNC alone does nothing; FUNC+HOME sends HOME): next entry starts at the menu */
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
        state = S_MENU;
        menu_row = 0;
        return ORIG_KEY(self, ev);
    }
    if (bit == KEY_SELR) {
        bit = KEY_OK; /* SEL R sits under the OK hint in the function bar */
    }
    /* device convention: VALUE push = OK (case toggle in the name editor).
     * Left AUX is not handled here: stock closes the page on it. */
    if (bit == KEY_VPRESS && state != S_NAME) {
        bit = KEY_OK;
    }
    if (bit == KEY_CLR && func_held) {
        bit = KEY_DELETE;
    }
    if (state == S_MENU) {
        if (bit == KEY_CLR) {
            if (ms_render.kit && ms_render.state == MS_R_RENDERING) {
                ms_render_abort(); /* CLR stops a running kit build first */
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
        synth_key(bit);
        return 0;
    }
    if (state == S_SMF) {
        smf_key(bit);
        return 0;
    }
    if (state == S_KIT) {
        if (bit == KEY_CLR) {
            if (ms_render.state == MS_R_RENDERING) {
                ms_render_abort();
            }
            state = S_MENU;
        } else if (bit == KEY_OK && ms_render.state == MS_R_ERROR) {
            state = S_KITCFG; /* try the build again */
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
    if (state == S_NAME) {
        name_key(bit);
        return 0;
    }
    ask_key(bit);
    return 0;
}

/* VALUE turn: move in a list, change the value on a settings row */
static void value_turn(int delta)
{
    u32 next = delta > 0 ? KEY_DOWN : KEY_UP;
    u32 more = delta > 0 ? KEY_RIGHT : KEY_LEFT;

    if (state == S_MENU) {
        menu_key(next);
    } else if (state == S_WAV) {
        wk_move(delta > 0 ? 1 : -1);
    } else if (state == S_SMF) {
        smf_key(delta > 0 ? KEY_UP : KEY_DOWN); /* UP = next scene */
    } else if (state == S_KITCFG) {
        if (kit_row < 3u || kit_row > 4u) {
            kitcfg_key(more);
        } else {
            kitcfg_key(next);
        }
    } else if (state == S_CORNER) {
        ct_key(ct_row == 0u || ct_row == 2u ? more : next);
    } else if (state == S_SYNTH) {
        if (on_engine_presets()) {
            ep_key(next); /* past either end leaves the page, like the arrows */
        } else if (tab == SPIC_PRE) {
            preset_key(next, 0);
        } else {
            /* corner page: V turns the selected corner, not the last knob touched */
            u8 enc = tab == SPIC_VEC && sub == 0u ? ms_vec_edit : ui_synth_focus();

            ui_synth_knob(tab, sub, enc, delta);
        }
    }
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
        if (encoder == 0) {
            name_move(delta > 0 ? 1 : -1); /* A: cursor */
        } else if (encoder == 1) {
            name_row_turn(delta);          /* B: letter row */
        } else {
            name_step(delta > 0 ? 1 : -1); /* VALUE knob, index 4 */
        }
        return 0;
    }
    if (state == S_SLICE && delta != 0) {
        sui_knob(encoder, delta, func_held);
        return 0;
    }
    if (encoder == ENC_VALUE && delta != 0) {
        value_turn(delta);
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
    if (pad_b4 >= 0xC0000000u) {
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
    if (idx < 0 || state != S_SYNTH) {
        return 0;
    }
    pad_note = MS_PAD_NOTES[idx];
    PAD_RGB_SET(idx, vel == 0 ? 0 : 0, vel == 0 ? 0 : 6, vel == 0 ? 2 : 0);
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