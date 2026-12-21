/* SMF edit: read our own exported .mid files, trim, append, write. Pure C, no firmware calls.
 * Only files written by smf_format.c are understood: format 1, division 72, a conductor track
 * (tempo + 4/4), then an optional "drum" track (channel 10) and an optional "inst" track
 * (channel 1) holding explicit-status note on/off. Anything else is refused with an error. */
#ifndef SMF_EDIT_H
#define SMF_EDIT_H

#include "smf_format.h"

#define SE_MAX 1536u        /* note events held (on + off) */
#define SE_BAR 288u         /* ticks in one 4/4 bar at division 72 */
#define SE_MAX_END 0x40000u /* longest song end / delta accepted (262144 ticks); bigger files are refused */

typedef struct {
    unsigned tick;
    unsigned char kind;     /* 1 note-on, 0 note-off */
    unsigned char pitch;
    unsigned char vel;
    unsigned char track;    /* 0 drum, 1 inst (same as SmfEvent.track) */
} SeEv;

typedef struct {
    SeEv ev[SE_MAX];
    unsigned n;
    unsigned end;           /* end-of-track tick */
    unsigned tempo_x10;     /* BPM * 10 */
    unsigned mask;          /* bit 0 drum, bit 1 inst */
} SeSong;

enum {
    SE_OK = 0,
    SE_NOT_SMF,     /* no MThd / truncated */
    SE_FORMAT,      /* not format 1 */
    SE_DIVISION,    /* not 72 ticks per quarter */
    SE_TRACKS,      /* track layout is not conductor + drum/inst */
    SE_META,        /* unsupported meta event (tempo change, markers, ...) */
    SE_EVENT,       /* unsupported event (running status, CC, ...) */
    SE_TIMESIG,     /* not 4/4 */
    SE_TOO_BIG,     /* more than SE_MAX note events */
    SE_EMPTY,       /* no notes */
    SE_MIXED,       /* append: files hold different tracks */
    SE_TEMPO,       /* append: files have different tempo */
    SE_IO,          /* reader or writer failed */
    SE_RANGE        /* shift: a note would leave 0..127 */
};

/* Short status text (23 chars at most), e.g. "NOT FORMAT 1". */
const char *se_err_text(int err);

/* Fills dst with up to n bytes, returns how many (0 = end of file). */
typedef int (*se_read_fn)(void *ctx, unsigned char *dst, unsigned n);

/* Replace *s with the file. On error *s is empty. Returns SE_OK or an SE_ code. */
int se_load(SeSong *s, se_read_fn rd, void *ctx);

/* Add a second file after the first: its events are shifted by s->end (no bar rounding).
 * Both files must have the same tracks and tempo. On error *s is unchanged. */
int se_append(SeSong *s, se_read_fn rd, void *ctx);

/* Drop the rests at the start and end: the first note starts at tick 0 and the song ends at the last
 * note-off. Rests inside the song stay. */
int se_trim(SeSong *s);

/* SHIFT: pitch by `semis` (inst track only; drums untouched) and time by `ticks` (all tracks).
 * Time wraps inside the loop 0..s->end; a note that would run past the end is cut at s->end.
 * Returns SE_RANGE (song unchanged) if any inst pitch would leave 0..127, else SE_OK. */
int se_shift(SeSong *s, int semis, int ticks);

/* FLIP vertical: mirror inst pitches around the middle of their lowest..highest (drums untouched).
 * FLIP horizontal: play the loop backwards (tick -> end - tick, on/off swapped), all tracks. */
void se_flip_v(SeSong *s);
void se_flip_h(SeSong *s);

/* HUMANISE: velocity +-(2*vel) (clamped 1..127); each note starts 1 tick early/late with
 * chance time*10 %; each note is shortened by 0..2*gate ticks (at most len/4, min 4 ticks long).
 * Knobs are 0..10, 0 = off. The same seed gives the same result. Pitches never change. */
void se_humanise(SeSong *s, unsigned vel, unsigned time, unsigned gate, unsigned seed);

/* Write the song. buf/cap is the chunk buffer; sink gets the file bytes. Returns SE_OK or SE_IO. */
int se_write(const SeSong *s, unsigned char *buf, unsigned cap, smf_sink sink, void *kctx);

#endif
