/* Filter magnitude response graph for the synth UI. */
#include "ui_pic.h"

static int iabs(int x)
{
    return x < 0 ? -x : x;
}


/* x 0..123 log freq; cx = cutoff x; r = reso 0..127 → peak px. returns y offset 0..48 below top */
static int lp_shape(int x, int cx, int r, int poles)
{
    int d = x - cx;                       /* px, ~ 1 octave per 12 px */
    int peak = r * 14 / 127;              /* resonance bump height px */
    if (d < -12) return 10;               /* passband at y = GY0+10 */
    if (d < 0)  return 10 - peak * (12 + d) / 12;
    if (d < 4)  return 10 - peak + (peak * d) / 4;
    return 10 + (d - 4) * (poles == 4 ? 4 : 2);   /* 24 vs 12 dB/oct slope */
}

void pic_filter(const u8 *c)
{
    int x, prev = 0, type = enum_idx(E_FLT, c[PI_FLT_TYPE]);
    int cx = c[PI_FLT_CUT] * 123 / 127, r = c[PI_FLT_RESO];
    graph_frame();
    /* octave grid: 100, 1k, 10k → x via same map as HZ_TAB index */
    gfx_vline(GX0 + hz_to_x(100),   GY0, GY1, G_GRID);
    gfx_vline(GX0 + hz_to_x(1000),  GY0, GY1, G_GRID);
    gfx_vline(GX0 + hz_to_x(10000), GY0, GY1, G_GRID);
    for (x = 0; x < 124; x++) {
        int y;
        int pl = (type & 1) ? 4 : 2;
        switch (type >> 1) {
        case 0: y = lp_shape(x, cx, r, pl); break;
        case 1: y = (x < cx) ? lp_shape(123 - x, 123 - cx, r, pl) : lp_shape(x, cx, r, pl); break; /* BP */
        case 2: y = lp_shape(123 - x, 123 - cx, r, pl); break;           /* HP = mirror */
        case 4: /* ladder: LP24 with a resonant spike */
            y = lp_shape(x, cx, r, 4) - (iabs(x - cx) < 4 ? r / 24 : 0);
            break;
        default:
            if (type == 6) y = 10 + (iabs(x - cx) < 6 ? 30 - 5 * iabs(x - cx) : 0);   /* notch */
            else y = 10 - (iabs(x - cx) < 8 ? r * (8 - iabs(x - cx)) / 64 : 0);        /* peak */
            break;
        }
        y = GY0 + ui_iclamp(y, 0, GY1 - GY0);
        if (x) gfx_line(GX0 + x - 1, prev, GX0 + x, y, G_HI);
        prev = y;
    }
    gfx_vline(GX0 + cx, GY1 - 3, GY1, G_MID);          /* cutoff tick */
    /* page 2: show FEG depth as dim arrow from cx to cx+depth; LFO depth as dim ±band */
}