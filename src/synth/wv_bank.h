/* Wavetable bank for the WV oscillator — 24 cycles × 512 int16 samples. */
#ifndef WV_BANK_H
#define WV_BANK_H

#include <stdint.h>

#include "core/types.h"

#define WV_N_WAVES 24
#define WV_LEN 512

const int16_t *wv_bank_wave(unsigned i);
const char *wv_bank_name(unsigned i);

#endif