/* WAV slice placement: equal divisions, onset hits, and manual cuts. */
#include "slice.h"

enum { SL_K_RISE = 2u, SL_K_FLOOR = 330u, SL_ONSET_MAX = SL_PADS - 1u };

unsigned sl_start(const sl_t *s) { return s->cut[0]; }

unsigned sl_end(const sl_t *s) { return s->cut[s->n]; }

static void sl_place_equal(sl_t *s, unsigned start, unsigned end, unsigned n)
{
    unsigned len;
    unsigned i;

    s->cut[0] = start;
    len = end - start;
    for (i = 1u; i < n; i++) {
        s->cut[i] = start + len / n * i + len % n * i / n;
    }
    s->cut[n] = end;
    s->n = (unsigned char)n;
}

void sl_equal(sl_t *s)
{
    unsigned start;
    unsigned end;
    unsigned len;
    unsigned n;
    unsigned max_n;

    start = s->cut[0];
    end = s->cut[s->n];
    len = end - start;
    n = s->want;
    max_n = len / SL_MIN_LEN;
    if (max_n == 0u) {
        n = 1u;
    } else if (n > max_n) {
        n = max_n;
    }
    sl_place_equal(s, start, end, n);
    s->mode = SL_EQUAL;
}

void sl_init(sl_t *s, unsigned frames)
{
    s->frames = frames;
    s->want = 8u;
    s->mode = SL_EQUAL;
    s->cut[0] = 0u;
    s->n = s->want;
    s->cut[s->n] = frames;
    sl_equal(s);
}

void sl_set_pads(sl_t *s, int delta)
{
    int w;

    w = (int)s->want + delta;
    if (w < 1) {
        w = 1;
    } else if (w > (int)SL_PADS) {
        w = (int)SL_PADS;
    }
    s->want = (unsigned char)w;
    sl_equal(s);
}

/* start/end moved: clamp to the file, keep SL_MIN_LEN, re-cut */
static void sl_region(sl_t *s, int start, int end)
{
    if (start < 0) {
        start = 0;
    }
    if (end > (int)s->frames) {
        end = (int)s->frames;
    }
    if (end - start >= (int)SL_MIN_LEN) {
        s->cut[0] = (unsigned)start;
        s->cut[s->n] = (unsigned)end;
    }
    sl_equal(s);
}

void sl_move_start(sl_t *s, int delta)
{
    int start = (int)sl_start(s) + delta, max = (int)sl_end(s) - (int)SL_MIN_LEN;
    sl_region(s, start > max ? max : start, (int)sl_end(s));
}

void sl_move_end(sl_t *s, int delta)
{
    int end = (int)sl_end(s) + delta, min = (int)sl_start(s) + (int)SL_MIN_LEN;
    sl_region(s, (int)sl_start(s), end < min ? min : end);
}

void sl_move_cut(sl_t *s, unsigned i, int delta)
{
    int p;
    unsigned lo;
    unsigned hi;

    if (i == 0u || i >= s->n) {
        return;
    }
    lo = s->cut[i - 1u] + SL_MIN_LEN;
    hi = s->cut[i + 1u] - SL_MIN_LEN;
    if (hi < lo) {
        return;
    }
    p = (int)s->cut[i] + delta;
    if (p < (int)lo) {
        p = (int)lo;
    }
    if (p > (int)hi) {
        p = (int)hi;
    }
    s->cut[i] = (unsigned)p;
    s->mode = SL_MANUAL;
}

void sl_hits(sl_t *s, const sl_onsets_t *o)
{
    unsigned start = sl_start(s), end = sl_end(s);
    unsigned used = 0u, n = 1u;

    s->cut[1] = end;
    while (n < s->want) {
        unsigned best = SL_ONSET_MAX, pos, i, j;
        for (i = 0u; i < o->count; i++) {
            if (!(used >> i & 1u) &&
                (best == SL_ONSET_MAX || o->strength[i] > o->strength[best] ||
                 (o->strength[i] == o->strength[best] && o->at[i] < o->at[best]))) {
                best = i;
            }
        }
        if (best == SL_ONSET_MAX) {
            break;
        }
        used |= 1u << best;
        pos = start + o->at[best];
        if (pos >= end) {
            continue;
        }
        for (i = 1u; s->cut[i] < pos; i++) {
        }
        if (pos - s->cut[i - 1u] < SL_MIN_LEN || s->cut[i] - pos < SL_MIN_LEN) {
            continue;
        }
        for (j = ++n; j > i; j--) {
            s->cut[j] = s->cut[j - 1u];
        }
        s->cut[i] = pos;
    }
    s->n = (unsigned char)n;
    s->mode = SL_HITS;
}

static void sl_onset_keep(sl_onsets_t *o, unsigned at, unsigned strength)
{
    unsigned weakest;
    unsigned i;

    if (at == 0u) {
        return;
    }
    if (o->count < SL_ONSET_MAX) {
        o->at[o->count] = at;
        o->strength[o->count] = strength;
        o->count++;
        return;
    }
    weakest = 0u;
    for (i = 1u; i < SL_ONSET_MAX; i++) {
        if (o->strength[i] < o->strength[weakest]) {
            weakest = i;
        }
    }
    if (strength <= o->strength[weakest]) {
        return;
    }
    o->at[weakest] = at;
    o->strength[weakest] = strength;
}

static void sl_onset_close_run(sl_onsets_t *o)
{
    if (!o->run_open) {
        return;
    }
    o->run_open = 0u;
    sl_onset_keep(o, o->run_hop * SL_HOP, o->run_strength);
}

static void sl_onset_end_hop(sl_onsets_t *o)
{
    unsigned scaled;
    unsigned bar;
    unsigned floor;
    unsigned strength;
    int hit;

    scaled = o->energy * SL_HISTORY;
    bar = SL_K_RISE * o->history_sum;
    floor = SL_K_FLOOR * SL_HOP * o->channels;
    hit = o->energy >= floor && scaled >= bar;
    if (hit) {
        strength = scaled - o->history_sum;
        if (o->run_open && o->hop - o->run_hop < SL_MIN_GAP) {
            if (strength > o->run_strength) {
                o->run_strength = strength;
            }
        } else {
            sl_onset_close_run(o);
            o->run_open = 1u;
            o->run_hop = o->hop;
            o->run_strength = strength;
        }
    }
    o->history_sum -= o->history[o->history_at];
    o->history[o->history_at] = o->energy;
    o->history_sum += o->energy;
    o->history_at = (unsigned char)((o->history_at + 1u) & (SL_HISTORY - 1u));
    o->energy = 0u;
    o->in_hop = 0u;
    o->hop++;
}

void sl_onset_reset(sl_onsets_t *o, unsigned channels)
{
    unsigned i;

    o->channels = channels == 2u ? 2u : 1u;
    o->history_sum = 0u;
    o->energy = 0u;
    o->in_hop = 0u;
    o->hop = 0u;
    o->run_hop = 0u;
    o->run_strength = 0u;
    o->count = 0u;
    o->history_at = 0u;
    o->run_open = 0u;
    for (i = 0u; i < SL_HISTORY; i++) {
        o->history[i] = 0u;
    }
    for (i = 0u; i < SL_ONSET_MAX; i++) {
        o->at[i] = 0u;
        o->strength[i] = 0u;
    }
}

void sl_onset_feed(sl_onsets_t *o, const short *pcm, unsigned frames)
{
    unsigned f;
    unsigned c;
    unsigned ch;
    unsigned absv;

    ch = o->channels;
    for (f = 0u; f < frames; f++) {
        for (c = 0u; c < ch; c++) {
            int v = *pcm++;
            absv = (unsigned)(v < 0 ? -v : v);
            o->energy += absv;
        }
        o->in_hop++;
        if (o->in_hop == SL_HOP) {
            sl_onset_end_hop(o);
        }
    }
}

void sl_onset_finish(sl_onsets_t *o) { sl_onset_close_run(o); }