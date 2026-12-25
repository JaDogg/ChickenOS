/* SMF UTIL: pick .mid files written by Chicken OS, then trim or append them into a new file. */
#ifndef CHICKEN_SMF_UTIL_H
#define CHICKEN_SMF_UTIL_H

#include "core/types.h"

enum { SU_TRIM = 0, SU_APPEND = 1, SU_SHIFT = 2, SU_FLIP = 3, SU_HUM = 4, SU_MODES };

extern u8 su_name[9];
extern u8 su_ncur;
extern char su_status[24];

void su_begin(u8 mode);          /* start a run: list the files, forget picks */
unsigned su_count(void);
unsigned su_cursor(void);
const char *su_name_at(unsigned i);
void su_move(int d);
int su_up(void);                 /* up a folder: 1 = went up, 0 = at the top */
u8 su_picked(void);              /* files read so far in this run (0..2) */
/* OK on the cursor row: a folder is entered (0); a file is read. Trim: loads and trims. Append: the first pick loads, the
 * second appends. Returns 1 when the result is ready to name, else 0 with su_status set. */
int su_pick(void);
/* SHIFT / FLIP / HUMANISE edit the loaded file in RAM; call after su_pick() returned 1. */
int su_shift(int semis, int ticks);              /* 0 ok, else su_status set (range) */
/* FLIP choices: reverse time, reverse pitch order, or time then pitch. */
enum { SU_FL_LR, SU_FL_UD, SU_FL_BOTH, SU_FL_N };
/* Both start from the file as picked, however often they are applied. 0 ok, else su_status set. */
int su_flip(int which);
int su_humanise(unsigned vel, unsigned time, unsigned gate, unsigned seed);
void su_name_default(void);
/* 0 = wrote, 1 = overwrite ask, 2 = error. */
int su_commit(void);
extern u8 su_back;               /* screen state to return to after naming (UTIL or GEN) */
struct GenCfgTag;
/* SMF GEN: build the part from the config into the same result slot; name it with su_name_gen. */
int su_gen(const void *cfg);     /* 0 ok, else su_status set */
void su_name_gen(const char *part, unsigned seed);
void su_overwrite_yes(void);
void su_overwrite_no(void);

#endif
