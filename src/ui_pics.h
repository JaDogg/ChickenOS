#ifndef UI_PICS_H
#define UI_PICS_H

typedef void (*UiTextFn)(void *canvas, const char *s, int x, int y, int grey);

void ui_draw_picture(u8 pic, u8 sub, const u8 *slot_used, UiTextFn text, void *canvas);

#endif