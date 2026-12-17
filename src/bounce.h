/* BOUNCE: play the cursor scene once and write it (or one of its tracks) to a WAV. */
#ifndef BOUNCE_H
#define BOUNCE_H

enum { BN_IDLE = 0, BN_REC, BN_SAVE };

extern unsigned char bn_clip; /* 1: cursor track only, 0: whole scene */

unsigned bn_state(void);
unsigned bn_scene(void);
unsigned bn_track(void);
unsigned bn_frames(void);  /* one scene length at the project tempo */
#define BN_MAX_SECS 600u
unsigned bn_percent(void);
const char *bn_status(void);
void bn_clear(void);       /* drop the last message */
int bn_check(void);        /* 0 = cannot bounce, bn_status() says why */
void bn_default_name(unsigned char *name); /* 8 chars '_' padded + NUL */
void bn_start(const unsigned char *name);
void bn_step(void);        /* every draw */
void bn_abort(void);       /* safe at any time */

#endif
