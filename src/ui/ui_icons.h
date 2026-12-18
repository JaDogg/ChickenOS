/* UI icon ids and ui_icon() bitmap blit. */
#ifndef UI_ICONS_H
#define UI_ICONS_H
#include "ui_gfx.h"
enum { ICON_CHICK, ICON_PLAY, ICON_STOP, ICON_REC, ICON_INFO, ICON_SYNTH,
       ICON_MIDI, ICON_DISK, ICON_WARN, ICON_OK, ICON_ARR_L, ICON_ARR_R,
       ICON_LOCK, ICON_W_SIN, ICON_W_SAW, ICON_W_SQR, ICON_W_TRI, ICON_W_NZ,
       ICON_W_SH, ICON_N };
void ui_icon(int id, int x, int y, u8 g);
#endif
