/* BOUNCE (scene loop to WAV): transport state and mute/metro bookkeeping — no hardware. */
#ifndef CHICKEN_BOUNCE_LOGIC_H
#define CHICKEN_BOUNCE_LOGIC_H

#define BL_TICKS_PER_QUARTER 72u
#define BL_TRACKS 10u

/* Audio frames at 48000 Hz for tick span at bpm_x10 (200..3000). */
unsigned bl_frames(unsigned ticks, unsigned bpm_x10);

/* One pass of a clip in ticks: len steps (1..128) of note code 0..10
 * (1/1, 1/2, 1/4., 1/4, 1/8., 1/4T, 1/8, 1/16., 1/8T, 1/16, 1/32). 0 = not valid. */
unsigned bl_clip_ticks(unsigned len, unsigned note);
/* Ticks in one step of a NOTE code; an invalid code gives 18 (1/16). */
unsigned bl_note_ticks(unsigned note);
/* The clip, never past the scene; the scene when the clip is not valid. */
unsigned bl_take_ticks(unsigned scene, unsigned clip);

/* One pass of a LOOP clip in 48 kHz frames from its START and END (END is the
 * last frame, 0 = empty slot), never past the scene; the scene when not valid. */
unsigned bl_loop_frames(unsigned start, unsigned end, unsigned scene);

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