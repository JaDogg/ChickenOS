/* Slice points for STK KIT from WAV. Pure logic: no firmware calls, no statics, host-testable. */
#ifndef CHICKEN_SLICE_H
#define CHICKEN_SLICE_H

#define SL_PADS 15u
#define SL_HOP 256u      /* onset analysis hop, frames */
#define SL_HISTORY 8u
#define SL_MIN_GAP 9u    /* hops: closer hits are one hit */
#define SL_MIN_LEN 64u   /* shortest slice, frames */

enum { SL_EQUAL = 0, SL_HITS = 1, SL_MANUAL = 2 };

/* Invariant: cut[0] = start < cut[1] < ... < cut[n] = end <= frames, every slice >= SL_MIN_LEN
 * (unless the file itself is shorter: then n = 1, start 0, end = frames). */
typedef struct {
    unsigned frames;              /* file length */
    unsigned cut[SL_PADS + 1u];
    unsigned char want;           /* pads asked for, 1..15 */
    unsigned char n;              /* slices there are, 1..want */
    unsigned char mode;           /* SL_* */
} sl_t;

/* The 14 strongest hits, fed in order from the region's first frame. */
typedef struct {
    unsigned at[SL_PADS - 1u];    /* frames from the first frame fed (hop aligned, never 0) */
    unsigned strength[SL_PADS - 1u];
    unsigned history[SL_HISTORY];
    unsigned history_sum, energy, in_hop, hop, run_hop, run_strength;
    unsigned char count, history_at, run_open, channels;
} sl_onsets_t;

void sl_init(sl_t *s, unsigned frames);                 /* start 0, end = frames, 8 pads, EQUAL */
unsigned sl_start(const sl_t *s);
unsigned sl_end(const sl_t *s);
void sl_equal(sl_t *s);                                 /* re-cut start..end into want equal slices */
void sl_hits(sl_t *s, const sl_onsets_t *o);            /* cut at the want-1 strongest hits */
void sl_set_pads(sl_t *s, int delta);                   /* want += delta, clamped; re-cuts EQUAL */
void sl_move_start(sl_t *s, int delta);                 /* re-cuts EQUAL */
void sl_move_end(sl_t *s, int delta);                   /* re-cuts EQUAL */
void sl_move_cut(sl_t *s, unsigned i, int delta);       /* 0 < i < n, stays between neighbours; MANUAL */

void sl_onset_reset(sl_onsets_t *o, unsigned channels);
void sl_onset_feed(sl_onsets_t *o, const short *pcm, unsigned frames);
void sl_onset_finish(sl_onsets_t *o);                   /* closes the last run; call once */

#endif
