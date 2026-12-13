#ifndef UI_STYLE_H
#define UI_STYLE_H
#include "ui_gfx.h"
#include "ui_pics.h"

#define G_BG 0
#define G_GRID 2
#define G_FRAME 4
#define G_DIM 7
#define G_MID 10
#define G_HI 15
#define G_INV_BG 15
#define G_INV_FG 0

#define UI_COL_X(c) ((c) * 32)
#define UI_COL_W 32
#define UI_GRAPH_Y0 14
#define UI_GRAPH_Y1 74
#define UI_LABEL_Y 78
#define UI_VALUE_Y 88
#define UI_BAR_Y 101
#define UI_IND_Y 108
#define UI_CTX_Y 98
#define UI_FN_Y 117

void ui_text_c(UiTextFn t, void *cv, const char *s, int x, int w, int y, u8 g);
void ui_inv(UiTextFn t, void *cv, const char *s, int x, int w, int y);
void ui_title(UiTextFn t, void *cv, const char *a, const char *b, int page, int npage, int tab, int ntab);
void ui_indicators(UiTextFn t, void *cv, int page, int npage, int tab, int ntab);
void ui_pips(int cur, int n, int xr, int y);
void ui_fnbar(UiTextFn t, void *cv, const char *left, const char *right);
void ui_knob_col(UiTextFn t, void *cv, int col, const char *label, const char *val, u8 v127, int bipolar, int focus);
void ui_hbar(int x, int y, int w, u8 v, int bipolar, int focus);

#endif
