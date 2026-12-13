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

static unsigned char *put16(unsigned char *p, unsigned v)
{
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
    /* note-on before note-off at the same tick */
    if (a->kind != b->kind) {
        return a->kind > b->kind ? -1 : 1;
    }
    if (a->pitch != b->pitch) {
        return a->pitch < b->pitch ? -1 : 1;
    }
    return 0;
}

#define SMF_ORD_MAX 320u

unsigned smf_build(unsigned char *out, unsigned cap,
                   const SmfEvent *ev, unsigned n, unsigned tempo_x10)
{
    static unsigned char body[2048];
    unsigned char *p = out;
    unsigned char *end = out + cap;
    unsigned uspq;
    unsigned char tempo[3];
    unsigned char ts[4];
    unsigned track;
    unsigned char name_d[] = {'d', 'r', 'u', 'm'};
    unsigned char name_i[] = {'i', 'n', 's', 't'};
    const unsigned char *names[2];
    unsigned name_len[2];

    names[0] = name_d;
    names[1] = name_i;
    name_len[0] = 4;
    name_len[1] = 4;
    if (cap < 64u || tempo_x10 == 0u) {
        return 0u;
    }
    uspq = (unsigned)(600000000u / tempo_x10);
    tempo[0] = (unsigned char)(uspq >> 16);
    tempo[1] = (unsigned char)(uspq >> 8);
    tempo[2] = (unsigned char)uspq;
    ts[0] = 4;
    ts[1] = 2;
    ts[2] = 24;
    ts[3] = 8;

    p[0] = 'M'; p[1] = 'T'; p[2] = 'h'; p[3] = 'd';
    p = put32(p + 4, 6u);
    p = put16(p, 1u);          /* format 1 */
    p = put16(p, 3u);          /* conductor + drum + inst */
    p = put16(p, 72u);

    /* conductor */
    {
        unsigned char *b = body;
        unsigned blen;
        b = meta(b, 0, 0x51, tempo, 3);
        b = meta(b, 0, 0x58, ts, 4);
        b = meta(b, 0, 0x2F, 0, 0);
        blen = (unsigned)(b - body);
        if (p + 8 + blen > end) {
            return 0u;
        }
        p[0] = 'M'; p[1] = 'T'; p[2] = 'r'; p[3] = 'k';
        p = put32(p + 4, blen);
        {
            unsigned i;
            for (i = 0; i < blen; i++) {
                *p++ = body[i];
            }
        }
    }

    for (track = 0; track < 2u; track++) {
        static SmfEvent ordered[SMF_ORD_MAX];
        unsigned count = 0;
        unsigned i, j;
        unsigned prev = 0;
        unsigned char *b = body;
        unsigned blen;
        for (i = 0; i < n && count < SMF_ORD_MAX; i++) {
            if (ev[i].track == track) {
                ordered[count++] = ev[i];
            }
        }
        for (i = 0; i < count; i++) {
            for (j = i + 1; j < count; j++) {
                if (cmp_ev(&ordered[j], &ordered[i]) < 0) {
                    SmfEvent tmp = ordered[i];
                    ordered[i] = ordered[j];
                    ordered[j] = tmp;
                }
            }
        }
        b = meta(b, 0, 0x03, names[track], name_len[track]);
        for (i = 0; i < count; i++) {
            unsigned delta = ordered[i].tick - prev;
            unsigned status = (ordered[i].kind ? 0x90u : 0x80u) | 13u;
            prev = ordered[i].tick;
            b = put_vlq(b, delta);
            *b++ = (unsigned char)status;
            *b++ = (unsigned char)(ordered[i].pitch & 0x7Fu);
            *b++ = (unsigned char)(ordered[i].vel & 0x7Fu);
        }
        b = meta(b, 0, 0x2F, 0, 0);
        blen = (unsigned)(b - body);
        if (p + 8 + blen > end) {
            return 0u;
        }
        p[0] = 'M'; p[1] = 'T'; p[2] = 'r'; p[3] = 'k';
        p = put32(p + 4, blen);
        for (i = 0; i < blen; i++) {
            *p++ = body[i];
        }
    }
    return (unsigned)(p - out);
}
