/* Shared UI drawing: text, title bar, knobs, bars, and page pips. */
#include "ui_style.h"
#include "ui_icons.h"

static int ui_strlen(const char *s) { int n = 0; while (s[n]) n++; return n; }

void ui_text(UiTextFn t, void *cv, const char *s, int x, int y, u8 g)
{
    t(cv, s, x, y, (int)g);
}

void ui_text_c(UiTextFn t, void *cv, const char *s, int x, int w, int y, u8 g)
{
    int px = x + (w - ui_strlen(s) * 6) / 2;
    if (px < x) px = x;
    t(cv, s, px, y, g);
}

void ui_inv(UiTextFn t, void *cv, const char *s, int x, int w, int y)
{
    gfx_fill(x, y + 1, w, 10, G_INV_BG);
    ui_text_c(t, cv, s, x, w, y, G_INV_FG);
}

void ui_pips(int cur, int n, int xr, int y)
{
    int i, x = xr - n * 3 + 1;
    for (i = 0; i < n; i++, x += 3) {
        if (i == cur) gfx_fill(x, y - 1, 2, 5, G_HI);
        else          gfx_fill(x, y, 2, 3, G_FRAME);
    }
}

void ui_title(UiTextFn t, void *cv, const char *a, const char *b, int page, int npage, int tab, int ntab)
{
    int x = 12;
    (void)page; (void)npage; (void)tab; (void)ntab;
    ui_icon(ICON_CHICK, 2, 2, G_HI);
    t(cv, a, x, 0, G_HI);
    x += ui_strlen(a) * 6;
    if (b) {
        t(cv, ">", x, 0, G_DIM);
        t(cv, b, x + 6, 0, G_HI);
    }
    gfx_hline(0, 127, 12, G_HI);
}

/* page "1/2" and tab pips live above the function bar: the firmware paints
 * its own icons over the top-right of the title row */
void ui_indicators(UiTextFn t, void *cv, int page, int npage, int tab, int ntab)
{
    char buf[4];
    if (ntab > 1) ui_pips(tab, ntab, 70, UI_IND_Y + 1);
    if (npage > 1) {
        buf[0] = (char)('1' + page); buf[1] = '/'; buf[2] = (char)('0' + npage); buf[3] = 0;
        t(cv, buf, 100, UI_IND_Y - 3, G_DIM);
    }
}

void ui_fnbar(UiTextFn t, void *cv, const char *left, const char *right)
{
    gfx_hline(0, 127, 117, G_HI);
    gfx_vline(64, 118, 127, G_HI);
    if (left) {
        ui_text_c(t, cv, left, 0, 63, 117, G_MID);
    }
    if (right) ui_text_c(t, cv, right, 65, 63, 117, G_MID);
}

void ui_hbar(int x, int y, int w, u8 v, int bipolar, int focus)
{
    u8 g = focus ? G_HI : G_MID;
    int f = (v * (w - 2) + 63) / 127;
    gfx_rect(x, y, w, 4, G_FRAME);
    if (!bipolar) { if (f) gfx_fill(x + 1, y + 1, f, 2, g); return; }
    {
        int c = x + 1 + (w - 2) / 2, e = x + 1 + f;
        gfx_vline(c, y - 1, y + 4, G_DIM);
        if (e > c) gfx_fill(c, y + 1, e - c, 2, g);
        else if (e < c) gfx_fill(e, y + 1, c - e, 2, g);
    }
}

void ui_knob_off(UiTextFn t, void *cv, int col, const char *label)
{
    int x = UI_COL_X(col);

    ui_text_c(t, cv, label, x, 32, UI_LABEL_Y, G_FRAME);
    ui_text_c(t, cv, "--", x, 32, UI_VALUE_Y, G_FRAME);
}

void ui_knob_col(UiTextFn t, void *cv, int col, const char *label, const char *val, u8 v127, int bipolar, int focus)
{
    int x = UI_COL_X(col);
    if (focus) {
        ui_text_c(t, cv, label, x, 32, UI_LABEL_Y, G_HI);
        ui_inv(t, cv, val, x + 1, 30, UI_VALUE_Y);
    } else {
        ui_text_c(t, cv, label, x, 32, UI_LABEL_Y, G_DIM);
        ui_text_c(t, cv, val, x, 32, UI_VALUE_Y, G_MID);
    }
    if (v127 <= 127u) { /* above that: a label, no bar */
        ui_hbar(x + 3, UI_BAR_Y, 26, v127, bipolar, focus);
    }
}
