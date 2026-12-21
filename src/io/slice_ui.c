/* STK KIT slicer. A: start, B: stop, C: zoom, D: pads, VALUE: move the picked cut,
 * LEFT/RIGHT: pick a cut, UP/DOWN: EQUAL / HITS. The file is read a little per
 * service visit, for the waveform and for hit detection. */
#include "macro_synth.h"
#include "slice.h"
#include "slice_ui.h"
#include "ui_gfx.h"
#include "ui_synth.h"

#include "core/stock.h"
#include "core/str.h"


extern unsigned short obuf[4096];
#define BUF_BYTES 8192u
#define READS 4u          /* per service visit */
#define COLS 124u
#define WAVE_X 2
#define WAVE_MID 43
#define WAVE_HALF 27
#define PAD_CAP (2u * 48000u) /* WAV_PAD_MAX */

/* .data, not .far: the NOLOAD region is full */
static sl_t sl SEC_DATA = {0};
static sl_onsets_t onsets SEC_DATA = {0};
static u8 peak[COLS] SEC_DATA = {0};
static u8 live SEC_DATA = 0;       /* sl belongs to the current pick */
static char pick_path[192] SEC_DATA = {0};
static u32 pick_off SEC_DATA = 0;
static u8 zoom SEC_DATA = 0, sel SEC_DATA = 0, hits_on SEC_DATA = 0, failed SEC_DATA = 0;
static u8 col SEC_DATA = 0;        /* next waveform column to scan */
static u32 col_at SEC_DATA = 0;    /* next frame of that column */
static u32 hit_at SEC_DATA = 0;    /* frames fed to the onset finder */
static u32 view_at SEC_DATA = 0, view_n SEC_DATA = 0;
static u32 buf_at SEC_DATA = 0, buf_n SEC_DATA = 0;
static u8 step_read_err SEC_DATA = 0;

void sui_reset(void)
{
    live = 0;
    pick_path[0] = 0;
    pick_off = 0;
}

/* frame at the left edge of column c, relative to the view (no overflow) */
static u32 col_frame(u32 c) { return view_n / COLS * c + view_n % COLS * c / COLS; }

static void rescan(void)
{
    u32 c;
    for (c = 0; c < COLS; c++) {
        peak[c] = 0;
    }
    col = 0;
    col_at = view_at;
}

/* show frame `at`: recentre when the zoom changed or it left the view */
static void look(u32 at, int zoomed)
{
    u32 n = sl.frames >> zoom, v = view_at;
    if (n < COLS) {
        n = sl.frames < COLS ? sl.frames : COLS;
    }
    if (zoomed || at < v || at > v + n) {
        v = at > n / 2u ? at - n / 2u : 0u;
    }
    if (v > sl.frames - n) {
        v = sl.frames - n;
    }
    if (v != view_at || n != view_n) {
        view_at = v;
        view_n = n;
        rescan();
    }
}

static void want_hits(void)
{
    sl_onset_reset(&onsets, ms_wav.ch);
    hit_at = 0;
}

static int same_pick(void)
{
    u32 k;

    if (pick_off != ms_wav.data_off || sl.frames != ms_wav.frames) {
        return 0;
    }
    for (k = 0;; k++) {
        if (pick_path[k] != ms_wav.path[k]) {
            return pick_path[k] == 0 && ms_wav.path[k] == 0;
        }
        if (pick_path[k] == 0) {
            return 1;
        }
    }
}

void sui_open(void)
{
    failed = 0;
    if (live && same_pick()) {
        rescan();
        return;
    }
    ui_str_copy(pick_path, ms_wav.path);
    pick_off = ms_wav.data_off;
    sl_init(&sl, ms_wav.frames);
    live = 1;
    zoom = 0;
    sel = 1;
    hits_on = 0;
    view_at = 0;
    view_n = 0;
    look(0, 1);
}

/* frames from `at` in obuf; 0 = none available this visit */
static u32 window(void *f, u32 at, u32 *reads)
{
    u32 ch = ms_wav.ch, n, got;

    if (!ch) {
        return 0;
    }
    if (at >= buf_at && at < buf_at + buf_n) {
        return buf_at + buf_n - at;
    }
    if (*reads >= READS) {
        return 0;
    }
    ++*reads;
    n = sl.frames - at;
    if (n > BUF_BYTES / 2u / ch) {
        n = BUF_BYTES / 2u / ch;
    }
    got = n * 2u * ch;
    buf_n = 0;
    CACHE_WBINV((u32)obuf, BUF_BYTES, 0x7fffu, 1);
    if (FILE_LSEEK(f, ms_wav.data_off + at * 2u * ch) != 0u || FILE_READ(f, obuf, &got) != 0u ||
        got != n * 2u * ch) {
        step_read_err = 1;
        return 0;
    }
    CACHE_WBINV((u32)obuf, BUF_BYTES, 0x7fffu, 1);
    buf_at = at;
    buf_n = n;
    return n;
}

static void scan_wave(void *f, u32 *reads)
{
    const short *pcm = (const short *)(const void *)obuf;
    u32 ch = ms_wav.ch;

    while (col < COLS) {
        u32 lo = view_at + col_frame(col), hi = view_at + col_frame(col + 1u);
        if (hi <= lo) {
            hi = lo + 1u;
        }
        if (col_at < lo || col_at > hi) {
            col_at = lo;
        }
        while (col_at < hi) {
            u32 n = window(f, col_at, reads), i, top = 0;
            const short *p;
            if (!n) {
                return;
            }
            if (n > hi - col_at) {
                n = hi - col_at;
            }
            p = pcm + (col_at - buf_at) * ch;
            for (i = 0; i < n * ch; i++) {
                int v = p[i];
                u32 a = (u32)(v < 0 ? -v : v);
                if (a > top) {
                    top = a;
                }
            }
            top = (top * WAVE_HALF + 32767u) >> 15;
            if (top > peak[col]) {
                peak[col] = (u8)top;
            }
            col_at += n;
        }
        col++;
    }
}

static void scan_hits(void *f, u32 *reads)
{
    const short *pcm = (const short *)(const void *)obuf;
    u32 len = sl_end(&sl) - sl_start(&sl);

    while (hit_at < len) {
        u32 at = sl_start(&sl) + hit_at;
        u32 n = window(f, at, reads);
        if (!n) {
            return;
        }
        if (n > len - hit_at) {
            n = len - hit_at;
        }
        sl_onset_feed(&onsets, pcm + (at - buf_at) * ms_wav.ch, n);
        hit_at += n;
    }
    sl_onset_finish(&onsets);
    sl_hits(&sl, &onsets);
    hits_on = 0;
    sel = 1;
}

void sui_step(void)
{
    u32 reads = 0;
    void *f;

    failed = 0;
    if (!live || (col >= COLS && !hits_on)) {
        return;
    }
    step_read_err = 0;
    f = FILE_OPEN(ms_wav.path, FS_MODE_READ);
    if (!f) {
        failed = 1;
        return;
    }
    buf_n = 0; /* obuf is shared: never trust it across visits */
    if (hits_on) {
        scan_hits(f, &reads);
    }
    scan_wave(f, &reads);
    (void)FILE_CLOSE(f);
    failed = step_read_err;
}

/* region moved or pad count changed: HITS has to be worked out again */
static void recut(int was_hits, int region)
{
    if (!was_hits) {
        hits_on = 0;
        return;
    }
    if (region || hits_on) {
        hits_on = 1;
        want_hits();
    } else {
        sl_hits(&sl, &onsets);
    }
}

void sui_knob(int knob, int delta, int fine)
{
    int was = hits_on || sl.mode == SL_HITS;
    int step = (int)(view_n / COLS);

    if (fine) {
        step /= 16;
    }
    if (step < 1) {
        step = 1;
    }
    if (knob == 0) {
        sl_move_start(&sl, delta * step);
        recut(was, 1);
        look(sl_start(&sl), 0);
    } else if (knob == 1) {
        sl_move_end(&sl, delta * step);
        recut(was, 1);
        look(sl_end(&sl), 0);
    } else if (knob == 2) {
        int z = (int)zoom + (delta > 0 ? 1 : -1);
        if (z >= 0 && z <= 24 && (delta < 0 || (sl.frames >> zoom) > COLS)) {
            zoom = (u8)z;
            look(sel < sl.n ? sl.cut[sel] : sl_start(&sl), 1);
        }
    } else if (knob == 3) {
        sl_set_pads(&sl, delta > 0 ? 1 : -1);
        recut(was, 0);
    } else if (knob == 4 && sel > 0u && sel < sl.n) {
        hits_on = 0;
        sl_move_cut(&sl, sel, delta * step);
        look(sl.cut[sel], 0);
    }
    if (sel >= sl.n) {
        sel = sl.n > 1u ? (u8)(sl.n - 1u) : 1u;
    }
}

void sui_key(u32 key)
{
    if (key == SUI_UP || key == SUI_DOWN) {
        if (hits_on || sl.mode == SL_HITS) {
            hits_on = 0;
            sl_equal(&sl);
        } else {
            hits_on = 1;
            want_hits();
        }
        sel = 1;
        return;
    }
    if (sl.n < 2u) {
        return;
    }
    if (key == SUI_RIGHT) {
        sel = (u8)(sel + 1u < sl.n ? sel + 1u : 1u);
    } else {
        sel = (u8)(sel > 1u ? sel - 1u : sl.n - 1u);
    }
    look(sl.cut[sel], 0);
}

int sui_commit(void)
{
    u32 i;

    if (failed) {
        return 0;
    }
    for (i = 0; i < sl.n; i++) {
        if (sl.cut[i + 1u] - sl.cut[i] > PAD_CAP) {
            return 0;
        }
    }
    hits_on = 0; /* OK during a scan keeps the cuts shown */
    ms_wav.slices = sl.n;
    for (i = 0; i <= SL_PADS; i++) {
        ms_wav.cut[i] = sl.cut[i <= sl.n ? i : sl.n];
    }
    return 1;
}

static char *num(char *d, u32 v)
{
    char t[11];
    u32 n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n) {
        *d++ = t[--n];
    }
    return d;
}

static char *str(char *d, const char *s)
{
    while (*s) {
        *d++ = *s++;
    }
    return d;
}

/* frames -> "12.34" */
static char *secs(char *d, u32 frames)
{
    u32 cs = frames / 480u;
    d = num(d, cs / 100u);
    *d++ = '.';
    *d++ = (char)('0' + cs / 10u % 10u);
    *d++ = (char)('0' + cs % 10u);
    return d;
}

void sui_draw(void *canvas, UiTextFn text)
{
    char s[40], *d;
    u32 i, over = 0;
    int shown = -1;

    ui_chrome(canvas, text, "SLICE", "OK:BUILD");
    gfx_hline(WAVE_X, WAVE_X + (int)COLS - 1, WAVE_MID, 4);
    for (i = 0; i < col; i++) {
        gfx_vline(WAVE_X + (int)i, WAVE_MID - peak[i], WAVE_MID + peak[i], 7);
    }
    for (i = 0; view_n && i <= sl.n; i++) {
        u32 at = sl.cut[i], x;
        int edge = i == 0u || i == sl.n, on = i == sel && !edge;
        if (i < sl.n && sl.cut[i + 1u] - at > PAD_CAP) {
            over = 1;
        }
        if (at < view_at || at > view_at + view_n) {
            continue;
        }
        x = (u32)((float)(at - view_at) * (float)(COLS - 1u) / (float)view_n);
        gfx_vline(WAVE_X + (int)x, edge || on ? WAVE_MID - WAVE_HALF : WAVE_MID - 18,
                  edge || on ? WAVE_MID + WAVE_HALF : WAVE_MID + 18, edge || on ? 15 : 11);
        if (on) {
            gfx_fill(WAVE_X + (int)x - 2, WAVE_MID - WAVE_HALF, 5, 4, 15);
            shown = (int)i;
        }
    }
    d = str(s, "PADS ");
    d = num(d, sl.n);
    d = str(d, failed ? "  READ ERR" : hits_on ? "  SCANNING" : sl.mode == SL_HITS ? "  HITS"
                        : sl.mode == SL_MANUAL ? "  MANUAL" : "  EQUAL");
    *d = 0;
    text(canvas, s, 4, 73, 15);
    d = str(s, "A ");
    d = secs(d, sl_start(&sl));
    d = str(d, "  B ");
    d = secs(d, sl_end(&sl));
    *d = 0;
    text(canvas, s, 4, 84, 10);
    d = s;
    if (shown > 0) {
        d = str(d, "CUT ");
        d = num(d, (u32)shown);
        d = str(d, " @ ");
        d = secs(d, sl.cut[shown]);
    } else if (over) {
        d = str(d, "PADS CUT AT 2S");
    } else {
        d = str(d, "C:ZOOM D:PADS");
    }
    *d = 0;
    text(canvas, s, 4, 95, 7);
}
