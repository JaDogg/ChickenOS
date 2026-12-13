/* SMF V2: read the live sequences the stock sequencer plays and edits.
 * (The TRSQ blobs in RAM are project-load leftovers: not live, can belong to a
 * previously loaded project.)
 *   *SEQ_PTR -> 160 blocks of 2048 units; block = seq * 10 + track.
 *   unit = 8 bytes; byte0 pitch (0xFF empty), byte1 vel;
 *   unit index = step*stride + pad (drum stride 15, INST stride 8).
 *   TRACK_TYPE[track]: 1 LOOP, 2 SHOT, 3 INST, 4 DRUM, 5 MIDI, 0 empty.
 *   Track names: 8 bytes per track, separate DRUM and INST tables (may be empty). */
#include "smf_seq.h"

#define SEQ_PTR    (*(const unsigned char *const volatile *)0xC14ECC94u)
#define TRACK_TYPE ((const volatile unsigned *)0xC16ED768u)
#define DRUM_NAMES ((const volatile unsigned char *)0xC1501750u)
#define INST_NAMES ((const volatile unsigned char *)0xC15017A0u)
#define TRACKS 10u
#define TYPE_INST 3u
#define TYPE_DRUM 4u
#define UNITS 2048u
#define DRUM_GATE 6u

static const unsigned char *seq_base;
static unsigned kstride[SEQ_KINDS];
static unsigned char kinst[SEQ_KINDS];
static unsigned char kidx[SEQ_KINDS];
static char kname[SEQ_KINDS][5];
static unsigned char knamed[SEQ_KINDS];
static unsigned ntracks;

unsigned seq_track_count(void) { return ntracks; }
unsigned seq_track_inst(unsigned t) { return t < ntracks ? kinst[t] : 0u; }
const char *seq_track_name(unsigned t) { return t < ntracks ? kname[t] : "????"; }

/* Filename stem: track number (1-9, A = 10) + name without '_' padding, or TRK. */
unsigned seq_file_stem(unsigned t, char *out)
{
    const char *name;
    unsigned n = 4u, i;
    if (t >= ntracks) {
        return 0;
    }
    name = knamed[t] ? kname[t] : "TRK";
    if (!knamed[t]) {
        n = 3u;
    }
    while (n && name[n - 1u] == '_') {
        n--;
    }
    out[0] = "123456789A"[kidx[t]];
    for (i = 0; i < n; i++) {
        out[1u + i] = name[i];
    }
    return 1u + n;
}

static void take_name(unsigned t, unsigned track)
{
    const volatile unsigned char *src = (kinst[t] ? INST_NAMES : DRUM_NAMES) + 8u * track;
    unsigned i, n = 0;
    for (i = 0; i < 4u; i++) {
        unsigned char c = src[i];
        if (c == 0u) {
            break;
        }
        if (c >= 'a' && c <= 'z') {
            c = (unsigned char)(c - 32u);
        }
        kname[t][n++] = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? (char)c : '_';
    }
    knamed[t] = n != 0u;
    if (n == 0u) { /* unnamed: TRK1..TRK9, TK10 */
        kname[t][0] = 'T';
        if (track < 9u) {
            kname[t][1] = 'R'; kname[t][2] = 'K'; kname[t][3] = (char)('1' + track);
        } else {
            kname[t][1] = 'K'; kname[t][2] = '1'; kname[t][3] = '0';
        }
        n = 4u;
    }
    while (n < 4u) {
        kname[t][n++] = '_';
    }
    kname[t][4] = 0;
}

unsigned seq_scan(void)
{
    const unsigned char *base = SEQ_PTR;
    unsigned track;
    ntracks = 0;
    seq_base = 0;
    if ((unsigned)base < 0xC0000000u || (unsigned)base >= 0xC8000000u || ((unsigned)base & 3u)) {
        return 0;
    }
    seq_base = base;
    for (track = 0; track < TRACKS && ntracks < SEQ_KINDS; track++) {
        unsigned type = TRACK_TYPE[track];
        if (type != TYPE_INST && type != TYPE_DRUM) {
            continue;
        }
        kidx[ntracks] = (unsigned char)track;
        kinst[ntracks] = type == TYPE_INST;
        kstride[ntracks] = type == TYPE_INST ? 8u : 15u;
        take_name(ntracks, track);
        ntracks++;
    }
    return ntracks;
}

/* First unit of (track slot, sequence). */
static const unsigned char *sqdt(unsigned kind, unsigned seq)
{
    if (kind >= ntracks || seq >= SEQ_COUNT || !seq_base) {
        return 0;
    }
    return seq_base + (seq * TRACKS + kidx[kind]) * UNITS * 8u;
}

unsigned seq_note_count(unsigned kind, unsigned seq)
{
    const unsigned char *s = sqdt(kind, seq);
    unsigned i, n = 0;
    if (!s) {
        return 0;
    }
    for (i = 0; i < UNITS; i++) {
        if (s[8u * i] != 0xFFu) {
            n++;
        }
    }
    return n;
}

unsigned seq_first_used(unsigned *kind, unsigned *seq)
{
    unsigned k, q;
    for (k = 0; k < ntracks; k++) {
        for (q = 0; q < SEQ_COUNT; q++) {
            if (seq_note_count(k, q)) {
                *kind = k;
                *seq = q;
                return 1;
            }
        }
    }
    return 0;
}

unsigned seq_events(unsigned kind, unsigned seq, SmfEvent *ev, unsigned cap, unsigned *notes)
{
    const unsigned char *s = sqdt(kind, seq);
    unsigned stride = kind < ntracks ? kstride[kind] : 0;
    unsigned ty = kind < ntracks ? kinst[kind] : 0u;
    unsigned char op[15], ov[15];
    unsigned oe[15], os[15], ocnt[15];
    unsigned n = 0, i, pad, nn = 0;
    if (!s || !stride) {
        *notes = 0;
        return 0;
    }
    for (pad = 0; pad < 15u; pad++) {
        ocnt[pad] = 0;
    }
#define FLUSH(P) do { \
        unsigned off_ = (ty == 0u && ocnt[P] == 1u) ? os[P] + DRUM_GATE : oe[P]; \
        if (n + 2u <= cap) { \
            ev[n].tick = os[P]; ev[n].kind = 1; ev[n].pitch = op[P]; ev[n].vel = ov[P]; ev[n].track = (unsigned char)ty; n++; \
            ev[n].tick = off_; ev[n].kind = 0; ev[n].pitch = op[P]; ev[n].vel = 0; ev[n].track = (unsigned char)ty; n++; \
        } \
        nn++; ocnt[P] = 0; \
    } while (0)
    for (i = 0; i < UNITS; i++) {
        const unsigned char *u = s + 8u * i;
        unsigned tick = i / stride;
        if (u[0] == 0xFFu) {
            continue;
        }
        pad = i % stride;
        if (ocnt[pad] && op[pad] == u[0] && ov[pad] == u[1] && oe[pad] == tick) {
            oe[pad] = tick + 1u;
            ocnt[pad]++;
        } else {
            if (ocnt[pad]) {
                FLUSH(pad);
            }
            op[pad] = u[0];
            ov[pad] = u[1];
            os[pad] = tick;
            oe[pad] = tick + 1u;
            ocnt[pad] = 1u;
        }
    }
    for (pad = 0; pad < stride; pad++) {
        if (ocnt[pad]) {
            FLUSH(pad);
        }
    }
    *notes = nn;
    return n;
}
