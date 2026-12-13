#include "ui_fmt.h"

static const char *const WAVE_N[] = {"SAW", "PULS", "TRI", "SINE"};
static const char *const STACK_N[] = {"1", "2", "3", "7"};
static const char *const RATIO_N[] = {"x1", "x2", "x3"};
static const char *const NZT_N[] = {"WHT", "DRK"};
static const char *const FILT_N[] = {
    "LP12", "LP24", "BP12", "BP24", "HP12", "HP24", "NTCH", "PEAK"
};
static const char *const COMB_N[] = {
    "SUM", "FOLD", "RING", "AMIX", "XOR", "SYNC", "GATE", "FLIP", "WARP"
};
static const char *const LFOW_N[] = {"SIN", "TRI", "SAW", "SQR", "S&H"};

static const SubPage __attribute__((unused)) TAB_OSC_SUB[1] = {
    {"DOWN INFO", PIC_OSC, ACT_NONE, 4,
     {{"WAVE", PI_VA_WAVE, K_ENUM, 3, 0, 0, WAVE_N},
      {"UNI", PI_VA_STACK, K_ENUM, 3, 0, 0, STACK_N},
      {"DETUN", PI_VA_DETUNE, K_CENTS, 127, 0, 0, 0},
      {"LVL", PI_MIX_VA, K_PCT, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_FM_SUB[1] = {
    {"DOWN INFO", PIC_FM, ACT_NONE, 4,
     {{"MULT", PI_FM_RATIO, K_ENUM, 2, 0, 0, RATIO_N},
      {"INDEX", PI_FM_INDEX, K_TENTHS, 127, 0, 0, 0},
      {"FDBK", PI_FM_FDBK, K_PCT, 127, 0, 0, 0},
      {"LVL", PI_MIX_FM, K_PCT, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_NZ_SUB[1] = {
    {"DOWN INFO", PIC_NOISE, ACT_NONE, 3,
     {{"TYPE", PI_NZ_TYPE, K_ENUM, 1, 0, 0, NZT_N},
      {"TONE", PI_NZ_LPCUT, K_HZ, 127, 0, 0, 0},
      {"LVL", PI_MIX_NZ, K_PCT, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_MIX_SUB[1] = {
    {"DOWN INFO", PIC_MIX, ACT_NONE, 4,
     {{"COMB", PI_MIX_COMBINE, K_ENUM, 8, 0, 0, COMB_N},
      {"AMT", PI_MIX_CAMT, K_PCT, 127, 0, 0, 0},
      {"DRV", PI_MIX_DRIVE, K_PCT, 127, 0, 0, 0},
      {"MST", PI_MIX_MASTER, K_PCT, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_FLT_SUB[1] = {
    {"DOWN INFO", PIC_FILTER, ACT_NONE, 4,
     {{"TYPE", PI_FLT_TYPE, K_ENUM, 7, 0, 0, FILT_N},
      {"CUT", PI_FLT_CUT, K_HZ, 127, 0, 0, 0},
      {"RESO", PI_FLT_RESO, K_Q, 127, 0, 0, 0},
      {"ENV", PI_FLT_FEGD, K_SIGNED, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_ENV_SUB[1] = {
    {"DOWN INFO", PIC_ENV, ACT_NONE, 4,
     {{"ATK", PI_AEG_A, K_MS, 127, 0, 124, 0},
      {"DEC", PI_AEG_D, K_MS, 127, 0, 248, 0},
      {"SUS", PI_AEG_S, K_PCT, 127, 0, 0, 0},
      {"REL", PI_AEG_R, K_MS, 127, 0, 248, 0}}},
};
static const SubPage __attribute__((unused)) TAB_MOD_SUB[1] = {
    {"DOWN INFO", PIC_LFO, ACT_NONE, 3,
     {{"WAVE", PI_PLFO_WAVE, K_ENUM, 4, 0, 0, LFOW_N},
      {"RATE", PI_PLFO_RATE, K_LFORATE, 127, 0, 0, 0},
      {"DEP", PI_PLFO_DEPTH, K_PCT, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_SLOT_SUB[4] = {
    {"OK LOAD", PIC_DNA, ACT_LOAD, 1, {{"SLOT", PI_DNA_LOAD, K_SLOT, 7, 0, 0, 0}}},
    {"OK SAVE", PIC_DNA, ACT_SAVE, 1, {{"SLOT", PI_DNA_SAVE, K_SLOT, 7, 0, 0, 0}}},
    {"OK MERGE", PIC_DNA, ACT_BREED, 2,
     {{"A", PI_DNA_BRDA, K_SLOT, 7, 0, 0, 0},
      {"B", PI_DNA_BRDB, K_SLOT, 7, 0, 0, 0}}},
    {"OK MUTATE", PIC_DNA, ACT_MUTATE, 1, {{"AMT", PI_DNA_MUTATE, K_PCT, 127, 0, 0, 0}}},
};
static const SubPage __attribute__((unused)) TAB_OUT_SUB[1] = {
    {"OK RENDER", PIC_OUT, ACT_RENDER, 2,
     {{"PITCH", PI_RND_PITCH, K_NOTE, 127, 0, 0, 0},
      {"LEN", PI_RND_SECS, K_SEC, 10, 1, 0, 0}}},
};

void ui_pages_init_once(void) {}