/* LFO waveform and mixer-level graphs for the synth UI. */
#include "ui_pic.h"

static int soft(int x, int drv)
{
    int g = 1 + drv / 16;
    int v = x * g;

    if (v > 15) v = 15 - 15 * 15 / (v + 15) + 7;
    if (v < -15) v = -(15 - 15 * 15 / (-v + 15) + 7);
    return ui_iclamp(v, -15, 15);
}

static void vmeter(int x, u8 val, u8 g)
{
    int h = (int)val * (GY1 - GY0) / 127;

    gfx_rect(x, GY0, 10, GY1 - GY0 + 1, G_FRAME);
    if (h > 0) {
        gfx_fill(x + 1, GY1 - h, 8, h, g);
    }
}

void pic_lfo(const u8 *c, int base_pi)
{
    int wave = enum_idx(E_LFOWAVE, c[base_pi]);
    int cyc  = 1 + c[base_pi + 1] * 7 / 127;
    int dep  = base_pi == PI_FLFO_WAVE ? c[PI_FLT_LFOD] : c[base_pi + 2];
    int amp  = dep * 22 / 127;
    int x, prev = GMID;
    u32 sh = 0x1234567;

    graph_frame();
    for (x = 0; x < 124; x++) {
        int ph = (x * cyc * 256 / 124) & 255, v;

        if (wave == 4) {
            if ((ph & 0x3F) == 0 || x == 0) {
                sh ^= sh << 13;
                sh ^= sh >> 17;
                sh ^= sh << 5;
            }
            v = (int)(sh & 255) - 128;
        } else {
            v = osc_sample(wave == 3 ? 1 : wave == 1 ? 2 : wave == 2 ? 0 : 3, ph, 64);
        }
        {
            int y = GMID - v * amp / 127;
            if (x) {
                gfx_line(GX0 + x - 1, prev, GX0 + x, y, G_HI);
            }
            prev = y;
        }
    }
}

void pic_mix(const u8 *c)
{
    int px, prev_y = 45;
    int drv = c[PI_MIX_DRIVE];

    vmeter(10, c[PI_MIX_VA], G_MID);
    vmeter(30, c[PI_MIX_FM], G_MID);
    vmeter(50, c[PI_MIX_NZ], G_MID);
    vmeter(72, c[PI_MIX_MASTER], G_HI);

    gfx_rect(92, 30, 30, 30, G_FRAME);
    for (px = 0; px < 30; px++) {
        int xin = px * 30 / 29 - 15;
        int y = 45 - soft(xin, drv);

        if (px) {
            gfx_line(92 + px - 1, prev_y, 92 + px, y, G_HI);
        }
        prev_y = y;
    }
}