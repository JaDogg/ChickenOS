/* Record-while-writing WAV stream: one queue between the audio interrupt
 * (bs_push, the only writer of wr) and the UI task (everything else, the only
 * writer of rd). Frames are stereo int16 packed L low, R high. Plain C, file
 * access passed in, so the host tests can run all of it. */
#ifndef BOUNCE_STREAM_H
#define BOUNCE_STREAM_H

#define BS_HEADER_BYTES 44u

enum { BS_IDLE = 0, BS_RUN, BS_DONE, BS_SILENT, BS_OVERRUN,
       BS_OPEN_ERR, BS_WRITE_ERR, BS_CLOSE_ERR };

typedef struct {
    int (*open)(void *ctx);                                /* 0 = ok */
    int (*write)(void *ctx, const void *p, unsigned bytes); /* 0 = ok */
    int (*close)(void *ctx);   /* finish the file and give it its name, 0 = ok */
    void (*remove)(void *ctx); /* drop an unfinished file: close it if open, delete it */
    void *ctx;
} BsIo;

typedef struct {
    unsigned *ring;
    unsigned cap;   /* frames the ring holds */
    unsigned total; /* frames the file will have */
    unsigned lead;  /* frames to drop before the first kept one */
    volatile unsigned skipped; /* of lead, dropped so far */
    unsigned in;    /* producer's index into ring */
    unsigned out;   /* consumer's index into ring */
    volatile unsigned wr, rd; /* frames pushed / taken, never wrap */
    volatile unsigned state, overrun;
    unsigned any;   /* OR of all frames taken: 0 = silence */
    const BsIo *io;
} Bs;

/* Open the file and write the header through `buf` (>= BS_HEADER_BYTES).
 * Returns 1 and state BS_RUN, or 0 with the error state and no file. */
int bs_begin(Bs *b, unsigned *ring, unsigned cap, unsigned total,
             unsigned *buf, const BsIo *io);
/* Before the first bs_push: drop `frames` first, then keep `total`. */
void bs_lead(Bs *b, unsigned frames);
/* Any audio seen yet, dropped or kept. */
int bs_heard(const Bs *b);
/* Interrupt side: frames past `total` are ignored; a block that does not fit
 * sets overrun and nothing is overwritten. */
void bs_push(Bs *b, const float *l, const float *r, unsigned n);
/* Task side: write up to max_chunks chunks of `chunk` frames (the last may be
 * shorter), each copied into `buf` first so its ring space is free while the
 * card is busy. Returns the state; any state but BS_RUN is final. */
unsigned bs_step(Bs *b, unsigned *buf, unsigned chunk, unsigned max_chunks);
void bs_abort(Bs *b); /* running: drop the file */
int bs_full(const Bs *b); /* every frame has been captured */
unsigned bs_percent(const Bs *b); /* written so far */
void bs_header(unsigned char *h, unsigned frames);

#endif
