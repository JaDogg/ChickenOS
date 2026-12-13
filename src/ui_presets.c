#include "ui_fmt.h"
#include "ui_presets.h"
#include "ui_macros.h"
#include "ui_synth.h"

typedef struct {
    u8 idx;
    u8 val;
} PresetOv;

static const PresetOv SAW[] = {
    {PI_VA_STACK, 2}, {PI_VA_DETUNE, 80}, {PI_MIX_FM, 0},
    {PI_FLT_CUT, 92}, {PI_FLT_RESO, 16}, {PI_AEG_A, 2}, {PI_AEG_D, 40}, {PI_AEG_S, 85}, {PI_AEG_R, 24}, {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv BASS[] = {
    {PI_OCT, 2}, {PI_VA_WAVE, 1}, {PI_VA_SUB, 1}, {PI_MIX_FM, 24}, {PI_MIX_VA, 110},
    {PI_FLT_CUT, 48}, {PI_FLT_RESO, 28}, {PI_FLT_FEGD, 70},
    {PI_AEG_A, 2}, {PI_AEG_D, 22}, {PI_AEG_S, 48}, {PI_AEG_R, 28},
    {PI_FEG_A, 2}, {PI_FEG_D, 28}, {PI_FEG_S, 0}, {PI_FEG_R, 30},
    {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv BELL[] = {
    {PI_MIX_VA, 0}, {PI_MIX_FM, 110}, {PI_FM_RATIO, 2}, {PI_FM_INDEX, 55},
    {PI_FM_FDBK, 0}, {PI_FLT_CUT, 110}, {PI_AEG_A, 0}, {PI_AEG_D, 16},
    {PI_AEG_S, 0}, {PI_AEG_R, 40}, {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv PAD[] = {
    {PI_VA_STACK, 3}, {PI_VA_DETUNE, 84}, {PI_MIX_FM, 20}, {PI_FLT_CUT, 78},
    {PI_FLT_RESO, 12}, {PI_AEG_A, 52}, {PI_AEG_D, 40}, {PI_AEG_S, 100}, {PI_AEG_R, 70},
    {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv PLUK[] = {
    {PI_MIX_FM, 0}, {PI_FLT_CUT, 60}, {PI_FLT_RESO, 20}, {PI_FLT_FEGD, 90},
    {PI_AEG_A, 0}, {PI_AEG_D, 18}, {PI_AEG_S, 8}, {PI_AEG_R, 30},
    {PI_FEG_A, 0}, {PI_FEG_D, 22}, {PI_FEG_S, 0}, {PI_FEG_R, 24},
    {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv HAT[] = {
    {PI_MIX_VA, 0}, {PI_MIX_FM, 0}, {PI_MIX_NZ, 110}, {PI_NZ_LPCUT, 120},
    {PI_FLT_TYPE, 4}, {PI_FLT_CUT, 100}, {PI_AEG_A, 0}, {PI_AEG_D, 8},
    {PI_AEG_S, 0}, {PI_AEG_R, 12}, {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};

static const PresetOv LEAD[] = {
    {PI_VA_WAVE, 0}, {PI_VA_STACK, 1}, {PI_VA_DETUNE, 74}, {PI_VA_GLIDE, 10},
    {PI_MIX_FM, 12}, {PI_FLT_CUT, 100}, {PI_FLT_RESO, 26},
    {PI_AEG_A, 2}, {PI_AEG_D, 30}, {PI_AEG_S, 90}, {PI_AEG_R, 30},
    {PI_PLFO_DEPTH, 8}, {PI_PLFO_RATE, 70}, {0xFF, 0}
};
static const PresetOv SPARK[] = {
    {PI_VA_WAVE, 3}, {PI_VA_STACK, 2}, {PI_VA_DETUNE, 100}, {PI_MIX_VA, 40},
    {PI_MIX_FM, 90}, {PI_FM_RATIO, 2}, {PI_FM_INDEX, 40},
    {PI_FLT_TYPE, 4}, {PI_FLT_CUT, 85},
    {PI_AEG_A, 0}, {PI_AEG_D, 24}, {PI_AEG_S, 0}, {PI_AEG_R, 50},
    {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv KICK[] = {
    {PI_OCT, 1}, {PI_VA_WAVE, 3}, {PI_MIX_FM, 0}, {PI_MIX_NZ, 10}, {PI_MIX_DRIVE, 35},
    {PI_FLT_CUT, 85}, {PI_AEG_A, 0}, {PI_AEG_D, 14}, {PI_AEG_S, 0},
    {PI_AEG_R, 10}, {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};
static const PresetOv SNARE[] = {
    {PI_VA_WAVE, 2}, {PI_MIX_VA, 50}, {PI_MIX_FM, 0}, {PI_MIX_NZ, 100},
    {PI_NZ_LPCUT, 110}, {PI_FLT_TYPE, 2}, {PI_FLT_CUT, 90}, {PI_FLT_RESO, 12},
    {PI_MIX_DRIVE, 20}, {PI_AEG_A, 0}, {PI_AEG_D, 14}, {PI_AEG_S, 0},
    {PI_AEG_R, 14}, {PI_PLFO_DEPTH, 0}, {0xFF, 0}
};

static const PresetOv *const PRESETS[UI_PRESET_COUNT] = {
    SAW, BASS, BELL, PAD, PLUK, HAT, LEAD, SPARK, KICK, SNARE
};
static const char *const PNAMES[UI_PRESET_COUNT] = {
    "SAW", "BASS", "BELL", "PAD", "PLUCK", "HAT", "LEAD", "SPARKLE", "KICK", "SNARE"
};

u8 ui_preset_cur;

const char *ui_preset_name(u8 which)
{
    return which < UI_PRESET_COUNT ? PNAMES[which] : "";
}

void ui_preset_pick(int d)
{
    u8 n = (u8)((int)ui_preset_cur + (d > 0 ? 1 : (int)UI_PRESET_COUNT - 1));

    ui_preset_cur = (u8)(n % UI_PRESET_COUNT);
    ui_preset_apply(&ms_cfg, ui_preset_cur);
    macro_on_preset_load(ui_preset_cur);
}

void ui_preset_apply(ms_config_t *c, u8 which)
{
    const PresetOv *p;

    if (which >= UI_PRESET_COUNT) {
        return;
    }
    ms_config_defaults(c);
    for (p = PRESETS[which]; p->idx != 0xFFu; p++) {
        MS_PARAM(c, p->idx) = p->val;
    }
}

void ui_preset_seed(void)
{
    u8 i;

    for (i = 0; i < MS_CONFIG_SLOTS; i++) {
        ui_preset_apply(&ms_slots[i], i);
        ui_synth_mark_slot(i);
    }
}