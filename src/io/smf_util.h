/* SMF UTIL: pick .mid files written by Chicken OS, then trim or append them into a new file. */
#ifndef CHICKEN_SMF_UTIL_H
#define CHICKEN_SMF_UTIL_H

#include "core/types.h"

enum { SU_TRIM = 0, SU_APPEND = 1 };

extern u8 su_name[9];
extern u8 su_ncur;
extern char su_status[24];

void su_begin(u8 mode);          /* start a run: list the files, forget picks */
unsigned su_count(void);
unsigned su_cursor(void);
const char *su_name_at(unsigned i);
void su_move(int d);
u8 su_picked(void);              /* files read so far in this run (0..2) */
/* Read the file under the cursor. Trim: loads and trims. Append: the first pick loads, the
 * second appends. Returns 1 when the result is ready to name, else 0 with su_status set. */
int su_pick(void);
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
