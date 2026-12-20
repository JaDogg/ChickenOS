/* Public API for the Chicken OS SYNTH UI screen. */
#ifndef UI_SYNTH_H
#define UI_SYNTH_H

#include "core/str.h"
#include "ui_pics.h"

void ui_synth_init(void);
void ui_slot_rename_user(u8 slot);
const char *ui_slot_name(u8 slot);

void ui_chrome(void *canvas, UiTextFn text, const char *title, const char *hint);
void ui_synth_draw(void *canvas, u8 tab, u8 sub, UiTextFn text);
u8 ui_synth_focus(void);
u8 ui_synth_npage(u8 tab);
u8 ui_synth_pmax(u8 pi);
u8 synth_bar127(u8 pi, u8 v);   /* knob bar fill 0..127 */
void ui_synth_knob(u8 tab, u8 page, u8 enc, int delta);
void ui_synth_screen_key(u32 bit);
void ui_synth_value_turn(int delta);

#endif