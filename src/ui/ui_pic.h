/* Parameter-graph helpers and pic_* draw declarations for the synth UI. */
#ifndef UI_PIC_H
#define UI_PIC_H
#include "ui_gfx.h"
#include "core/str.h"
#include "ui_style.h"

#define GX0 2
#define GX1 125
#define GY0 14
#define GY1 74
#define GMID ((GY0 + GY1) / 2)

/* shared helpers (impl: ui_pic.c, S2/S3) */
void graph_frame(void);
int  osc_sample(int wave, int ph, int pw);     /* ph 0..255 -> -127..127 */
unsigned ms_param_ms(int pi, int v);
int  enum_idx(int tbl, int v);                 /* raw value -> enum index */
int  hz_to_x(unsigned hz);                     /* 0..123 */
enum { E_VAWAVE, E_FLT, E_LFOWAVE, E_COMBINE };

/* pictures */
void pic_env(const u8 *c, int a_pi, int focus_col);
void pic_filter(const u8 *c);
void pic_lfo(const u8 *c, int base_pi);
void pic_mix(const u8 *c);
#endif
