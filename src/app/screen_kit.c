/* STK KIT configuration, WAV pick, and render progress. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/stock.h"
#include "core/str.h"
#include "kit_notes.h"
#include "macro_synth.h"
#include "slice_ui.h"
#include "ui_gfx.h"
#include "ui_synth.h"
#include "ui_layout.h"
#include "ui_list.h"
#include "ui_style.h"
#include "wav_kit.h"

static const char *const KIT_SC_NAME[37] = {
    "CHROMATIC","MAJOR","MINOR","HARM MINOR","MELOD MINOR","DORIAN","PHRYGIAN",
    "LYDIAN","MIXOLYDIAN","LOCRIAN","SUPER LOC","MAJOR BLUES","MINOR BLUES",
    "DIMINISHED","COM DIM","MAJOR PENT","MINOR PENT","RAGA1","RAGA2","RAGA3",
    "ARABIC","SPANISH","GYPSY","MINOR GYPSY","EGYPTIAN","HAWAIIAN","PELOG",
    "HIRAJOSHI","IN-SEN","IWATO","KUMOI","MIYAKO","RYUKYU","CHINESE",
    "WHOLE TONE","WHOLE HALF","5TH INTERVAL"};
static const char KIT_ROOT[12][3] = {"C","CS","D","DS","E","F","FS","G","GS","A","AS","B"};
static const char KIT_ROOT_SHOW[12][3] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

static u8 kit_sc_idx(void) { return kit_scale < 37u ? kit_scale : 0u; }
static u8 kit_rt_idx(void) { return (u8)(kit_root % 12u); }
static u8 kit_src_idx(void) { return (u8)(kit_src % 12u); }

static const char *kitcfg_chrome_hint(void)
{
    if (kit_row == KIT_ROW_FILE) {
        return "OK:RENAME";
    }
    if (kit_row == KIT_ROW_BUILD) {
        return "OK:BUILD";
    }
    if (kit_row == KIT_ROW_PADS || kit_row == KIT_ROW_CHOKE) {
        return "OK:TOGGLE";
    }
    if (kit_row == KIT_ROW_SOURCE) {
        return "OK:OPEN";
    }
    if (kit_row == KIT_ROW_SAMPLE) {
        return "CLR:MENU";
    }
    return "OK:NEXT";
}

static void kit_name_auto(void)
{
    char n[9], h[6];
    u32 i = 0, k = 0;

    {
        u8 sc = kit_sc_idx();

        n[i++] = sc < 10u ? (char)('0' + sc)
               : sc < 36u ? (char)('A' + sc - 10u) : '_';
    }
    for (k = 0; KIT_ROOT[kit_rt_idx()][k]; k++) {
        n[i++] = KIT_ROOT[kit_rt_idx()][k];
    }
    n[i++] = (char)('0' + kit_oct);
    if (ms_wav.on) {
        const char *w = wk_picked();

        for (k = 0; i < 8u && w[k] && w[k] != '.'; k++) {
            u8 c = ne_up_ch((u8)w[k]);

            n[i++] = (char)((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_');
        }
        while (i < 8u) {
            n[i++] = '_';
        }
    } else {
        ms_param_hash4(h);
        h[4] = (char)('A' + ((u32)(h[0] - 'A') * 7u + (u32)(h[3] - 'A')) % 26u);
        for (k = 0; i < 8u; k++) {
            n[i++] = h[k];
        }
    }
    if (kit_chord) {
        for (i = 8u; i > 0u && n[i - 1u] == '_'; i--) {
        }
        n[i < 7u ? i : 7u] = '-';
    }
    n[8] = 0;
    ne_set_cstr(n, ms_render.name_base, &ms_render.name_cursor);
}

void kitcfg_enter(void)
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
    kit_row = KIT_ROW_SCALE;
    kit_src = 0;
    kit_dirty = 0;
    kit_slice = 0;
    kit_chord = 0;
    ms_wav.on = 0;
    kit_name_auto();
    state = S_KITCFG;
}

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

void draw_kit(void *canvas)
{
    u32 pad = ms_render.kit_pad;
    u32 w;

    ui_chrome(canvas, launcher_text, "STK KIT",
              ms_render.state == MS_R_RENDERING ? "CLR:STOP" : "CLR:BACK");
    line[0] = 0;
    str_path_build_trim(line, "", (const char *)ms_render.name_base, 0u, ".stk");
    ui_text(launcher_text,canvas, line, 4, 20, G_HI);
    ui_text(launcher_text,canvas, "to Pool/Kit", 4, 34, G_DIM);
    gfx_rect(4, 52, 120, 12, G_FRAME);
    if (ms_render.state == MS_R_RENDERING) {
        w = (pad * 116u) / SMPLTREK_PAD_COUNT;
        gfx_fill(6, 54, (int)w, 8, G_INV_BG);
        line[0] = 0;
        str_append_lim(line, "PAD ", LINE_END);
        str_append_u32(line, pad + 1u);
        str_append_lim(line, "/15", LINE_END);
        ui_text(launcher_text,canvas, line, 4, 72, G_MID);
        ui_text(launcher_text,canvas, "CLR:STOP", 4, 92, G_DIM);
    } else if (ms_render.status[0] == 'K' && ms_render.status[4] == 'D') {
        gfx_fill(6, 54, 116, 8, G_INV_BG);
        ui_text(launcher_text,canvas, "DONE - 15 PADS", 4, 72, G_HI);
        ui_text(launcher_text,canvas, "load in kit pool", 4, 92, G_DIM);
    } else {
        ui_text(launcher_text,canvas, ms_render.status, 4, 72, G_MID);
    }
}

void draw_kitcfg(void *canvas)
{
    u32 i;
    u32 rows = (ms_wav.on ? KIT_ROW_SAMPLE : KIT_ROW_CHOKE) + 1u;

    ui_chrome(canvas, launcher_text, "STK KIT", kitcfg_chrome_hint());
    for (i = 0; i < rows; i++) {
        /* rows under BUILD KIT sit 2 px lower so its frame clears the next highlight */
        int y = UI_KITCFG_FIRST_Y + (int)i * UI_LIST_ROW_STEP + (i > KIT_ROW_BUILD ? 2 : 0);
        int sel = i == kit_row;
        const char *label = "";

        line[0] = 0;
        if (i == KIT_ROW_SCALE) {
            label = "SCALE";
            str_append_lim(line, KIT_SC_NAME[kit_sc_idx()], LINE_END);
        } else if (i == KIT_ROW_ROOT) {
            label = "ROOT";
            str_append_lim(line, KIT_ROOT_SHOW[kit_rt_idx()], LINE_END);
        } else if (i == KIT_ROW_OCTAVE) {
            label = "OCTAVE";
            str_append_u32(line, kit_oct);
        } else if (i == KIT_ROW_FILE) {
            label = "FILE";
            str_path_build_trim(line, "", (const char *)ms_render.name_base, 0u, ".stk");
        } else if (i == KIT_ROW_BUILD) {
            if (sel) {
                gfx_fill(UI_LIST_MARGIN_X, y, UI_LIST_INNER_W, UI_LIST_ROW_H11, G_INV_BG);
            } else {
                gfx_rect(UI_LIST_MARGIN_X, y, UI_LIST_INNER_W, UI_LIST_ROW_H11, G_FRAME);
            }
            ui_text(launcher_text,canvas, "BUILD KIT", 37, y, sel ? G_INV_FG : G_HI);
            continue;
        } else if (i == KIT_ROW_SOURCE) {
            label = ms_wav.on ? "WAV" : "FROM";
            if (ms_wav.on) {
                str_append_n(line, wk_picked(), 12u);
            } else {
                str_append_lim(line, "SYNTH", LINE_END);
            }
        } else if (i == KIT_ROW_PADS) {
            label = "PADS";
            str_append_lim(line, ms_wav.on && kit_slice ? "SLICE"
                                  : kit_chord ? "CHORDS"
                                  : ms_wav.on ? "PITCH" : "NOTES",
                           LINE_END);
        } else if (i == KIT_ROW_CHOKE) {
            label = "CHOKE";
            str_append_lim(line, ms_kit_choke ? "ON (MONO)" : "OFF", LINE_END);
        } else {
            label = "SAMPLE";
            str_append_lim(line, KIT_ROOT_SHOW[kit_src_idx()], LINE_END);
        }
        ui_list_kitcfg_row(launcher_text, canvas, y, sel, label, line);
    }
    {
        const char *foot = "";

        if (kit_row == KIT_ROW_SOURCE) {
            foot = "OK:PICK L/R:SYNTH";
        } else if (kit_row == KIT_ROW_SAMPLE) {
            foot = "NOTE OF THE WAV";
        } else if (kit_row == KIT_ROW_FILE || kit_row == KIT_ROW_BUILD) {
            foot = "";
        } else if (kit_row < KIT_ROW_FILE) {
            foot = "L/R:CHANGE";
        } else if (ms_wav.on) {
            foot = kit_slice ? "BUILD: PICK SLICES"
                   : kit_chord ? "WAV = CHORD ROOT" : "WAV = PAD 1 PITCH";
        } else if (kit_row == KIT_ROW_PADS || kit_row == KIT_ROW_CHOKE) {
            foot = "L/R:CHANGE";
        }
        ui_text(launcher_text, canvas, foot, 4, 105, G_DIM);
    }
}

void draw_wav(void *canvas)
{
    u32 n = wk_count(), cur = wk_cursor(), i;
    u32 first = cur >= WK_ROWS ? cur - (WK_ROWS - 1u) : 0u;

    ui_chrome(canvas, launcher_text, "PICK WAV", "OK:OPEN");
    for (i = 0; i < WK_ROWS && first + i < n; i++) {
        int y = UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12;

        line[0] = 0;
        str_append_n(line, wk_name(first + i), 20u);
        ui_list_pick_row(launcher_text, canvas, y, first + i == cur, 5, line);
    }
    if (!n) {
        ui_text(launcher_text,canvas, "NO WAV FILES HERE", 5, 30, G_MID);
    }
    ui_text(launcher_text,canvas, wk_status()[0] ? wk_status() : "48K 16BIT MONO/ST", 4, 90, wk_status()[0] ? G_HI : G_DIM);
    ui_text(launcher_text,canvas, "CLR:BACK", 4, 101, G_DIM);
}

void wav_key(u32 bit)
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
            kit_row = KIT_ROW_SOURCE;
            state = S_KITCFG;
        }
    } else if (bit == KEY_CLR) {
        if (!wk_back()) {
            if (!kit_dirty) {
                kit_name_auto();
            }
            state = S_KITCFG;
        }
    }
}

void kitcfg_key(u32 bit)
{
    u8 last = ms_wav.on ? KIT_ROW_SAMPLE : KIT_ROW_CHOKE;

    if (bit == KEY_UP) {
        kit_row = (u8)(kit_row == KIT_ROW_SCALE ? last : kit_row - 1u);
    } else if (bit == KEY_DOWN) {
        kit_row = (u8)(kit_row >= last ? 0u : kit_row + 1u);
    } else if (bit == KEY_LEFT || bit == KEY_RIGHT) {
        int d = bit == KEY_RIGHT ? 1 : -1;

        if (kit_row == KIT_ROW_SCALE) {
            kit_scale = (u8)((kit_scale + 37 + d) % 37);
        } else if (kit_row == KIT_ROW_ROOT) {
            kit_root = (u8)((kit_root + 12 + d) % 12);
        } else if (kit_row == KIT_ROW_OCTAVE) {
            kit_oct = (u8)((kit_oct + 9 + d) % 9);
        } else if (kit_row == KIT_ROW_SOURCE) {
            ms_wav.on = 0;
            kit_slice = 0;
        } else if (kit_row == KIT_ROW_PADS) {
            pads_turn(d);
        } else if (kit_row == KIT_ROW_CHOKE) {
            ms_kit_choke ^= 1u;
        } else if (kit_row == KIT_ROW_SAMPLE) {
            kit_src = (u8)((kit_src + 12 + d) % 12);
        }
        if ((kit_row < KIT_ROW_FILE || kit_row == KIT_ROW_SOURCE || kit_row == KIT_ROW_PADS) && !kit_dirty) {
            kit_name_auto();
        }
    } else if (bit == KEY_OK) {
        if (kit_row == KIT_ROW_FILE) {
            name_owner = NAME_OWNER_KIT;
            name_edit_bind(ms_render.name_base, &ms_render.name_cursor, 1);
            state = S_NAME;
        } else if (kit_row == KIT_ROW_BUILD) {
            if (ms_wav.on && kit_slice) {
                sui_open();
                state = S_SLICE;
            } else {
                ms_wav.slices = 0;
                start_kit();
            }
        } else if (kit_row == KIT_ROW_SOURCE) {
            wk_open();
            state = S_WAV;
        } else if (kit_row == KIT_ROW_PADS) {
            pads_turn(1);
            if (!kit_dirty) {
                kit_name_auto();
            }
        } else if (kit_row == KIT_ROW_CHOKE) {
            ms_kit_choke ^= 1u;
        } else if (kit_row < KIT_ROW_SAMPLE) {
            kit_row++;
        }
    } else if (bit == KEY_CLR) {
        state = S_MENU;
    }
}

void slice_key(u32 bit)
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
        if (sui_commit()) {
            start_kit();
        }
    } else if (bit == KEY_CLR) {
        state = S_KITCFG;
    }
}

void start_kit(void)
{
    u8 notes[3u * SMPLTREK_PAD_COUNT];
    u8 iv[12];
    u32 p, k, len;
    u32 root = (u32)kit_rt_idx() + 12u * ((u32)kit_oct + 1u);

    len = kit_intervals(STOCK_SCALES[kit_sc_idx()], iv);
    if (!len) {
        iv[0] = 0;
        len = 1u;
    }
    for (k = 0; k < 3u; k++) {
        for (p = 0; p < SMPLTREK_PAD_COUNT; p++) {
            u32 deg = p + 2u * k;
            u32 n = root + iv[deg % len] + 12u * (deg / len);

            notes[k * SMPLTREK_PAD_COUNT + p] = (u8)(n > 127u ? 127u : n);
        }
    }
    if (ms_wav.on && ms_wav.slices) {
        for (p = 0; p < SMPLTREK_PAD_COUNT; p++) {
            notes[p] = (u8)(60u + p);
        }
    }
    ms_kit_shift = 0;
    if (ms_wav.on && !ms_wav.slices) {
        ms_kit_shift = kit_sample_shift(kit_rt_idx(), kit_src_idx());
    }
    name_owner = NAME_OWNER_SYNTH;
    ms_kit_begin(notes, kit_chord && !(ms_wav.on && ms_wav.slices) ? 3u : 1u);
    state = ms_render.state == MS_R_OVERWRITE_ASK ? S_ASK : S_KIT;
}