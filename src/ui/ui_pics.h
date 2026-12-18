/* Macro synth picture ids and ui_draw_picture() dispatcher. */
#ifndef UI_PICS_H
#define UI_PICS_H

#include "core/types.h"

typedef void (*UiTextFn)(void *canvas, const char *s, int x, int y, int grey);

void ui_draw_picture(u8 pic, UiTextFn text, void *canvas);

#endif