/* BOUNCE (scene loop to WAV): transport state and mute/metro bookkeeping — no hardware. */
#ifndef CHICKEN_BOUNCE_LOGIC_H
#define CHICKEN_BOUNCE_LOGIC_H

#define BL_TICKS_PER_QUARTER 72u
#define BL_TRACKS 10u

/* Audio frames at 48000 Hz for tick span at bpm_x10 (200..3000). */
unsigned bl_frames(unsigned ticks, unsigned bpm_x10);

typedef struct {
    unsigned (*get_mute)(unsigned t);
    void (*set_mute)(unsigned t, unsigned v);
    unsigned (*get_metro)(void);
    void (*set_metro)(unsigned v);
} BlIo;

typedef struct {
    unsigned char mute[BL_TRACKS];
    unsigned char metro;
    unsigned char active;
} BlSaved;

/* Snapshot mutes/metro and turn metronome off. only_track >= 0: solo that track; -1: keep mutes. */
void bl_apply(BlSaved *s, const BlIo *io, int only_track);

/* Restore snapshot; safe to call repeatedly (no-op when not active). */
void bl_restore(BlSaved *s, const BlIo *io);

#endif