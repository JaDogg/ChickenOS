#ifndef UI_MACROS_H
#define UI_MACROS_H

#include "ui_fmt.h"
#include "ui_presets.h"
#include "macro_synth.h"

#define MAC_COUNT 4u
#define NP 0xFFu

typedef struct { u8 pi, lo, hi; } macro_tgt_t;
typedef struct { char name[6]; macro_tgt_t t[3]; } macro_t;
typedef struct { macro_t m[4]; } macro_set_t;

extern u8 mac_val[MAC_COUNT];

const macro_set_t *macro_cur_set(void);
void macro_apply(int m, u8 v);
void macro_on_preset_load(u8 preset_id);

#endif