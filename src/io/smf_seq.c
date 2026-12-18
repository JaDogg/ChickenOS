/* SMF V2: read the live sequences the stock sequencer plays and edits.
 * (The TRSQ blobs in RAM are project-load leftovers: not live, can belong to a
 * previously loaded project.)
 *   *SEQ_PTR -> 160 blocks of 2048 units; block = seq * 10 + track.
 *   unit = 8 bytes; byte0 pitch (0xFF empty), byte1 vel;
 *   unit index = step*stride + pad (drum stride 15, INST stride 8).
 *   TRACK_TYPE[track]: 1 LOOP, 2 SHOT, 3 INST, 4 DRUM, 5 MIDI, 0 empty.
 *   Track names: 8 bytes per track, separate DRUM and INST tables (may be empty). */
#include "smf_seq.h"
#include "bounce_logic.h"

#define SEQ_PTR    (*(const unsigned char *const volatile *)0xC14ECC94u)
#define TRACK_TYPE ((const volatile unsigned *)0xC16ED768u)
#define DRUM_NAMES ((const volatile unsigned char *)0xC1501750u)
#define INST_NAMES ((const volatile unsigned char *)0xC15017A0u)
#define TRACKS 10u
#define TYPE_INST 3u
#define TYPE_DRUM 4u
#define UNITS 2048u
#define CLIP_REC ((const volatile unsigned char *)0xC143A6E8u)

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

/* The clip's settings record (same one BOUNCE reads): byte 2 LEN, byte 4 NOTE. */
static const volatile unsigned char *clip_rec(unsigned kind, unsigned seq)
{
    return CLIP_REC + 140u * kidx[kind] + 1400u * seq;
}

unsigned seq_clip_len(unsigned kind, unsigned seq)
{
    unsigned len;

    if (kind >= ntracks || seq >= SEQ_COUNT) {
        return 16u;
    }
    len = clip_rec(kind, seq)[2];
    return len >= 1u && len <= 128u ? len : 16u;
}

unsigned seq_clip_step_ticks(unsigned kind, unsigned seq)
{
    if (kind >= ntracks || seq >= SEQ_COUNT) {
        return 18u;
    }
    return bl_note_ticks(clip_rec(kind, seq)[4]);
}

unsigned seq_note_count(unsigned kind, unsigned seq)
{
    const unsigned char *s = sqdt(kind, seq);
    unsigned i, n = 0, units;
    if (!s) {
        return 0;
    }
    units = seq_clip_len(kind, seq) * kstride[kind];
    if (units > UNITS) {
        units = UNITS;
    }
    for (i = 0; i < units; i++) {
        if (s[8u * i] != 0xFFu) {
            n++;
        }
    }
    return n;
}

unsigned seq_kind_of_track(unsigned track)
{
    unsigned k;

    for (k = 0; k < ntracks; k++) {
        if (kidx[k] == track) {
            break;
        }
    }
    return k < ntracks ? k : SEQ_KINDS;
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

/* The unit at (step, pad) as pitch | vel << 8; EMPTY past the end or unused. */
#define EMPTY 0xFFFFFFFFu
static unsigned cell(const unsigned char *s, unsigned stride, unsigned pad, int step)
{
    unsigned i;

    if (step < 0) {
        return EMPTY;
    }
    i = (unsigned)step * stride + pad;
    if (i >= UNITS || s[8u * i] == 0xFFu) {
        return EMPTY;
    }
    return (unsigned)s[8u * i] | ((unsigned)s[8u * i + 1u] << 8);
}

static SmfEvent *note(SmfEvent *ev, unsigned tick, unsigned kind, unsigned unit, unsigned track)
{
    ev->tick = tick;
    ev->kind = kind;
    ev->pitch = unit & 0xFFu;
    ev->vel = kind ? unit >> 8 : 0u;
    ev->track = track;
    return ev + 1;
}

unsigned seq_last_tick(unsigned kind, unsigned seq)
{
    return kind < ntracks ? seq_clip_len(kind, seq) : 0u;
}

/* INST: equal consecutive units on a pad are one held note. DRUM: every
 * unit is a hit with a one step gate. Steps at or past the clip LEN are empty. */
unsigned seq_tick_events(unsigned kind, unsigned seq, unsigned tick, SmfEvent *out)
{
    const unsigned char *s = sqdt(kind, seq);
    SmfEvent *p = out;
    unsigned pad, stride, ty, len;
    int t = (int)tick;

    if (!s) {
        return 0;
    }
    stride = kstride[kind];
    ty = kinst[kind];
    len = seq_clip_len(kind, seq);
    for (pad = 0; pad < stride; pad++) {
        unsigned now = tick < len ? cell(s, stride, pad, t) : EMPTY;
        unsigned was = tick <= len ? cell(s, stride, pad, t - 1) : EMPTY;

        if (ty == 0u) {
            if (was != EMPTY) {
                p = note(p, tick, 0u, was, ty);
            }
            if (now != EMPTY) {
                p = note(p, tick, 1u, now, ty);
            }
            continue;
        }
        if (now != EMPTY && now != was) {
            p = note(p, tick, 1u, now, ty);
        }
        /* a held note ends here (also at the clip end) */
        if (was != EMPTY && now != was) {
            p = note(p, tick, 0u, was, ty);
        }
    }
    return (unsigned)(p - out);
}
