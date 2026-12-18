// Factory synth preset names and parameter tables.
#ifndef SYNTH_FACTORY_PRESETS_H
#define SYNTH_FACTORY_PRESETS_H

#include "macro_synth.h"

#define UI_PRESET_COUNT 10u

void ui_preset_apply(ms_config_t *c, u8 which);
void ui_preset_seed(void);
const char *ui_preset_name(u8 which);

#endif