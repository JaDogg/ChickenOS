#include "ui_macros.h"

u8 mac_val[MAC_COUNT] = {64, 64, 64, 64};

static u8 g_preset_id;

static const macro_set_t MAC_DEFAULT = {{
    {"TONE", {{PI_FLT_CUT, 10, 120}, {PI_FLT_RESO, 10, 60}, {PI_FEG_DEPTH, 64, 100}}},
    {"SHAPE", {{PI_VA_PULSEW, 0, 127}, {PI_FM_INDEX, 0, 90}, {PI_MIX_CAMT, 0, 100}}},
    {"SPACE", {{PI_VA_DETUNE, 0, 80}, {PI_VA_STACK, 0, 100}, {PI_MIX_WIDTH, 30, 127}}},
    {"TIME", {{PI_AEG_A, 0, 90}, {PI_AEG_R, 10, 110}, {PI_FEG_D, 20, 110}}},
}};

static const macro_set_t MAC_SAW = {{
    {"TONE", {{PI_FLT_CUT, 10, 120}, {PI_FLT_RESO, 10, 60}, {PI_FEG_DEPTH, 64, 100}}},
    {"BITE", {{PI_MIX_DRIVE, 0, 100}, {PI_FM_INDEX, 0, 70}, {PI_FLT_RESO, 20, 90}}},
    {"GLIDE", {{PI_VA_GLIDE, 0, 90}, {NP, 0, 0}, {NP, 0, 0}}},
    {"VIB", {{PI_PLFO_DEPTH, 0, 80}, {PI_PLFO_RATE, 10, 90}, {NP, 0, 0}}},
}};

static const macro_set_t MAC_BASS = {{
    {"TONE", {{PI_FLT_CUT, 20, 90}, {PI_FLT_RESO, 10, 70}, {PI_FLT_FEGD, 40, 110}}},
    {"GRIT", {{PI_MIX_DRIVE, 0, 110}, {PI_MIX_CAMT, 0, 100}, {PI_FM_INDEX, 0, 50}}},
    {"SUB", {{PI_VA_SUB, 0, 2}, {PI_MIX_VA, 60, 127}, {PI_FLT_CUT, 30, 70}}},
    {"PUNCH", {{PI_AEG_A, 0, 20}, {PI_AEG_D, 10, 50}, {PI_AEG_R, 10, 60}}},
}};

static const macro_set_t MAC_BELL = {{
    {"TONE", {{PI_FLT_CUT, 80, 127}, {PI_FLT_RESO, 0, 40}, {PI_FEG_DEPTH, 50, 100}}},
    {"METAL", {{PI_FM_INDEX, 40, 127}, {PI_FM_RATIO, 0, 2}, {PI_FM_FDBK, 0, 60}}},
    {"DECAY", {{PI_AEG_D, 5, 40}, {PI_AEG_R, 20, 80}, {PI_FEG_D, 10, 60}}},
    {"SPACE", {{PI_MIX_WIDTH, 0, 127}, {PI_VA_DETUNE, 48, 80}, {PI_MIX_MASTER, 80, 127}}},
}};

static const macro_set_t MAC_PAD = {{
    {"TONE", {{PI_FLT_CUT, 40, 100}, {PI_FLT_RESO, 0, 50}, {PI_MIX_MASTER, 70, 127}}},
    {"MOVE", {{PI_PLFO_DEPTH, 0, 60}, {PI_PLFO_RATE, 0, 80}, {PI_FLT_LFOD, 0, 50}}},
    {"SPACE", {{PI_VA_DETUNE, 60, 120}, {PI_VA_STACK, 0, 127}, {PI_MIX_WIDTH, 40, 127}}},
    {"TIME", {{PI_AEG_A, 40, 100}, {PI_AEG_R, 50, 110}, {PI_AEG_S, 80, 127}}},
}};

static const macro_set_t MAC_PLUK = {{
    {"TONE", {{PI_FLT_CUT, 30, 90}, {PI_FLT_FEGD, 60, 127}, {PI_FLT_RESO, 10, 60}}},
    {"PICK", {{PI_AEG_A, 0, 10}, {PI_AEG_D, 10, 40}, {PI_AEG_S, 0, 40}}},
    {"DECAY", {{PI_AEG_R, 10, 50}, {PI_FEG_R, 10, 40}, {PI_FEG_D, 15, 45}}},
    {"SPACE", {{PI_MIX_WIDTH, 0, 100}, {PI_VA_DETUNE, 48, 72}, {NP, 0, 0}}},
}};

static const macro_set_t MAC_HAT = {{
    {"TONE", {{PI_NZ_LPCUT, 80, 127}, {PI_FLT_CUT, 70, 127}, {PI_FLT_RESO, 0, 40}}},
    {"NOIS", {{PI_NZ_LEVEL, 60, 127}, {PI_NZ_TONE, 0, 80}, {PI_MIX_NZ, 80, 127}}},
    {"DECAY", {{PI_AEG_D, 0, 20}, {PI_AEG_R, 5, 30}, {PI_AEG_S, 0, 10}}},
    {"RING", {{PI_MIX_WIDTH, 0, 127}, {PI_FLT_TYPE, 0, 4}, {NP, 0, 0}}},
}};

static const macro_set_t MAC_KICK = {{
    {"TONE", {{PI_FLT_CUT, 30, 90}, {PI_FLT_RESO, 0, 40}, {NP, 0, 0}}},
    {"PUNCH", {{PI_MIX_DRIVE, 0, 110}, {PI_AEG_A, 0, 6}, {NP, 0, 0}}},
    {"DECAY", {{PI_AEG_D, 6, 40}, {PI_AEG_R, 4, 30}, {NP, 0, 0}}},
    {"CLICK", {{PI_MIX_NZ, 0, 70}, {PI_NZ_LPCUT, 60, 127}, {NP, 0, 0}}},
}};

static const macro_set_t MAC_SNARE = {{
    {"TONE", {{PI_FLT_CUT, 50, 115}, {PI_FLT_RESO, 0, 50}, {NP, 0, 0}}},
    {"SNAP", {{PI_MIX_NZ, 60, 127}, {PI_NZ_LPCUT, 70, 127}, {PI_MIX_DRIVE, 0, 80}}},
    {"DECAY", {{PI_AEG_D, 5, 40}, {PI_AEG_R, 5, 40}, {NP, 0, 0}}},
    {"BODY", {{PI_MIX_VA, 0, 90}, {NP, 0, 0}, {NP, 0, 0}}},
}};

static const macro_set_t *const PRESET_MAC[UI_PRESET_COUNT] = {
    &MAC_SAW, &MAC_BASS, &MAC_BELL, &MAC_PAD, &MAC_PLUK, &MAC_HAT,
    &MAC_SAW, &MAC_BELL, &MAC_KICK, &MAC_SNARE
};

static u8 macro_interp(const macro_tgt_t *t, u8 v)
{
    int span;
    int out;

    if (t->pi == NP) {
        return 0;
    }
    span = (int)t->hi - (int)t->lo;
    out = (int)t->lo + span * (int)v / 127;
    if (out < 0) {
        return 0;
    }
    if (out > 127) {
        return 127;
    }
    return (u8)out;
}

static u8 macro_inverse_tgt0(const macro_t *mc)
{
    const macro_tgt_t *t = &mc->t[0];
    int span;
    int num;
    int v;

    if (t->pi == NP) {
        return 64;
    }
    if (t->hi == t->lo) {
        return 64;
    }
    span = (int)t->hi - (int)t->lo;
    num = ((int)MS_PARAM(&ms_cfg, t->pi) - (int)t->lo) * 127;
    v = num / span;
    if (v < 0) {
        return 0;
    }
    if (v > 127) {
        return 127;
    }
    return (u8)v;
}

const macro_set_t *macro_cur_set(void)
{
    if (g_preset_id >= UI_PRESET_COUNT) {
        return &MAC_DEFAULT;
    }
    return PRESET_MAC[g_preset_id];
}

void macro_apply(int m, u8 v)
{
    const macro_set_t *set = macro_cur_set();
    const macro_t *mc;
    int i;

    if (m < 0 || m >= (int)MAC_COUNT) {
        return;
    }
    mac_val[m] = v;
    mc = &set->m[m];
    for (i = 0; i < 3; i++) {
        const macro_tgt_t *t = &mc->t[i];

        if (t->pi == NP) {
            continue;
        }
        MS_PARAM(&ms_cfg, t->pi) = macro_interp(t, v);
    }
}

void macro_on_preset_load(u8 preset_id)
{
    const macro_set_t *set;
    int m;

    g_preset_id = preset_id;
    if (preset_id >= UI_PRESET_COUNT) {
        set = &MAC_DEFAULT;
    } else {
        set = PRESET_MAC[preset_id];
    }
    for (m = 0; m < (int)MAC_COUNT; m++) {
        mac_val[m] = macro_inverse_tgt0(&set->m[m]);
    }
}