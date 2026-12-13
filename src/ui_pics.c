#include "macro_synth.h"
#include "ui_fmt.h"
#include "ui_gfx.h"
#include "ui_pics.h"

/* Picture area is y 16..74. Knob labels start at y 80. */
#define PIC_MID 45

static const signed char SIN_Q[33] = {
    0, 3, 6, 8, 11, 13, 15, 17, 19, 21, 22, 24, 25, 26, 27, 28, 28, 28, 28, 28,
    27, 26, 25, 24, 22, 21, 19, 17, 15, 13, 11, 8, 6
};

/* ph is 0..255. First half is the positive hump, second half its mirror. */
static int sin8(u32 ph)
{
    int v = SIN_Q[(ph & 127u) >> 2];
    return (ph & 128u) ? -v : v;
}

static int wave_y(u8 wave, u32 ph, u8 pw)
{
    u32 thr = ((u32)pw * 255u) >> 7;

    if (wave == MS_WAVE_PULSE) {
        return ph < thr ? 24 : -24;
    }
    if (wave == MS_WAVE_SAW) {
        return (int)(ph >> 3) - 16;
    }
    if (wave == MS_WAVE_TRI) {
        return ph < 128u ? (int)ph / 8 - 16 : 16 - (int)(ph - 128u) / 8;
    }
    return sin8(ph);
}

static int pic_y(int y)
{
    return y < 17 ? 17 : (y > 73 ? 73 : y);
}

/* fm = 0: plain wave. fm = 1..3: a sine whose phase is pushed by a second
 * sine at fm times the speed, as deep as the INDEX knob says. */
static void plot_wave(u8 wave, u8 pw, u8 g, u32 fm)
{
    int x;
    int px = 2;
    int py = PIC_MID;

    gfx_hline(2, 125, PIC_MID, 3);
    for (x = 0; x <= 120; x += 2) {
        u32 ph = ((u32)x * 17u >> 2) & 255u;
        int y;

        if (fm) {
            ph = (ph + (u32)(sin8((ph * fm) & 255u) * (int)ms_cfg.fm_index / 11)) & 255u;
        }
        y = pic_y(PIC_MID - wave_y(wave, ph, pw));
        gfx_line(px, py, x + 2, y, g);
        px = x + 2;
        py = y;
    }
}

/* One tall bar sitting above knob column col, so it lines up with its knob. */
static void bar(int col, u8 val, const char *name, UiTextFn text, void *canvas)
{
    int x = 2 + col * 32;
    int h = ((int)val * 44) >> 7;

    gfx_rect(x + 2, 16, 24, 48, 4);
    gfx_fill(x + 3, 63 - h, 22, h, 12);
    if (text && name) {
        text(canvas, name, x + 2, 65, 8);
    }
}

static void pic_dna(const u8 *slot_used, u8 sub)
{
    u32 i;
    u8 sel = sub == 0u ? ms_cfg.dna_load : ms_cfg.dna_save;
    u8 other = 0xFFu;

    if (sub == 2u) {
        sel = ms_cfg.dna_brda;
        other = ms_cfg.dna_brdb;
    }
    for (i = 0; i < 8u; i++) {
        int x = 6 + (int)(i & 3u) * 30;
        int y = 18 + (int)(i >> 2) * 26;
        u8 g = (slot_used && slot_used[i]) ? 10 : 4;

        if (i == sel || i == other) {
            g = 15;
            gfx_rect(x + 1, y + 1, 24, 18, 15);
        }
        gfx_rect(x, y, 26, 20, g);
    }
}

static void pic_out(UiTextFn text, void *canvas)
{
    u32 frac = 0;
    u32 tot = ms_render.frames_total;
    static const Knob k_note = {"P", PI_RND_PITCH, K_NOTE, 127, 0, 0, 0};
    char note[8];

    if (tot != 0u) {
        frac = (ms_render.frame_in_file * 110u) / tot;
    }
    gfx_rect(6, 58, 112, 6, 4);
    if (frac > 0u) {
        gfx_fill(7, 59, (int)frac, 4, 12);
    }
    if (text) {
        fmt_value(&k_note, ms_cfg.rnd_pitch, note);
        text(canvas, note, 6, 24, 15);
        text(canvas, ms_render.filename, 6, 38, 8);
    }
}

void ui_draw_picture(u8 pic, u8 sub, const u8 *slot_used, UiTextFn text, void *canvas)
{
    switch (pic) {
    case PIC_OSC:
        plot_wave(ms_cfg.va_wave, ms_cfg.va_pulsew, 15, 0);
        break;
    case PIC_FM:
        plot_wave(MS_WAVE_SINE, 64, 15, (u32)ms_cfg.fm_ratio + 1u);
        break;
    case PIC_NOISE:
        bar(1, ms_cfg.nz_lpcut, 0, text, canvas);
        bar(2, ms_cfg.mix_nz, 0, text, canvas);
        break;
    case PIC_DNA:
        pic_dna(slot_used, sub);
        break;
    case PIC_OUT:
        pic_out(text, canvas);
        break;
    default:
        break;
    }
}
