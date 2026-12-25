/* CHIP: chiptune oscillator for OSC2 (pulse, 4-bit wave, LFSR noise, POKEY-style poly). Pure DSP. */
#ifndef CHIP_DSP_H
#define CHIP_DSP_H

#include <stdint.h>

#include "core/types.h"

enum { CHIP_PULSE = 0, CHIP_WAVE = 1, CHIP_NOISE = 2, CHIP_POKEY = 3, CHIP_N_MODES = 4 };

#define CHIP_WAVE_STEPS 32 /* samples per cycle of the WAVE mode (4-bit steps) */
#define CHIP_N_WAVES 32 /* built-in WAVE cycles (src/synth/chip_wave_data.inc) */
#define CHIP_NOISE_MUL 8.0f /* LFSR clocks per cycle of the note frequency */

typedef struct {
    u32 lfsr;   /* NOISE / POKEY shift register */
    float nacc; /* clock accumulator for the LFSR / POKEY divider */
    u32 tog;    /* POKEY output flip-flop */
} chip_state_t;

void chip_reset(chip_state_t *s);

/* The mode a stored MODE byte plays: anything above POKY is POKY, as the knob shows it. */
int chip_mode_of(u32 byte);

/* Built-in WAVE cycle i (above the last one = the last one, like the knob): CHIP_WAVE_STEPS signed
 * 4-bit steps (-8..7). And its 4-char name. */
const int8_t *chip_wave_steps(unsigned i);
const char *chip_wave_name(unsigned i);

/* Pulse duty for a 0-1 knob: 12.5, 25, 50, 75 percent (4 equal knob steps). */
float chip_duty(float knob);

/* Register length (bits) and tap bit of POKEY poly counter 0..3 = poly4, 5, 9, 17. */
u32 chip_poly_len(u32 sel);
u32 chip_poly_tap(u32 sel);

/* One Fibonacci LFSR step on a `len`-bit register: feedback = bit0 ^ bit `tap`, shifted in at the top.
 * (len 15 tap 1 = Game Boy long noise, len 7 tap 1 = short noise.) */
u32 chip_lfsr_step(u32 reg, u32 len, u32 tap);

/* Render n samples (-1..1, before the caller's level) into out.
 *   mode    CHIP_*
 *   duty_k  0-1, PULSE duty (chip_duty)
 *   aux_k   0-1, NOISE: >= 0.5 selects the 7-bit register; POKEY: picks the poly counter
 *   crush_k 0-1, bit-crush: 0 = off, 1 = 5 levels (about 2-bit)
 *   wave    CHIP_WAVE_STEPS int8 steps (-8..7) for WAVE, see chip_wave_steps (may be 0 for other modes)
 *   phase   oscillator phase (u32 turns), advanced by dp each sample
 *   dt      phase increment per sample in turns (float), below 0.5 */
void chip_render(chip_state_t *s, int mode, float duty_k, float aux_k, float crush_k,
                 const int8_t *wave, uint32_t *phase, u32 dp, float dt, float *out, u32 n);

#endif
