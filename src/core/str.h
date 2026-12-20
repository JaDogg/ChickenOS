/* String, path, and knob value formatting. */
#ifndef CHICKEN_STR_H
#define CHICKEN_STR_H

#include "core/types.h"

typedef enum {
    K_NUM = 0,
    K_PCT,
    K_CENTS,
    K_HZ,
    K_MS,
    K_ENUM,
    K_ONOFF,
    K_NOTE,
    K_SEC,
    K_SIGNED,
    K_Q,
    K_TENTHS,
    K_SLOT,
    K_LFORATE
} KKind;

typedef struct {
    const char *label;
    u8 idx;
    u8 kind;
    u8 maxv;
    u8 minv;
    u8 ms_scale; /* K_MS: 124 attack, 248 decay/release */
    const char *const *names;
} Knob;

typedef enum {
    PIC_OSC = 0,
    PIC_FM,
    PIC_NOISE,
    PIC_MIX,
    PIC_FILTER,
    PIC_ENV,
    PIC_LFO,
    PIC_OUT,
    PIC_INFO,
    PIC_NONE
} PicId;

typedef enum {
    ACT_NONE = 0,
    ACT_SAVE,
    ACT_LOAD,
    ACT_BREED,
    ACT_MUTATE,
    ACT_RENDER
} UiAct;

typedef struct {
    const char *hint;
    u8 pic;
    u8 act;
    u8 n;
    Knob k[4];
} SubPage;

#define IDX_NONE 0xFFu

/* MS_PARAM() indices (ms_param_offsets order in synth_config.c). */
enum {
    PI_VA_WAVE = 0,
    PI_VA_STACK,
    PI_VA_DETUNE,
    PI_VA_LEVEL,
    PI_VA_PULSEW,
    PI_VA_SYNC,
    PI_VA_SUB,
    PI_VA_DROP,
    PI_FM_RATIO,
    PI_FM_INDEX,
    PI_FM_LEVEL,
    PI_FM_FDBK,
    PI_FM_WAVE,
    PI_FM_DETUNE,
    PI_FM_MODLVL,
    PI_FM_4OP,
    PI_NZ_TYPE,
    PI_NZ_LEVEL,
    PI_NZ_LPCUT,
    PI_NZ_TONE,
    PI_MIX_VA,
    PI_MIX_FM,
    PI_MIX_NZ,
    PI_MIX_COMBINE,
    PI_MIX_CAMT,
    PI_MIX_DRIVE,
    PI_MIX_WIDTH,
    PI_MIX_MASTER,
    PI_FLT_TYPE,
    PI_FLT_CUT,
    PI_FLT_RESO,
    PI_FLT_KEYTRK,
    PI_FLT_FEGD,
    PI_FLT_LFORATE,
    PI_FLT_LFOD,
    PI_FLT_C2D,
    PI_AEG_A,
    PI_AEG_D,
    PI_AEG_S,
    PI_AEG_R,
    PI_FEG_A,
    PI_FEG_D,
    PI_FEG_S,
    PI_FEG_R,
    PI_MEG_A,
    PI_MEG_D,
    PI_MEG_S,
    PI_MEG_R,
    PI_AEG_DEPTH,
    PI_FEG_DEPTH,
    PI_MEG_DEPTH,
    PI_ENV_VEL,
    PI_PLFO_WAVE,
    PI_PLFO_RATE,
    PI_PLFO_DEPTH,
    PI_PLFO_DEST,
    PI_ALFO_WAVE,
    PI_ALFO_RATE,
    PI_ALFO_DEPTH,
    PI_ALFO_DEST,
    PI_FLFO_WAVE,
    PI_FLFO_RATE,
    PI_FLFO_DEPTH,
    PI_FLFO_DEST,
    PI_MLFO_WAVE, PI_MLFO_RATE, PI_MLFO_DEPTH, PI_MLFO_DEST,
    PI_OCT,
    PI_OSC2_ENG,
    PI_DNA_SAVE,
    PI_DNA_LOAD,
    PI_DNA_BRDA,
    PI_DNA_BRDB,
    PI_DNA_MUTATE,
    PI_DNA_EVOLVE,
    PI_DNA_SEED,
    PI_RND_PITCH,
    PI_RND_SECS,
    PI_RND_NAME,
    PI_VEC_XDEPTH,
    PI_VEC_XRATE,
    PI_VEC_YDEPTH,
    PI_VEC_YRATE,
    PI_VEC_XWAVE, PI_VEC_YWAVE
};

void fmt_value(const Knob *kn, u8 v, char *out);
void fmt_hz_knob(u8 v, char *out);
u32 fmt_hz_u32(u8 v);
void ui_str_copy(char *d, const char *s);
void ui_str_append(char *d, const char *s);
u32 str_len(const char *s);
void str_append_lim(char *d, const char *s, char *end);
void str_append_n(char *d, const char *s, u32 max);
void str_append_u32(char *d, u32 v);
void str_append_hex(char *d, u32 v);
void str_put_u3(char *dst, u32 v);
void str_path_build(char *out, const char *prefix, const char *name, const char *ext);
void str_path_build_trim(char *out, const char *prefix, const char *name,
                         u32 min_keep, const char *ext);
void str_path_join(char *out, const char *prefix, const char *rest);

#endif