#ifndef UI_PRESETS_H
#define UI_PRESETS_H

#include "macro_synth.h"

#define UI_PRESET_COUNT 10u

void ui_preset_apply(ms_config_t *c, u8 which);
void ui_preset_seed(void);
void ui_preset_pick(int d);
const char *ui_preset_name(u8 which);
extern u8 ui_preset_cur;

#endif