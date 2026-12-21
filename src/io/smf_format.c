/* Standard MIDI file writer: tracks, VLQ meta, and chunked sink output. */
#include "smf_format.h"

static unsigned char *put_vlq(unsigned char *p, unsigned v)
{
    unsigned char tmp[5];
    int n = 0;
    tmp[n++] = (unsigned char)(v & 0x7Fu);
    v >>= 7;
    while (v) {
        tmp[n++] = (unsigned char)((v & 0x7Fu) | 0x80u);
        v >>= 7;
    }
    while (n) {
        *p++ = tmp[--n];
    }
    return p;
}

static unsigned char *put32(unsigned char *p, unsigned v)
{
    *p++ = (unsigned char)(v >> 24);
    *p++ = (unsigned char)(v >> 16);
    *p++ = (unsigned char)(v >> 8);
    *p++ = (unsigned char)v;
    return p;
}

static unsigned char *meta(unsigned char *p, unsigned delta, unsigned kind,
                           const unsigned char *payload, unsigned len)
{
    unsigned i;
    p = put_vlq(p, delta);
    *p++ = 0xFF;
    *p++ = (unsigned char)kind;
    *p++ = (unsigned char)len;
    for (i = 0; i < len; i++) {
        *p++ = payload[i];
    }
    return p;
}

static int cmp_ev(const SmfEvent *a, const SmfEvent *b)
{
    if (a->tick != b->tick) {
        return a->tick < b->tick ? -1 : 1;
    }
    /* note-off before note-on at the same tick, so a retrigger survives */
    if (a->kind != b->kind) {
        return a->kind < b->kind ? -1 : 1;
    }
    if (a->pitch != b->pitch) {
        return a->pitch < b->pitch ? -1 : 1;
    }
    return 0;
}

/* Buffered output: nothing larger than the caller's chunk is held. */
typedef struct {
    unsigned char *buf;
    unsigned cap, used, total;
    smf_sink sink; /* NULL: only count */
    void *ctx;
    int failed;
} Out;

static void flush(Out *o)
{
    if (o->used && o->sink && !o->failed && o->sink(o->ctx, o->buf, o->used)) {
        o->failed = 1;
    }
    o->used = 0;
}

static void put(Out *o, const unsigned char *d, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++) {
        if (o->used == o->cap) {
            flush(o);
        }
        o->buf[o->used++] = d[i];
    }
    o->total += n;
}

/* One MTrk body: the name, the events tick by tick, end of track. */
static void track_body(Out *o, unsigned track, smf_source src, const void *sctx,
                       unsigned last_tick, unsigned step_ticks)
{
    static const unsigned char names[2][4] = {{'d', 'r', 'u', 'm'}, {'i', 'n', 's', 't'}};
    unsigned char tmp[16];
    SmfEvent ev[SMF_TICK_MAX];
    unsigned tick, prev = 0;

    put(o, tmp, (unsigned)(meta(tmp, 0, 0x03, names[track], 4u) - tmp));
    for (tick = 0; tick <= last_tick; tick++) {
        unsigned n = src(sctx, track, tick, ev);
        unsigned i, j;

        for (i = 0; i < n; i++) {
            for (j = i + 1u; j < n; j++) {
                if (cmp_ev(&ev[j], &ev[i]) < 0) {
                    SmfEvent swap = ev[i];
                    ev[i] = ev[j];
                    ev[j] = swap;
                }
            }
        }
        for (i = 0; i < n; i++) {
            unsigned char *p = put_vlq(tmp, (tick - prev) * step_ticks);

            prev = tick;
            *p++ = (unsigned char)((ev[i].kind ? 0x90u : 0x80u) | (track ? 0u : 9u));
            *p++ = (unsigned char)(ev[i].pitch & 0x7Fu);
            *p++ = (unsigned char)(ev[i].vel & 0x7Fu);
            put(o, tmp, (unsigned)(p - tmp));
        }
    }
    /* end of track at the clip end, even if the last note ended earlier */
    put(o, tmp, (unsigned)(meta(tmp, (last_tick - prev) * step_ticks, 0x2F, 0, 0) - tmp));
}

static void chunk_header(Out *o, unsigned len)
{
    unsigned char h[8] = {'M', 'T', 'r', 'k'};

    (void)put32(h + 4, len);
    put(o, h, 8u);
}

int smf_stream(smf_source src, const void *sctx, unsigned last_tick,
               unsigned step_ticks, unsigned tempo_x10, unsigned track_mask,
               unsigned char *buf, unsigned cap, smf_sink sink, void *kctx)
{
    unsigned char mthd[14] = {'M', 'T', 'h', 'd', 0, 0, 0, 6,
                              0, 1, 0, 1, 0, 72}; /* format 1, conductor + tracks */
    static const unsigned char ts[4] = {4, 2, 24, 8};
    unsigned char cond[32], tempo[3], *b = cond;
    unsigned uspq, track;
    Out o = {buf, cap, 0, 0, sink, kctx, 0};

    if (cap == 0u || tempo_x10 == 0u || step_ticks == 0u) {
        return 1;
    }
    mthd[11] = (unsigned char)(1u + (track_mask & 1u) + ((track_mask >> 1) & 1u));
    uspq = (unsigned)(600000000u / tempo_x10);
    tempo[0] = (unsigned char)(uspq >> 16);
    tempo[1] = (unsigned char)(uspq >> 8);
    tempo[2] = (unsigned char)uspq;
    put(&o, mthd, sizeof mthd);
    b = meta(b, 0, 0x51, tempo, 3);
    b = meta(b, 0, 0x58, ts, 4);
    b = meta(b, 0, 0x2F, 0, 0);
    chunk_header(&o, (unsigned)(b - cond));
    put(&o, cond, (unsigned)(b - cond));
    for (track = 0; track < 2u; track++) {
        unsigned char scratch[64];
        Out count = {scratch, sizeof scratch, 0, 0, 0, 0, 0};

        if (!((track_mask >> track) & 1u)) {
            continue;
        }
        track_body(&count, track, src, sctx, last_tick, step_ticks); /* length first */
        chunk_header(&o, count.total);
        {
            unsigned before = o.total;

            track_body(&o, track, src, sctx, last_tick, step_ticks);
            if (o.total - before != count.total) {
                o.failed = 1; /* live data changed between the count and write passes */
            }
        }
    }
    flush(&o);
    return o.failed;
}

/* --- the same file from an event array into memory (host tests) --- */

typedef struct {
    const SmfEvent *ev;
    unsigned n;
} Array;

typedef struct {
    unsigned char *p, *end;
} Mem;

static unsigned array_at(const void *ctx, unsigned track, unsigned tick, SmfEvent *out)
{
    const Array *a = ctx;
    unsigned i, n = 0;

    for (i = 0; i < a->n && n < SMF_TICK_MAX; i++) {
        if (a->ev[i].track == track && a->ev[i].tick == tick) {
            out[n++] = a->ev[i];
        }
    }
    return n;
}

static int to_mem(void *ctx, const unsigned char *d, unsigned n)
{
    Mem *m = ctx;
    unsigned i;

    if (n > (unsigned)(m->end - m->p)) {
        return 1;
    }
    for (i = 0; i < n; i++) {
        *m->p++ = d[i];
    }
    return 0;
}

unsigned smf_build(unsigned char *out, unsigned cap,
                   const SmfEvent *ev, unsigned n, unsigned tempo_x10)
{
    Array a = {ev, n};
    Mem m = {out, out + cap};
    unsigned char chunk[64];
    unsigned i, last = 0;

    for (i = 0; i < n; i++) {
        last = ev[i].tick > last ? ev[i].tick : last;
    }
    if (smf_stream(array_at, &a, last, 1u, tempo_x10, 3u, chunk, sizeof chunk, to_mem, &m)) {
        return 0u;
    }
    return (unsigned)(m.p - out);
}
