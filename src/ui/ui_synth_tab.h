/* Synth tab/page/param tables and parameter metadata API. */
#ifndef UI_SYNTH_TAB_H
#define UI_SYNTH_TAB_H
#include "core/str.h"

#define ST_NP 0xFFu
#define ST_NTAB 12u
#define ST_NPARAM 86u
#define ST_VEC_PRESET_PAGE 4u /* VECTOR tab: engine presets list */

/* tab picture ids (distinct from legacy PIC_*) */
enum {
    SPIC_VEC, SPIC_OSC, SPIC_FM, SPIC_NOISE, SPIC_MIX, SPIC_FILTER,
    SPIC_ENV_A, SPIC_ENV_F, SPIC_ENV_M, SPIC_LFO, SPIC_OUT, SPIC_PRE
};

typedef struct {
    const char *name;
    u8 npage, pic;
    u8 pi[5][4];
} stab_t;

typedef struct { u8 kind, arg; } pmeta_t;

extern const stab_t STABS[ST_NTAB];
extern const char PLAB[ST_NPARAM][5];
extern const pmeta_t PMETA[ST_NPARAM];
u8 synth_pmax(int pi);
u8 synth_pkind(int pi);
u8 synth_is_stepped(int pi);
u8 synth_stepped_for(int pi, u8 engine);
u8 synth_pused(int pi); /* 0: the knob does nothing with the current engine/mode */
const char *synth_plab(int pi);
void synth_val_text(char *s, int pi, u8 v);
#endif
