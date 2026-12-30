/* Macro synth tab layout (STABS), param labels, and value formatting. */
#include "preset_file.h"
#include "ui_synth_tab.h"
#include "macro_synth.h"
#include "wv_bank.h"
#define NP ST_NP
#define R4(a,b,c,d) {a,b,c,d}
#define E4 {NP,NP,NP,NP}

const stab_t STABS[ST_NTAB] = {
    {"VECTOR", 5, SPIC_VEC, {R4(PI_VEC_A,PI_VEC_B,PI_VEC_C,PI_VEC_D),
                              R4(PI_VEC_X,PI_VEC_Y,PI_VEC_MODE,NP),
                              R4(PI_VEC_XDEPTH,PI_VEC_XRATE,PI_VEC_YDEPTH,PI_VEC_YRATE),
                              R4(PI_VEC_XWAVE,PI_VEC_YWAVE,NP,NP), E4}},
    {"OSC", 3, SPIC_OSC, {R4(PI_VA_WAVE,PI_VA_PULSEW,PI_VA_DETUNE,PI_VA_STACK),
                          R4(PI_VA_SYNC,PI_VA_SUB,PI_VA_LEVEL,PI_VA_DROP),
                          R4(PI_OCT,NP,NP,NP)}},
    {"OSC2", 3, SPIC_FM, {R4(PI_OSC2_ENG,NP,NP,NP),
                          R4(PI_FM_RATIO,PI_FM_INDEX,PI_FM_FDBK,PI_FM_WAVE),
                          R4(PI_FM_DETUNE,PI_FM_MODLVL,PI_FM_4OP,PI_FM_LEVEL)}},
    {"NOISE", 1, SPIC_NOISE, {R4(PI_NZ_TYPE,PI_NZ_TONE,PI_NZ_LPCUT,PI_NZ_LEVEL), E4, E4}},
    {"MIX", 2, SPIC_MIX, {R4(PI_MIX_VA,PI_MIX_FM,PI_MIX_NZ,PI_MIX_MASTER),
                          R4(PI_MIX_COMBINE,PI_MIX_CAMT,PI_MIX_DRIVE,PI_MIX_WIDTH), E4}},
    {"FILTER", 2, SPIC_FILTER, {R4(PI_FLT_TYPE,PI_FLT_CUT,PI_FLT_RESO,PI_FLT_KEYTRK),
                                R4(PI_FLT_FEGD,PI_FLT_C2D,PI_FLT_LFORATE,PI_FLT_LFOD), E4}},
    {"AMP", 2, SPIC_ENV_A, {R4(PI_AEG_A,PI_AEG_D,PI_AEG_S,PI_AEG_R),
                            R4(PI_AEG_DEPTH,PI_ENV_VEL,NP,NP), E4}},
    {"FENV", 2, SPIC_ENV_F, {R4(PI_FEG_A,PI_FEG_D,PI_FEG_S,PI_FEG_R),
                             R4(PI_FEG_DEPTH,NP,NP,NP), E4}},
    {"MENV", 2, SPIC_ENV_M, {R4(PI_MEG_A,PI_MEG_D,PI_MEG_S,PI_MEG_R),
                             R4(PI_MEG_DEPTH,NP,NP,NP), E4}},
    {"LFO", 4, SPIC_LFO, {R4(PI_PLFO_WAVE,PI_PLFO_RATE,PI_PLFO_DEPTH,PI_PLFO_DEST),
                          R4(PI_ALFO_WAVE,PI_ALFO_RATE,PI_ALFO_DEPTH,PI_ALFO_DEST),
                          R4(PI_FLFO_WAVE,PI_FLFO_RATE,PI_FLFO_DEPTH,PI_FLFO_DEST),
                          R4(PI_MLFO_WAVE,PI_MLFO_RATE,PI_MLFO_DEPTH,PI_MLFO_DEST)}},
    {"OUT", 1, SPIC_OUT, {R4(PI_RND_PITCH,PI_RND_SECS,PI_RND_NAME,PI_RND_MS), E4, E4}},
    {"PRESET", 1, SPIC_PRE, {E4}},
};

const char PLAB[ST_NPARAM][5] = {
    [PI_VA_WAVE]="WAVE",[PI_VA_STACK]="UNI",[PI_VA_DETUNE]="DET",[PI_VA_LEVEL]="LVL",
    [PI_VA_PULSEW]="PW",[PI_VA_SYNC]="SYNC",[PI_VA_SUB]="SUB",[PI_VA_DROP]="DROP",
    [PI_FM_RATIO]="MULT",[PI_FM_INDEX]="INDX",[PI_FM_LEVEL]="LVL",[PI_FM_FDBK]="FDBK",
    [PI_FM_WAVE]="WAVE",[PI_FM_DETUNE]="DET",[PI_FM_MODLVL]="MOD",[PI_FM_4OP]="FOCT",
    [PI_NZ_TYPE]="TYPE",[PI_NZ_LEVEL]="LVL",[PI_NZ_LPCUT]="LPF",[PI_NZ_TONE]="TONE",
    [PI_MIX_VA]="VA",[PI_MIX_FM]="FM",[PI_MIX_NZ]="NZ",[PI_MIX_COMBINE]="COMB",
    [PI_MIX_CAMT]="AMT",[PI_MIX_DRIVE]="DRV",[PI_MIX_WIDTH]="CRSH",[PI_MIX_MASTER]="MST",
    [PI_FLT_TYPE]="TYPE",[PI_FLT_CUT]="CUT",[PI_FLT_RESO]="RESO",[PI_FLT_KEYTRK]="KEY",
    [PI_FLT_FEGD]="ENV",[PI_FLT_LFORATE]="LRT",[PI_FLT_LFOD]="LDEP",[PI_FLT_C2D]="CDEC",
    [PI_AEG_A]="ATK",[PI_AEG_D]="DEC",[PI_AEG_S]="SUS",[PI_AEG_R]="REL",
    [PI_FEG_A]="ATK",[PI_FEG_D]="DEC",[PI_FEG_S]="SUS",[PI_FEG_R]="REL",
    [PI_MEG_A]="ATK",[PI_MEG_D]="DEC",[PI_MEG_S]="SUS",[PI_MEG_R]="REL",
    [PI_AEG_DEPTH]="DEP",[PI_FEG_DEPTH]="DEP",[PI_MEG_DEPTH]="DEP",[PI_ENV_VEL]="VEL",
    [PI_PLFO_WAVE]="WAVE",[PI_PLFO_RATE]="RATE",[PI_PLFO_DEPTH]="DEP",[PI_PLFO_DEST]="DEST",
    [PI_ALFO_WAVE]="WAVE",[PI_ALFO_RATE]="RATE",[PI_ALFO_DEPTH]="DEP",[PI_ALFO_DEST]="DEST",
    [PI_FLFO_WAVE]="WAVE",[PI_FLFO_RATE]="RATE",[PI_FLFO_DEPTH]="DEP",[PI_FLFO_DEST]="DEST",[PI_OCT]="OCT",
    [PI_MLFO_WAVE]="WAVE",[PI_MLFO_RATE]="RATE",[PI_MLFO_DEPTH]="DEP",[PI_MLFO_DEST]="DEST",[PI_OSC2_ENG]="ENG",
    [PI_VEC_A]="A",[PI_VEC_B]="B",[PI_VEC_C]="C",[PI_VEC_D]="D",
    [PI_VEC_X]="X",[PI_VEC_Y]="Y",[PI_VEC_MODE]="MODE",
    [PI_RND_PITCH]="PTCH",[PI_RND_SECS]="LEN",[PI_RND_NAME]="QUAL",
    [PI_VEC_XDEPTH]="XDEP",[PI_VEC_XRATE]="XRAT",[PI_VEC_YDEPTH]="YDEP",[PI_VEC_YRATE]="YRAT",
    [PI_VEC_XWAVE]="XWAV",[PI_VEC_YWAVE]="YWAV",
    [PI_RND_MS]="MS",
};

const pmeta_t PMETA[ST_NPARAM] = {
    [PI_VA_WAVE]={K_ENUM,0},[PI_VA_STACK]={K_ENUM,1},[PI_VA_DETUNE]={K_CENTS,0},[PI_VA_LEVEL]={K_PCT,0},
    [PI_VA_PULSEW]={K_PCT,0},[PI_VA_SYNC]={K_PCT,0},[PI_VA_SUB]={K_PCT,0},[PI_VA_DROP]={K_PCT,0},
    [PI_FM_RATIO]={K_ENUM,2},[PI_FM_INDEX]={K_TENTHS,0},[PI_FM_LEVEL]={K_PCT,0},[PI_FM_FDBK]={K_PCT,0},
    [PI_FM_WAVE]={K_ENUM,7},[PI_FM_DETUNE]={K_CENTS,0},[PI_FM_MODLVL]={K_PCT,0},[PI_FM_4OP]={K_ENUM,13},
    [PI_NZ_TYPE]={K_ENUM,3},[PI_NZ_LEVEL]={K_PCT,0},[PI_NZ_LPCUT]={K_HZ,0},[PI_NZ_TONE]={K_PCT,0},
    [PI_MIX_VA]={K_PCT,0},[PI_MIX_FM]={K_PCT,0},[PI_MIX_NZ]={K_PCT,0},[PI_MIX_COMBINE]={K_ENUM,5},
    [PI_MIX_CAMT]={K_PCT,0},[PI_MIX_DRIVE]={K_PCT,0},[PI_MIX_WIDTH]={K_PCT,0},[PI_MIX_MASTER]={K_PCT,0},
    [PI_FLT_TYPE]={K_ENUM,4},[PI_FLT_CUT]={K_HZ,0},[PI_FLT_RESO]={K_Q,0},[PI_FLT_KEYTRK]={K_PCT,0},
    [PI_FLT_FEGD]={K_SIGNED,0},[PI_FLT_LFORATE]={K_LFORATE,0},[PI_FLT_LFOD]={K_PCT,0},[PI_FLT_C2D]={K_PCT,0},
    [PI_AEG_A]={K_MS,124},[PI_AEG_D]={K_MS,248},[PI_AEG_S]={K_PCT,0},[PI_AEG_R]={K_MS,248},
    [PI_FEG_A]={K_MS,124},[PI_FEG_D]={K_MS,248},[PI_FEG_S]={K_PCT,0},[PI_FEG_R]={K_MS,248},
    [PI_MEG_A]={K_MS,124},[PI_MEG_D]={K_MS,248},[PI_MEG_S]={K_PCT,0},[PI_MEG_R]={K_MS,248},
    [PI_AEG_DEPTH]={K_SIGNED,0},[PI_FEG_DEPTH]={K_SIGNED,0},[PI_MEG_DEPTH]={K_SIGNED,0},[PI_ENV_VEL]={K_PCT,0},
    [PI_PLFO_WAVE]={K_ENUM,6},[PI_PLFO_RATE]={K_LFORATE,0},[PI_PLFO_DEPTH]={K_PCT,0},[PI_PLFO_DEST]={K_ENUM,8},
    [PI_ALFO_WAVE]={K_ENUM,6},[PI_ALFO_RATE]={K_LFORATE,0},[PI_ALFO_DEPTH]={K_PCT,0},[PI_ALFO_DEST]={K_ENUM,8},
    [PI_FLFO_WAVE]={K_ENUM,6},[PI_FLFO_RATE]={K_LFORATE,0},[PI_FLFO_DEPTH]={K_PCT,0},[PI_FLFO_DEST]={K_ENUM,8},[PI_OCT]={K_ENUM,11},
    [PI_MLFO_WAVE]={K_ENUM,6},[PI_MLFO_RATE]={K_LFORATE,0},[PI_MLFO_DEPTH]={K_PCT,0},[PI_MLFO_DEST]={K_ENUM,8},
    [PI_OSC2_ENG]={K_ENUM,16},
    [PI_VEC_A]={K_SLOT,0},[PI_VEC_B]={K_SLOT,0},[PI_VEC_C]={K_SLOT,0},[PI_VEC_D]={K_SLOT,0},
    [PI_VEC_X]={K_PCT,0},[PI_VEC_Y]={K_PCT,0},[PI_VEC_MODE]={K_ENUM,9},
    [PI_RND_PITCH]={K_NOTE,0},[PI_RND_SECS]={K_SEC,0},[PI_RND_NAME]={K_ENUM,10},
    [PI_VEC_XDEPTH]={K_SIGNED,0},[PI_VEC_XRATE]={K_LFORATE,0},
    [PI_VEC_YDEPTH]={K_SIGNED,0},[PI_VEC_YRATE]={K_LFORATE,0},
    [PI_VEC_XWAVE]={K_ENUM,12},[PI_VEC_YWAVE]={K_ENUM,12},
    [PI_RND_MS]={K_CSEC,0},
};

/* enum tables keyed by PMETA.arg (engine truth, macro_synth.h) */
static const char *const N_WAVE[] = {"SAW", "PULS", "TRI", "SINE"};
static const char *const N_STACK[] = {"1", "2", "3", "7"};
static const char *const N_RATIO[] = {"x1", "x2", "x3"};
static const char *const N_NZT[] = {"WHT", "DRK"};
static const char *const N_FILT[] = {"LP12", "LP24", "BP12", "BP24", "HP12", "HP24", "NTCH", "PEAK", "LADR"};
static const char *const N_COMB[] = {"SUM", "FOLD", "RING", "AMIX", "XOR", "SYNC", "GATE", "FLIP", "WARP"};
static const char *const N_LFOW[] = {"SIN", "TRI", "SAW", "SQR", "S&H"};
static const char *const N_FMW[] = {"SIN", "SQR"};
static const char *const N_DEST[] = {"PIT", "AMP", "CUT", "MRPH"};

static const char *const N_MODE[] = {"MORPH", "XFADE"};
static const char *const N_QUAL[] = {"HI", "MID", "LOFI"};
static const char *const N_OCT[] = {"-3", "-2", "-1", "0", "+1", "+2", "+3"};

static const char *const N_FOCT[] = {"0", "+1", "+2", "-1", "-2"};
static const char *const N_VECW[] = {"SIN", "TRI", "SAW", "RND"};

static const char *const N_WVMODE[] = {"XFAD", "SPEC", "PM", "FM", "RING", "SYNC", "FOLD", "XOR"};
static const char *const N_ENG[] = {"FM", "WV", "CHIP"};
static const char *const N_CHMODE[] = {"PULS", "WAVE", "NOIS", "POKY"};
static const char *N_WVW[WV_N_WAVES]; /* filled from the bank on first use */
static const char *N_CHW[CHIP_N_WAVES]; /* same, from the chip wave set */

static const struct { const char *const *n; u8 maxv; } ENUMS[19] = {
    {N_WAVE, 3}, {N_STACK, 3}, {N_RATIO, 2}, {N_NZT, 1}, {N_FILT, 8},
    {N_COMB, 8}, {N_LFOW, 4}, {N_FMW, 1}, {N_DEST, 3},
    {N_MODE, 1}, {N_QUAL, 2}, {N_OCT, 6}, {N_VECW, 3}, {N_FOCT, 4},
    {N_WVW, WV_N_WAVES - 1}, {N_WVMODE, 7}, {N_ENG, 2}, {N_CHMODE, 3},
    {N_CHW, CHIP_N_WAVES - 1},
};

/* The OSC2 page bytes mean something else in WV mode: labels, kinds and ranges follow. */
static u8 wv_on(void) { return ms_cfg.osc2_engine == MS_OSC2_WV; }
static u8 chip_on(void) { return ms_cfg.osc2_engine == MS_OSC2_CHIP; }

static pmeta_t pmeta_for(int pi, u8 engine)
{
    pmeta_t m = PMETA[pi];

    if (engine == MS_OSC2_WV) {
        if (pi == PI_FM_RATIO || pi == PI_FM_WAVE) { m.kind = K_ENUM; m.arg = 14; }
        else if (pi == PI_FM_MODLVL) { m.kind = K_ENUM; m.arg = 15; }
        else if (pi == PI_FM_INDEX) { m.kind = K_PCT; m.arg = 0; }
    } else if (engine == MS_OSC2_CHIP) {
        if (pi == PI_FM_RATIO) { m.kind = K_ENUM; m.arg = 18; }
        else if (pi == PI_FM_MODLVL) { m.kind = K_ENUM; m.arg = 17; }
        else if (pi == PI_FM_WAVE || pi == PI_FM_INDEX) { m.kind = K_PCT; m.arg = 0; }
    }
    return m;
}

static pmeta_t pmeta_of(int pi) { return pmeta_for(pi, ms_cfg.osc2_engine); }

/* Knob label: WV renames the OSC2 knobs, and the MIX row follows the engine. */
const char *synth_plab(int pi)
{
    static const char wv[ST_NPARAM][5] = {
        [PI_FM_RATIO]="WAVA",[PI_FM_INDEX]="MORF",[PI_FM_FDBK]="WARP",[PI_FM_WAVE]="WAVB",
        [PI_FM_DETUNE]="DET",[PI_FM_MODLVL]="MODE",[PI_FM_4OP]="OCTB",[PI_MIX_FM]="WV",
    };

    static const char chip[ST_NPARAM][5] = {
        [PI_FM_RATIO]="WAVE",[PI_FM_INDEX]="CRSH",[PI_FM_FDBK]="DUTY",[PI_FM_WAVE]="LFSR",
        [PI_FM_DETUNE]="DET",[PI_FM_MODLVL]="MODE",[PI_FM_4OP]="OCTB",[PI_MIX_FM]="CHIP",
    };

    if (pi < 0 || pi >= (int)ST_NPARAM) return "";
    if (chip_on() && chip[pi][0]) return chip[pi];
    if (wv_on() && wv[pi][0]) return wv[pi];
    return PLAB[pi];
}

void synth_val_text(char *s, int pi, u8 v)
{
    Knob k;
    u8 kind;
    pmeta_t pm;
    u32 w;

    s[0] = 0;
    if (pi < 0 || pi >= (int)ST_NPARAM) return;
    for (w = 0; w < WV_N_WAVES; w++) {
        N_WVW[w] = wv_bank_name(w);
    }
    for (w = 0; w < CHIP_N_WAVES; w++) {
        N_CHW[w] = chip_wave_name(w);
    }
    pm = pmeta_of(pi);
    kind = pm.kind;
    k.label = 0; k.idx = (u8)pi; k.kind = kind; k.maxv = 127; k.minv = 0;
    k.ms_scale = 0; k.names = 0;
    if (kind == K_ENUM) {
        u8 a = pm.arg;
        k.names = ENUMS[a].n;
        k.maxv = ENUMS[a].maxv;
        if (v > k.maxv) v = k.maxv;
    } else if (kind == K_MS) {
        k.ms_scale = pm.arg;
    }
    fmt_value(&k, v, s);
}

/* A knob the current wave, combine or CHIP mode does not read is unused. */
u8 synth_pused(int pi)
{
    u8 mode;

    if (pi == PI_VA_PULSEW) return ms_cfg.va_wave == 1u; /* only PULS has a width */
    if (pi == PI_VA_SYNC) /* SYNC forces the sync on, WARP skips it */
        return ms_cfg.mix_combine != MS_COMBINE_SYNC && ms_cfg.mix_combine != MS_COMBINE_WARP;
    if (!chip_on()) return 1;
    mode = (u8)chip_mode_of(ms_cfg.chip_mode);
    if (pi == PI_FM_RATIO) return mode == CHIP_WAVE;
    if (pi == PI_FM_FDBK) return mode == CHIP_PULSE;
    if (pi == PI_FM_WAVE) return mode == CHIP_NOISE || mode == CHIP_POKEY;
    return 1;
}

u8 synth_pmax(int pi)
{
    u8 k;

    if (pi < 0 || pi >= (int)ST_NPARAM) return 0; /* B-m6 */
    k = pmeta_of(pi).kind;

    if (k == K_ENUM) return ENUMS[pmeta_of(pi).arg].maxv;
    if (k == K_SLOT) return PF_PICKS - 1u;
    if (k == K_ONOFF) return 1;
    if (k == K_CSEC) return MS_LEN_MS_MAX;
    return 127;
}

/* Stepped under a given OSC2 engine: MORPH blends corners whose engine is not the edited one's. */
u8 synth_stepped_for(int pi, u8 engine)
{
    u8 k;

    if (pi < 0 || pi >= (int)ST_NPARAM) return 0;
    k = pmeta_for(pi, engine).kind;

    return k == K_ENUM || k == K_ONOFF;
}

u8 synth_is_stepped(int pi) { return synth_stepped_for(pi, ms_cfg.osc2_engine); }

/* Kind of a param under the live engine (MODE steps by one in WV, not by acceleration). */
u8 synth_pkind(int pi)
{
    if (pi < 0 || pi >= (int)ST_NPARAM) return 0;
    return pmeta_of(pi).kind;
}
