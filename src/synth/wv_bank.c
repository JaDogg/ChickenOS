#include "wv_bank.h"

#include "wv_bank_data.inc"

const int16_t *wv_bank_wave(unsigned i)
{
    i %= WV_N_WAVES;
    return WV_DATA[i];
}

const char *wv_bank_name(unsigned i)
{
    i %= WV_N_WAVES;
    return WV_NAMES[i];
}