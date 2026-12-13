/* STK KIT from WAV: folder browser under SmplTrek/Pool and the WAV header check. */
#ifndef WAV_KIT_H
#define WAV_KIT_H

#include "macro_synth.h"

#define WK_ROWS 6u

void wk_open(void);                 /* (re)read the current folder */
unsigned wk_count(void);
unsigned wk_cursor(void);
const char *wk_name(unsigned i);    /* folder names end in '/' */
const char *wk_status(void);        /* last error, "" if none */
void wk_move(int d);
int wk_select(void);                /* 1 = a good WAV is now in ms_wav (ms_wav.on = 1) */
int wk_back(void);                  /* 1 = went up a folder, 0 = already at the top */
const char *wk_picked(void);        /* file name of ms_wav, no folder */

#endif
