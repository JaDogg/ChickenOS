// Shared list and menu row renderers.
#ifndef UI_LIST_H
#define UI_LIST_H

typedef void (*UiTextFn)(void *canvas, const char *s, int x, int y, int grey);

void ui_list_invert_band(int y, int h);
void ui_list_slot_row(UiTextFn t, void *cv, int y, int sel, const char *s, int used);
void ui_list_pick_row(UiTextFn t, void *cv, int y, int sel, int tx, const char *s);
void ui_list_kitcfg_row(UiTextFn t, void *cv, int y, int sel, const char *label, const char *value);
void ui_list_caret_row(UiTextFn t, void *cv, int y, int sel, const char *s);

#endif