/* ADSR envelope graph in the synth picture area. */
#include "ui_pic.h"

static int iabs(int x) { return x < 0 ? -x : x; }

/* times in ms from ms_param_ms; draw log-ish so short times still visible */
static int t_px(unsigned ms) { int p = 0; while (ms > 1 && p < 40) { ms = ms * 3 / 4; p++; } return ui_iclamp(p, 0, 40); } /* ≈ log, ≤40 */

void pic_env(const u8 *c, int a_pi, int focus_col)
{
    int xa = t_px(ms_param_ms(a_pi, c[a_pi]));
    int xd = t_px(ms_param_ms(a_pi + 1, c[a_pi + 1]));
    int xr = t_px(ms_param_ms(a_pi + 3, c[a_pi + 3]));
    int ys = GY1 - (c[a_pi + 2] * (GY1 - GY0 - 4) / 127);
    int x0 = GX0, x1 = x0 + iabs(xa), x2 = x1 + iabs(xd), x3 = GX1 - iabs(xr) - 1, x4 = GX1 - 1;
    if (x2 > x4 - 9) x2 = x4 - 9;                          /* keep the plateau on screen */
    if (x1 > x2) x1 = x2;
    if (x3 < x2 + 8) x3 = x2 + 8;                          /* sustain plateau min 8 px */
    graph_frame();
    gfx_line(x0, GY1, x1, GY0 + 2, focus_col == 0 ? G_HI : G_MID);
    gfx_line(x1, GY0 + 2, x2, ys,  focus_col == 1 ? G_HI : G_MID);
    gfx_line(x2, ys, x3, ys,       focus_col == 2 ? G_HI : G_MID);
    gfx_line(x3, ys, x4, GY1,      focus_col == 3 ? G_HI : G_MID);
    /* node dots */
    gfx_fill(x1 - 1, GY0 + 1, 3, 3, G_HI); gfx_fill(x2 - 1, ys - 1, 3, 3, G_HI);
    gfx_fill(x3 - 1, ys - 1, 3, 3, G_HI);
    /* gate-off marker */
    gfx_vline(x3, GY0, GY1, G_GRID);
}