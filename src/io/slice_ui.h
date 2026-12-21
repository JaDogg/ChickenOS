/* STK KIT slicer screen: waveform, region and cut markers, keys and knobs. */
#ifndef SLICE_UI_H
#define SLICE_UI_H

#include "ui_pics.h"

void sui_open(void);                 /* for the WAV in ms_wav; keeps the cuts of the same pick */
void sui_reset(void);                /* a new pick: forget the cuts */
void sui_step(void);                 /* a slice of the file scan */
void sui_draw(void *canvas, UiTextFn text);
void sui_key(u32 key);               /* SUI_* */
void sui_knob(int knob, int delta, int fine);  /* 0-3 = A-D, 4 = VALUE */
int sui_commit(void);                /* cuts -> ms_wav; 0 = reject (read err / pad too long) */

enum { SUI_UP, SUI_DOWN, SUI_LEFT, SUI_RIGHT };

#endif
