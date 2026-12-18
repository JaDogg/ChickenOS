/* Greyscale drawing into the stock 128x128 display buffer. */
#include "ui_gfx.h"

#ifdef UI_HOST
u8 ui_fb[8192];
#endif

void gfx_px(int x, int y, u8 g)
{
    u32 i;
    u8 b;
    volatile u8 *fb = GFX_FB;

    if ((unsigned)x > 127u || (unsigned)y > 127u) {
        return;
    }
    i = 128u * ((u32)y >> 1) + 64u * ((u32)x & 1u) + ((u32)x >> 1);
    b = fb[i];
    if (y & 1) {
        fb[i] = (u8)((b & 0x0Fu) | (g << 4));
    } else {
        fb[i] = (u8)((b & 0xF0u) | (g & 0x0Fu));
    }
}

void gfx_hline(int x0, int x1, int y, u8 g)
{
    if (x0 > x1) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    for (; x0 <= x1; x0++) {
        gfx_px(x0, y, g);
    }
}

void gfx_vline(int x, int y0, int y1, u8 g)
{
    if (y0 > y1) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    for (; y0 <= y1; y0++) {
        gfx_px(x, y0, g);
    }
}

void gfx_fill(int x, int y, int w, int h, u8 g)
{
    int j;
    if (w <= 0 || h <= 0) {
        return;
    }
    for (j = 0; j < h; j++) {
        gfx_hline(x, x + w - 1, y + j, g);
    }
}

void gfx_rect(int x, int y, int w, int h, u8 g)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    gfx_hline(x, x + w - 1, y, g);
    gfx_hline(x, x + w - 1, y + h - 1, g);
    gfx_vline(x, y, y + h - 1, g);
    gfx_vline(x + w - 1, y, y + h - 1, g);
}

void gfx_line(int x0, int y0, int x1, int y1, u8 g)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        gfx_px(x0, y0, g);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        {
            int e2 = err << 1;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }
}

void gfx_dots_h(int x0, int x1, int y, u8 g)
{
    int x;
    if (x0 > x1) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    for (x = x0; x <= x1; x += 2) {
        gfx_px(x, y, g);
    }
}