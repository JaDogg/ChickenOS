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

/* Format 1, division 72, channel 13, conductor plus one chunk per track
 * that has events. Returns bytes written, or 0 if the buffer is too small. */
unsigned smf_build(unsigned char *out, unsigned cap,
                   const SmfEvent *ev, unsigned n, unsigned tempo_x10);

#endif
