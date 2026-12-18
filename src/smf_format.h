/* Pure SMF writer. No firmware calls. Host tests compile this file alone. */
#ifndef SMF_FORMAT_H
#define SMF_FORMAT_H

typedef struct {
    unsigned tick;
    unsigned kind;   /* 1 note-on, 0 note-off */
    unsigned pitch;
    unsigned vel;
    unsigned track;  /* 0 drum, 1 inst */
} SmfEvent;

#define SMF_TICK_MAX 48u /* events in one tick: 15 pads, on + up to 2 offs */

/* Fills out with the events of one track at one tick, in any order. */
typedef unsigned (*smf_source)(const void *ctx, unsigned track, unsigned tick, SmfEvent *out);
/* Takes the next bytes of the file; non-zero stops the export. */
typedef int (*smf_sink)(void *ctx, const unsigned char *data, unsigned n);

/* Source ticks are steps; every delta (and the end of track at last_tick) is
 * multiplied by step_ticks. track_mask: bit 0 drum (channel 10), bit 1 inst
 * (channel 1); the file has the conductor plus the masked tracks.
 * Writes the file through buf (cap bytes) to sink, so any length fits.
 * Returns 0, or non-zero if the sink failed. */
int smf_stream(smf_source src, const void *sctx, unsigned last_tick,
               unsigned step_ticks, unsigned tempo_x10, unsigned track_mask,
               unsigned char *buf, unsigned cap, smf_sink sink, void *kctx);

/* Format 1, division 72, drum channel 10, inst channel 1, conductor plus both
 * tracks. Returns bytes written, or 0 if the buffer is too small. */
unsigned smf_build(unsigned char *out, unsigned cap,
                   const SmfEvent *ev, unsigned n, unsigned tempo_x10);

#endif
