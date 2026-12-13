#ifndef UI_GFX_H
#define UI_GFX_H

typedef unsigned char u8;
typedef unsigned int u32;

#ifdef UI_HOST
extern u8 ui_fb[8192];
#define GFX_FB ui_fb
#else
#define GFX_FB ((volatile u8 *)0xC14B8400u)
#endif

void gfx_px(int x, int y, u8 g);
void gfx_hline(int x0, int x1, int y, u8 g);
void gfx_vline(int x, int y0, int y1, u8 g);
void gfx_rect(int x, int y, int w, int h, u8 g);
void gfx_fill(int x, int y, int w, int h, u8 g);
void gfx_line(int x0, int y0, int x1, int y1, u8 g);
void gfx_dots_h(int x0, int x1, int y, u8 g);

#endif