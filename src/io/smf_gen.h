/* SMF GEN: makes one musical part (chords, bass, melody or support) as an INST-track song.
 * Pure C, no firmware calls. The same root, scale, progression, bars and seed give the same
 * chord sequence for every part, so separate files fit together. The humanise knobs never
 * change which notes are played, only velocity, start (at most 1 tick) and length. */
#ifndef SMF_GEN_H
#define SMF_GEN_H

#include "smf_edit.h"

enum { GP_CHORDS = 0, GP_BASS, GP_MELODY, GP_SUPPORT, GP_N };
/* chord styles */
enum { GS_BLOCK = 0, GS_STRUM, GS_PULSE, GS_CHORD_N };
/* bass styles: ROOT = the DENS root pattern, then moving lines */
enum { GB_ROOT = 0, GB_OCTAVE, GB_WALK, GB_FUNK, GB_ARP, GB_N };
/* support styles */
enum { GU_UP = 0, GU_DOWN, GU_UPDOWN, GU_RANDOM, GU_PAD, GU_N };

#define GEN_SCALES 9u
#define GEN_PROGS 8u  /* the last one picks from the seed */

typedef struct {
    unsigned char part;     /* GP_* */
    unsigned char style;    /* GS_* chords, GB_* bass, GU_* support, else ignored */
    unsigned char root;     /* 0..11, C = 0 */
    unsigned char scale;    /* 0..GEN_SCALES-1 */
    unsigned char prog;     /* 0..GEN_PROGS-1 */
    unsigned char bars;     /* 2, 4 or 8 */
    unsigned char density;  /* 1..4 */
    unsigned char hum_vel;  /* 0..10 each, 0 = off */
    unsigned char hum_time;
    unsigned char hum_gate;
    unsigned short seed;
    unsigned tempo_x10;     /* BPM * 10 */
} GenCfg;

void gen_defaults(GenCfg *c);
/* Fills *s. Returns SE_OK, or SE_TOO_BIG if the part did not fit (the part is cut short). */
int gen_make(const GenCfg *c, SeSong *s);

const char *gen_root_name(unsigned root);
const char *gen_scale_name(unsigned scale);
const char *gen_prog_name(unsigned prog);
const char *gen_part_name(unsigned part);
const char *gen_style_name(unsigned part, unsigned style);

#endif
