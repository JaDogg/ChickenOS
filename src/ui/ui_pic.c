/* Graph frame, osc samples, and ms/enum helpers for parameter pictures. */
#include "ui_pic.h"
#include "ui_synth_tab.h"

void graph_frame(void)
{
    gfx_rect(GX0 - 1, GY0 - 1, GX1 - GX0 + 3, GY1 - GY0 + 3, G_FRAME);
    gfx_dots_h(GX0, GX1, GMID, G_GRID);
}

/* quarter-ish sine hump, ±28, 32 steps over 0..127 phase (same table as ui_pics.c) */
static const u8 SIN_Q2[32] = {
    0, 3, 6, 8, 11, 13, 15, 17, 19, 21, 22, 24, 25, 26, 27, 28,
    28, 28, 28, 28, 27, 26, 25, 24, 22, 21, 19, 17, 15, 13, 11, 8
};

static int sin8b(int ph)
{
    int v = SIN_Q2[(ph & 127) >> 2];
    return (ph & 128) ? -v : v;
}

int osc_sample(int wave, int ph, int pw)
{
    ph &= 255;
    switch (wave) {
    case 0: return 127 - ph;
    case 1: return ph < 128 + (pw - 64) ? 127 : -127;
    case 2: return ph < 128 ? -127 + 2 * ph : 383 - 2 * ph;
    default: return sin8b(ph) * 127 / 28;
    }
}

unsigned ms_param_ms(int pi, int v)
{
    unsigned sc = PMETA[pi].arg ? PMETA[pi].arg : 124u;
    return (unsigned)v * (unsigned)v * sc / 1000u;
}

int enum_idx(int tbl, int v)
{
    static const u8 MAXV[4] = { 3, 7, 4, 8 };
    if (v < 0) v = 0;
    if (v > MAXV[tbl & 3]) v = MAXV[tbl & 3];
    return v;
}

int hz_to_x(unsigned hz)
{
    int i;
    for (i = 0; i < 64; i++)
        if (fmt_hz_u32((u8)(i * 2)) >= hz) break;
    if (i > 63) i = 63;
    return i * 2 * 123 / 127;
}
