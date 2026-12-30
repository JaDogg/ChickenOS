/* Global Chicken OS settings, kept on the card in SmplTrek/ChickenOS.cfg. */
#ifndef CHICKEN_SETTINGS_H
#define CHICKEN_SETTINGS_H

#include "core/types.h"

#define ST_LEVELS 4u /* 0, -1, -3, -6 dBFS */
#define ST_LEVEL_DEFAULT 1u

extern u8 st_normalise; /* 0 off (default), 1 on */
extern u8 st_level;     /* index below ST_LEVELS */

void st_load(void); /* missing or bad file: defaults */
int st_save(void);  /* 0 = ok */

#endif
