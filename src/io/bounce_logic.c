#include "bounce_logic.h"

/* 48000 * 60 * 10 / BL_TICKS_PER_QUARTER — applied per tick / bpm_x10 without 64-bit div. */
#define BL_FRAMES_PER_TICK 400000u

unsigned bl_frames(unsigned ticks, unsigned bpm_x10)
{
    unsigned q = ticks / bpm_x10;
    unsigned r = ticks % bpm_x10;

    return q * BL_FRAMES_PER_TICK + (r * BL_FRAMES_PER_TICK) / bpm_x10;
}

unsigned bl_note_ticks(unsigned note)
{
    static const unsigned short ticks[11] = {288, 144, 108, 72, 54, 48, 36, 27, 24, 18, 9};

    return note > 10u ? 18u : ticks[note];
}

unsigned bl_clip_ticks(unsigned len, unsigned note)
{
    if (len == 0u || len > 128u || note > 10u) {
        return 0u;
    }
    return len * bl_note_ticks(note);
}

unsigned bl_take_ticks(unsigned scene, unsigned clip)
{
    return clip != 0u && clip < scene ? clip : scene;
}

unsigned bl_loop_frames(unsigned start, unsigned end, unsigned scene)
{
    if (end == 0u || end < start || end - start >= scene) {
        return scene;
    }
    return end - start + 1u;
}

void bl_apply(BlSaved *s, const BlIo *io, int only_track)
{
    unsigned t;

    if (s->active) {
        return;
    }
    for (t = 0u; t < BL_TRACKS; t++) {
        s->mute[t] = (unsigned char)io->get_mute(t);
    }
    s->metro = (unsigned char)io->get_metro();
    s->active = 1u;
    io->set_metro(0u);
    if (only_track >= 0) {
        for (t = 0u; t < BL_TRACKS; t++) {
            io->set_mute(t, t == (unsigned)only_track ? 0u : 1u);
        }
    }
}

void bl_restore(BlSaved *s, const BlIo *io)
{
    unsigned t;

    if (!s->active) {
        return;
    }
    for (t = 0u; t < BL_TRACKS; t++) {
        io->set_mute(t, s->mute[t]);
    }
    io->set_metro(s->metro);
    s->active = 0u;
}
