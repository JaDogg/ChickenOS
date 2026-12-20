/* Wavetable oscillator DSP — band-limited cycles and 8 morph modes. Freestanding float helpers. */
#ifndef WV_DSP_H
#define WV_DSP_H

#include <stdint.h>

#define WV_CYC 512

enum {
    WV_XFADE,
    WV_SPEC,
    WV_PM,
    WV_FM,
    WV_RING,
    WV_SYNC,
    WV_FOLD,
    WV_XOR,
    WV_N_MODES
};

/* Band-limit: cycle[WV_CYC] = sum of harmonics 1..max_harm of the int16 wave (DFT, drop DC),
 * scaled by 1/32768. max_harm clamped to 1..WV_CYC/2-1. */
void wv_band_limit(float *cycle, const int16_t *wave, int max_harm);

/* Read cycle at phase in turns [0,1) with linear interpolation, wrapping. */
float wv_read(const float *cycle, float phase);

/* Spectral morph: out[WV_CYC] = one cycle whose harmonics 1..max_harm glide from those of cycA
 * (morph 0) to those of cycB (morph 1): levels blend linearly, phases by the blend of the unit
 * phasors. Harmonics above max_harm and DC are dropped. */
void wv_spec_morph(float *out, const float *cycA, const float *cycB, float morph, int max_harm);

/* Read-phase bend: warp in [0,1], 0 = identity. Exponent bend on each half-cycle with mirror. */
float wv_warp_phase(float phase, float warp);

/* One morph sample; advances phA and phB by dA and dB (turns) and wraps. mode wraps modulo WV_N_MODES.
 * morph and warp in [0,1]. Output roughly [-1,1].
 * WV_SPEC: plays cycA as is. The caller passes the cycle made by wv_spec_morph there. */
float wv_sample(const float *cycA, const float *cycB, int mode, float morph, float warp,
              float *phA, float dA, float *phB, float dB);

#endif