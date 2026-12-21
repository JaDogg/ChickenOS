/* SMF edit: read our own exported files, trim, append, write. See smf_edit.h. */
#include "smf_edit.h"

typedef struct {
    se_read_fn fn;
    void *ctx;
    unsigned char buf[128];
    unsigned pos, len;
} Rd;

static int rd_u8(Rd *r, unsigned *v)
{
    if (r->pos == r->len) {
        int got = r->fn(r->ctx, r->buf, sizeof r->buf);

        if (got <= 0) {
            return 0;
        }
        r->len = (unsigned)got;
        r->pos = 0;
    }
    *v = r->buf[r->pos++];
    return 1;
}

static int rd_be(Rd *r, unsigned nbytes, unsigned *v)
{
    unsigned i, b;

    *v = 0;
    for (i = 0; i < nbytes; i++) {
        if (!rd_u8(r, &b)) {
            return 0;
        }
        *v = (*v << 8) | b;
    }
    return 1;
}

static int rd_vlq(Rd *r, unsigned *v)
{
    unsigned i, b;

    *v = 0;
    for (i = 0; i < 4u; i++) {
        if (!rd_u8(r, &b)) {
            return 0;
        }
        *v = (*v << 7) | (b & 0x7Fu);
        if (!(b & 0x80u)) {
            return 1;
        }
    }
    return 0;
}

const char *se_err_text(int err)
{
    switch (err) {
    case SE_OK: return "OK";
    case SE_NOT_SMF: return "NOT A MIDI FILE";
    case SE_FORMAT: return "NOT FORMAT 1";
    case SE_DIVISION: return "NOT 72 TICKS";
    case SE_TRACKS: return "UNSUPPORTED TRACKS";
    case SE_META: return "UNSUPPORTED META";
    case SE_EVENT: return "UNSUPPORTED EVENT";
    case SE_TIMESIG: return "NOT 4/4";
    case SE_TOO_BIG: return "TOO MANY NOTES";
    case SE_EMPTY: return "NO NOTES";
    case SE_MIXED: return "TRACKS DIFFER";
    case SE_TEMPO: return "TEMPO DIFFERS";
    case SE_RANGE: return "PITCH OUT OF RANGE";
    default: return "FILE ERROR";
    }
}

/* Conductor: tempo and 4/4 at delta 0, then end of track. Nothing else. */
static int read_conductor(Rd *r, unsigned size, unsigned *tempo_x10)
{
    unsigned seen = 0, used = 0;

    while (used < size) {
        unsigned delta, ff, kind, len, i, b, v = 0;

        if (!rd_vlq(r, &delta) || !rd_u8(r, &ff) || !rd_u8(r, &kind) || !rd_u8(r, &len)) {
            return SE_NOT_SMF;
        }
        used += 4u + len + (delta > 0x7Fu ? 1u : 0u) + (delta > 0x3FFFu ? 1u : 0u);
        if (ff != 0xFFu || delta != 0u) {
            return SE_META;
        }
        if (kind == 0x51u && len == 3u && !(seen & 1u)) {
            for (i = 0; i < 3u; i++) {
                if (!rd_u8(r, &b)) {
                    return SE_NOT_SMF;
                }
                v = (v << 8) | b;
            }
            if (v == 0u) {
                return SE_META;
            }
            *tempo_x10 = 600000000u / v;
            seen |= 1u;
        } else if (kind == 0x58u && len == 4u && !(seen & 2u)) {
            unsigned t[4];

            for (i = 0; i < 4u; i++) {
                if (!rd_u8(r, &t[i])) {
                    return SE_NOT_SMF;
                }
            }
            if (t[0] != 4u || t[1] != 2u) {
                return SE_TIMESIG;
            }
            seen |= 2u;
        } else if (kind == 0x2Fu && len == 0u) {
            return seen == 3u ? SE_OK : SE_META;
        } else {
            return SE_META;
        }
    }
    return SE_META;
}

/* One note track. Returns the track id (0 drum, 1 inst) in *track, events appended at base. */
static int read_notes(Rd *r, unsigned size, SeSong *s, unsigned base, unsigned *track,
                      unsigned *end)
{
    unsigned delta, ff, kind, len, i, b, tick = 0, used = 0;
    unsigned char name[4];

    if (!rd_vlq(r, &delta) || !rd_u8(r, &ff) || !rd_u8(r, &kind) || !rd_u8(r, &len)) {
        return SE_NOT_SMF;
    }
    if (delta != 0u || ff != 0xFFu || kind != 0x03u || len != 4u) {
        return SE_TRACKS;
    }
    for (i = 0; i < 4u; i++) {
        if (!rd_u8(r, &b)) {
            return SE_NOT_SMF;
        }
        name[i] = (unsigned char)b;
    }
    if (name[0] == 'd' && name[1] == 'r' && name[2] == 'u' && name[3] == 'm') {
        *track = 0u;
    } else if (name[0] == 'i' && name[1] == 'n' && name[2] == 's' && name[3] == 't') {
        *track = 1u;
    } else {
        return SE_TRACKS;
    }
    used = 8u;
    for (;;) {
        unsigned status, d1, d2, dl;

        if (used >= size) {
            return SE_NOT_SMF;
        }
        if (!rd_vlq(r, &delta) || !rd_u8(r, &status)) {
            return SE_NOT_SMF;
        }
        dl = 1u + (delta > 0x7Fu ? 1u : 0u) + (delta > 0x3FFFu ? 1u : 0u);
        if (delta > SE_MAX_END || tick + delta > SE_MAX_END || base + tick + delta > SE_MAX_END) {
            return SE_TOO_BIG; /* also stops unsigned wrap and huge write loops */
        }
        tick += delta;
        if (status == 0xFFu) {
            if (!rd_u8(r, &kind) || !rd_u8(r, &len)) {
                return SE_NOT_SMF;
            }
            if (kind == 0x2Fu && len == 0u) {
                *end = tick;
                return SE_OK;
            }
            return SE_META;
        }
        if (status != ((*track ? 0x90u : 0x99u)) && status != (*track ? 0x80u : 0x89u)) {
            return SE_EVENT;
        }
        if (!rd_u8(r, &d1) || !rd_u8(r, &d2) || d1 > 0x7Fu || d2 > 0x7Fu) {
            return SE_NOT_SMF;
        }
        used += dl + 3u;
        if (s->n >= SE_MAX) {
            return SE_TOO_BIG;
        }
        s->ev[s->n].tick = base + tick;
        s->ev[s->n].kind = (unsigned char)((status & 0xF0u) == 0x90u && d2 ? 1u : 0u);
        s->ev[s->n].pitch = (unsigned char)d1;
        s->ev[s->n].vel = (unsigned char)d2;
        s->ev[s->n].track = (unsigned char)*track;
        s->n++;
    }
}

/* Parse one file, adding its events shifted by base. Fills the file's own tempo, mask, end. */
static int parse(SeSong *s, Rd *r, unsigned base, unsigned *tempo, unsigned *mask,
                 unsigned *file_end)
{
    unsigned magic, len, fmt, ntrks, div, t, rc;
    unsigned seen = 0;

    *mask = 0;
    *file_end = 0;
    if (!rd_be(r, 4, &magic) || magic != 0x4D546864u || !rd_be(r, 4, &len) || len != 6u) {
        return SE_NOT_SMF;
    }
    if (!rd_be(r, 2, &fmt) || !rd_be(r, 2, &ntrks) || !rd_be(r, 2, &div)) {
        return SE_NOT_SMF;
    }
    if (fmt != 1u) {
        return SE_FORMAT;
    }
    if (div != 72u) {
        return SE_DIVISION;
    }
    if (ntrks < 2u || ntrks > 3u) {
        return SE_TRACKS;
    }
    for (t = 0; t < ntrks; t++) {
        unsigned size, trk, end = 0;

        if (!rd_be(r, 4, &magic) || magic != 0x4D54726Bu || !rd_be(r, 4, &size)) {
            return SE_NOT_SMF;
        }
        if (t == 0u) {
            rc = read_conductor(r, size, tempo);
        } else {
            rc = read_notes(r, size, s, base, &trk, &end);
            if (rc == SE_OK) {
                if (seen & (1u << trk)) {
                    return SE_TRACKS;
                }
                seen |= 1u << trk;
                if (end > *file_end) {
                    *file_end = end;
                }
            }
        }
        if (rc != SE_OK) {
            return rc;
        }
    }
    *mask = seen;
    return seen ? SE_OK : SE_TRACKS;
}

int se_load(SeSong *s, se_read_fn rd, void *ctx)
{
    Rd r;
    unsigned tempo = 0, mask = 0, end = 0;
    int rc;

    r.fn = rd;
    r.ctx = ctx;
    r.pos = r.len = 0;
    s->n = s->end = s->tempo_x10 = s->mask = 0;
    rc = parse(s, &r, 0, &tempo, &mask, &end);
    if (rc != SE_OK) {
        s->n = 0;
        return rc;
    }
    if (s->n == 0u) {
        return SE_EMPTY;
    }
    s->end = end;
    s->tempo_x10 = tempo;
    s->mask = mask;
    return SE_OK;
}

int se_append(SeSong *s, se_read_fn rd, void *ctx)
{
    Rd r;
    unsigned tempo = 0, mask = 0, end = 0, was = s->n, base = s->end;
    int rc;

    r.fn = rd;
    r.ctx = ctx;
    r.pos = r.len = 0;
    rc = parse(s, &r, base, &tempo, &mask, &end);
    if (rc == SE_OK && s->n == was) {
        rc = SE_EMPTY;
    }
    if (rc == SE_OK && mask != s->mask) {
        rc = SE_MIXED;
    }
    if (rc == SE_OK && tempo != s->tempo_x10) {
        rc = SE_TEMPO;
    }
    if (rc != SE_OK) {
        s->n = was;
        return rc;
    }
    s->end = base + end;
    return SE_OK;
}

int se_trim(SeSong *s)
{
    unsigned i, first = 0xFFFFFFFFu, last = 0, start, stop;

    for (i = 0; i < s->n; i++) {
        if (s->ev[i].kind && s->ev[i].tick < first) {
            first = s->ev[i].tick;
        }
        if (s->ev[i].tick > last) {
            last = s->ev[i].tick;
        }
    }
    if (first == 0xFFFFFFFFu) {
        return SE_EMPTY;
    }
    start = first;
    stop = last > start ? last : start + 1u;
    {
        unsigned w = 0;

        /* drop stray events before the first note-on (unpaired offs) so the shift cannot wrap (M13) */
        for (i = 0; i < s->n; i++) {
            if (s->ev[i].tick >= start) {
                s->ev[w] = s->ev[i];
                s->ev[w].tick -= start;
                w++;
            }
        }
        s->n = w;
    }
    s->end = stop - start;
    return SE_OK;
}

/* --- shift, flip, humanise --- */

/* Stable insertion sort: by tick, note-offs before note-ons at the same tick. */
static void sort_time(SeSong *s)
{
    unsigned i, j;

    for (i = 1; i < s->n; i++) {
        SeEv e = s->ev[i];

        for (j = i; j > 0u; j--) {
            const SeEv *p = &s->ev[j - 1u];

            if (p->tick < e.tick || (p->tick == e.tick && p->kind <= e.kind)) {
                break;
            }
            s->ev[j] = *p;
        }
        s->ev[j] = e;
    }
}

#define NO_PARTNER 0xFFFFu

/* partner[i] = index of the note-off that ends note-on i (first later off, same track/pitch). */
static void pair_notes(const SeSong *s, unsigned short *partner)
{
    unsigned char used[SE_MAX / 8u];
    unsigned i, j;

    for (i = 0; i < sizeof used; i++) {
        used[i] = 0;
    }
    for (i = 0; i < s->n; i++) {
        partner[i] = NO_PARTNER;
        if (!s->ev[i].kind) {
            continue;
        }
        for (j = i + 1u; j < s->n; j++) {
            if (!s->ev[j].kind && s->ev[j].pitch == s->ev[i].pitch &&
                s->ev[j].track == s->ev[i].track && !(used[j >> 3] & (1u << (j & 7u)))) {
                used[j >> 3] |= (unsigned char)(1u << (j & 7u));
                partner[i] = (unsigned short)j;
                break;
            }
        }
    }
}

int se_shift(SeSong *s, int semis, int ticks)
{
    unsigned short partner[SE_MAX];
    unsigned i, end = s->end ? s->end : 1u;
    int t = ticks % (int)end;

    for (i = 0; i < s->n; i++) {
        int p = (int)s->ev[i].pitch + semis;

        if (s->ev[i].track == 1u && (p < 0 || p > 127)) {
            return SE_RANGE;
        }
    }
    for (i = 0; i < s->n; i++) {
        if (s->ev[i].track == 1u) {
            s->ev[i].pitch = (unsigned char)((int)s->ev[i].pitch + semis);
        }
    }
    if (t < 0) {
        t += (int)end;
    }
    if (t == 0) {
        return SE_OK;
    }
    pair_notes(s, partner);
    for (i = 0; i < s->n; i++) {
        unsigned on, len, off;

        if (!s->ev[i].kind || partner[i] == NO_PARTNER) {
            continue;
        }
        on = s->ev[i].tick;
        len = s->ev[partner[i]].tick - on;
        on = (on + (unsigned)t) % end;
        off = on + len;
        s->ev[i].tick = on;
        s->ev[partner[i]].tick = off > s->end ? s->end : off;
    }
    sort_time(s);
    return SE_OK;
}

/* Invert the melody: mirror INST pitches between the lowest and highest, so rises become falls. */
void se_flip_v(SeSong *s)
{
    unsigned i, lo = 255u, hi = 0;

    for (i = 0; i < s->n; i++) {
        if (s->ev[i].track == 1u) {
            lo = s->ev[i].pitch < lo ? s->ev[i].pitch : lo;
            hi = s->ev[i].pitch > hi ? s->ev[i].pitch : hi;
        }
    }
    for (i = 0; i < s->n; i++) {
        if (s->ev[i].track == 1u) {
            s->ev[i].pitch = (unsigned char)(lo + hi - s->ev[i].pitch);
        }
    }
}

void se_flip_h(SeSong *s)
{
    unsigned short partner[SE_MAX];
    unsigned i;

    /* the old off becomes the new on: hand it the note's velocity (a vel-0 note-on is a note-off) */
    pair_notes(s, partner);
    for (i = 0; i < s->n; i++) {
        if (s->ev[i].kind && partner[i] != NO_PARTNER) {
            s->ev[partner[i]].vel = s->ev[i].vel;
            s->ev[i].vel = 0;
        }
    }
    for (i = 0; i < s->n; i++) {
        unsigned t = s->ev[i].tick > s->end ? s->end : s->ev[i].tick;

        s->ev[i].tick = s->end - t;
        s->ev[i].kind = (unsigned char)!s->ev[i].kind;
    }
    sort_time(s);
}

static unsigned hrnd(unsigned *st)
{
    unsigned x = *st;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *st = x;
    return x >> 8;
}

/* True when another note of the same track and pitch starts or ends within 2 ticks of note i (on..off).
 * A 1-tick nudge of both notes could then overlap them, and the earlier note-off would cut the later note. */
static int near_same_pitch(const SeSong *s, unsigned i, unsigned part)
{
    unsigned k, on = s->ev[i].tick, off = s->ev[part].tick;

    for (k = 0; k < s->n; k++) {
        if (k == i || k == part || s->ev[k].track != s->ev[i].track || s->ev[k].pitch != s->ev[i].pitch) {
            continue;
        }
        if (!s->ev[k].kind && s->ev[k].tick <= on + 1u && on < s->ev[k].tick + 2u) {
            return 1;
        }
        if (s->ev[k].kind && s->ev[k].tick + 2u > off && s->ev[k].tick <= off + 1u) {
            return 1;
        }
    }
    return 0;
}

void se_humanise(SeSong *s, unsigned vel, unsigned time, unsigned gate, unsigned seed)
{
    unsigned short partner[SE_MAX];
    unsigned st = (seed * 40503u) ^ 0xA5A5A5A5u, i;

    st = st ? st : 1u;
    pair_notes(s, partner);
    for (i = 0; i < s->n; i++) {
        unsigned r1, r2, r3, r4, on, off, len, cut;
        int v;

        if (!s->ev[i].kind) {
            continue;
        }
        r1 = hrnd(&st);
        r2 = hrnd(&st);
        r3 = hrnd(&st);
        r4 = hrnd(&st);
        v = (int)s->ev[i].vel + (int)(r1 % (4u * vel + 1u)) - (int)(2u * vel);
        s->ev[i].vel = (unsigned char)(v < 1 ? 1 : (v > 127 ? 127 : v));
        if (partner[i] == NO_PARTNER) {
            continue;
        }
        on = s->ev[i].tick;
        off = s->ev[partner[i]].tick;
        len = off - on;
        if (time && (r2 % 100u) < time * 10u && !near_same_pitch(s, i, partner[i])) {
            if ((r4 & 1u) && on + 1u < s->end) {
                on++;
            } else if (on > 0u) {
                on--;
            } else if (on + 1u < s->end) {
                on++;
            }
        }
        cut = gate ? r3 % (gate * 2u + 1u) : 0u;
        if (cut > len / 4u) {
            cut = len / 4u;
        }
        len -= cut;
        if (len < 4u) {
            len = off - s->ev[i].tick < 4u ? off - s->ev[i].tick : 4u;
        }
        if (on + len > s->end) {
            len = s->end - on;
        }
        s->ev[i].tick = on;
        s->ev[partner[i]].tick = on + len;
    }
    sort_time(s);
}

/* --- write --- */

typedef struct {
    const SeSong *s;
    unsigned track, idx, tick;
} Cur;

static unsigned at_tick(const void *vctx, unsigned track, unsigned tick, SmfEvent *out)
{
    Cur *c = (Cur *)vctx;
    const SeSong *s = c->s;
    unsigned n = 0, i;

    if (c->track != track || tick <= c->tick) { /* new track, or the second pass (also at tick 0) */
        c->track = track;
        c->idx = 0;
    }
    c->tick = tick;
    i = c->idx;
    while (i < s->n && (s->ev[i].track < track || (s->ev[i].track == track && s->ev[i].tick < tick))) {
        i++;
    }
    c->idx = i;
    while (i < s->n && s->ev[i].track == track && s->ev[i].tick == tick && n < SMF_TICK_MAX) {
        out[n].tick = tick;
        out[n].kind = s->ev[i].kind;
        out[n].pitch = s->ev[i].pitch;
        out[n].vel = s->ev[i].vel;
        out[n].track = track;
        n++;
        i++;
    }
    return n;
}

static void sort_events(SeSong *s)
{
    unsigned i, j;

    for (i = 1; i < s->n; i++) {
        SeEv e = s->ev[i];

        for (j = i; j > 0u; j--) {
            const SeEv *p = &s->ev[j - 1u];

            if (p->track < e.track || (p->track == e.track && p->tick <= e.tick)) {
                break;
            }
            s->ev[j] = *p;
        }
        s->ev[j] = e;
    }
}

int se_write(const SeSong *s, unsigned char *buf, unsigned cap, smf_sink sink, void *kctx)
{
    Cur c;
    unsigned i, run = 0;

    sort_events((SeSong *)s);
    /* refuse what the stream would silently drop: >SMF_TICK_MAX events in one tick, or past the end (C3) */
    for (i = 0; i < s->n; i++) {
        if (s->ev[i].tick > s->end) {
            return SE_TOO_BIG;
        }
        if (i > 0u && s->ev[i].track == s->ev[i - 1u].track && s->ev[i].tick == s->ev[i - 1u].tick) {
            run++;
        } else {
            run = 1u;
        }
        if (run > SMF_TICK_MAX) {
            return SE_TOO_BIG;
        }
    }
    c.s = s;
    c.track = 0xFFu;
    c.idx = c.tick = 0;
    return smf_stream(at_tick, &c, s->end, 1u, s->tempo_x10, s->mask, buf, cap, sink, kctx)
               ? SE_IO : SE_OK;
}
