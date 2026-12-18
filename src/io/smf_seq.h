/* Live sequencer track scan and per-tick note export for SMF. */
#ifndef CHICKEN_SMF_SEQ_H
#define CHICKEN_SMF_SEQ_H
#include "smf_format.h"
/* Live sequence export (V2). One slot per DRUM/INST track, in track order. */
#define SEQ_KINDS 8u /* max tracks; "kind" args below are track slots */
#define SEQ_COUNT 16u
/* Read the live track table; returns number of DRUM/INST tracks. */
unsigned seq_scan(void);
/* kind of a project track, SEQ_KINDS if it is not a DRUM/INST track */
unsigned seq_kind_of_track(unsigned track);
/* Tracks found by seq_scan (0..SEQ_KINDS). */
unsigned seq_track_count(void);
unsigned seq_track_inst(unsigned t);          /* 1 = INST, 0 = DRUM */
unsigned seq_file_stem(unsigned t, char *out); /* <= 5 chars, returns length */
const char *seq_track_name(unsigned t);       /* 4 chars A-Z0-9_, NUL-terminated */
/* Notes in (kind, seq), 0 if none/not found. */
unsigned seq_note_count(unsigned kind, unsigned seq);
/* Events of (kind, seq) at one tick, unsorted; out holds SMF_TICK_MAX.
 * Ticks run 0 .. seq_last_tick(kind). */
unsigned seq_tick_events(unsigned kind, unsigned seq, unsigned tick, SmfEvent *out);
unsigned seq_last_tick(unsigned kind, unsigned seq); /* the clip LEN in steps */
/* The clip's LEN in steps (1..128, else 16) and ticks per step from its NOTE. */
unsigned seq_clip_len(unsigned kind, unsigned seq);
unsigned seq_clip_step_ticks(unsigned kind, unsigned seq);
/* First (kind,seq) with notes at/after the given start; returns 1 if found. */
unsigned seq_first_used(unsigned *kind, unsigned *seq);
#endif
