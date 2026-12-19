/* Greyscale framebuffer address and pixel drawing primitives. */
#ifndef UI_GFX_H
#define UI_GFX_H

#include "core/types.h"
#include "core/stock.h"

static inline int ui_iclamp(int v, int lo, int hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

#ifdef UI_HOST
extern u8 ui_fb[8192];
#define GFX_FB ui_fb
#else
#define GFX_FB ((volatile u8 *)GFX_FB_ADDR)
#endif

void gfx_px(int x, int y, u8 g);
void gfx_hline(int x0, int x1, int y, u8 g);
void gfx_vline(int x, int y0, int y1, u8 g);
void gfx_rect(int x, int y, int w, int h, u8 g);
void gfx_fill(int x, int y, int w, int h, u8 g);
void gfx_line(int x0, int y0, int x1, int y1, u8 g);
void gfx_dots_h(int x0, int x1, int y, u8 g);

#endif