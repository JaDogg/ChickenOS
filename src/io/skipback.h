/* Skipback: ring buffer of the last SB_SECS of rendered output -> WAV. */
#ifndef SKIPBACK_H
#define SKIPBACK_H

#include "bounce_stream.h"
#include "normalise.h"

#define SB_RATE 48000u
#define SB_SECS 16u
#define SB_FRAMES (SB_SECS * SB_RATE)
#define SB_BYTES (SB_FRAMES * 4u) /* stereo int16 */

/* HELD: disarmed, the buffer is frozen and waits to be saved */
enum { SB_OFF = 0, SB_REC, SB_HELD, SB_SAVING, SB_STREAM };

unsigned sb_state(void);
unsigned sb_filled(void);  /* frames held, <= SB_FRAMES */
unsigned sb_blocks(void);  /* audio blocks tapped since boot */
unsigned sb_percent(void); /* save progress */
const char *sb_status(void);

void sb_start(void); /* task context only: allocates */
void sb_stop(void);
void sb_hold(void); /* disarm, keep the buffer */
void sb_save(const unsigned char *name);  /* 8 chars, '_' padded */
void sb_step(void);  /* every EXTRA draw: re-tap, write one chunk */
void sb_abort(void); /* drop a save in progress */
void sb_rehook(void); /* re-install render tap if stock replaced it */
void sb_hold_hint(void); /* REC with no audio yet (stay in REC) */

/* BOUNCE borrows the ring and the tap. sb_lend() ends skipback and returns
 * SB_FRAMES frames (0: no memory or busy); sb_feed() taps into the stream
 * while the sequencer plays; sb_stop() gives everything back. */
unsigned *sb_lend(void);
void sb_feed(Bs *stream);
const BsIo *sb_file_io(const unsigned char *name); /* Pool/Audio/<name>.wav */
/* NORMALISE ON: a closed bounce file is left under its temp name; this hands it
 * to `job` (1), else there is nothing left to do (0). */
int sb_file_normalise(nz_job_t *job, unsigned frames);
int sb_name_taken(const unsigned char *name);       /* 8 chars, '_' padded */

#endif
