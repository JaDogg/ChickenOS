/* Enaga DSP library, C interface. Provisional until 1.0 (docs/design.md, "What a developer gets").
 *
 * C++ apps normally use <enaga/dsp.hpp>, whose classes wrap the state structs and functions here. This header is
 * for C, including an app's own *.ti.c files: the state is plain structs, so custom loops can work on the same
 * state as the library's.
 *
 * Two kinds of function:
 *  - per-sample steps (static inline here): for code that must run sample by sample, such as feedback loops;
 *  - block functions (the .c files in runtime/dsp): a whole buffer per call. The app build compiles them with TI's cl6x when
 *    it is installed (several times faster than GCC's code), with GCC otherwise, and links them into the app.
 *    Prefer these in the audio callback: process in blocks.
 *
 * Buffers are float. Unless a function says otherwise, distinct buffer arguments must not overlap; a function
 * that works in place takes one buffer. */
#ifndef ENAGA_DSP_H
#define ENAGA_DSP_H

#include <stdint.h>

#include <enaga/dsp/math.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Buffers ---- */

void enaga_clear(float *buf, int n);                                     /* buf = 0 */
void enaga_add(float *out, const float *in, int n);                      /* out += in */
void enaga_mix(float *out, const float *in, int n, float gain);          /* out += gain * in */
void enaga_scale(float *buf, int n, float gain);                         /* buf *= gain */
void enaga_multiply(float *buf, const float *gain, int n);               /* buf *= gain (sample by sample) */
void enaga_soft_clip_buffer(float *buf, int n, float drive);             /* buf = soft_clip(drive * buf) */
void enaga_mix_product(float *out, const float *a, const float *b, int n, float gain);   /* out += gain * a * b */
/* Math on a buffer: the same values as math.h's functions, several times faster under cl6x than calling those
 * one value at a time. For control-rate values too: gather a step's pitches or cutoffs of all voices into one
 * array and convert them in one call. cl6x's pipelined loops for exp2 and tan_pi need 10 values or more; fewer
 * take a slower plain loop, so pad a short buffer (8 voices' values plus 8 spare cost less than 8). */
void enaga_exp2_buffer(float *buf, int n);                               /* buf = enaga_exp2(buf) */
void enaga_reciprocal_buffer(float *buf, int n);                         /* buf = enaga_reciprocal(buf) */
void enaga_tan_pi_buffer(float *buf, int n);                             /* buf = enaga_tan_pi(buf) */
void enaga_sqrt_buffer(float *buf, int n);                               /* buf = enaga_sqrt(buf) */
void enaga_tanh_buffer(float *buf, int n, float drive);                  /* buf = enaga_tanh(drive * buf) */
/* left += in * gl, right += in * gr, where gl and gr step by step_l and step_r before each sample (a gain ramp
 * across the block); *gl and *gr are left at their final values. */
void enaga_ramp_stereo_add(const float *in, float *left, float *right, int n, float *gl, float *gr,
                           float step_l, float step_r);

/* ---- Noise ---- */

/* Adds level x white noise to out (enaga_xorshift, as enaga_bipolar). *state must be non-zero. */
void enaga_noise_add(uint32_t *state, float *out, int n, float level);

/* ---- Oscillators: PolyBLEP saw and pulse, triangle, sine ---- */

enum { ENAGA_WAVE_SAW, ENAGA_WAVE_PULSE, ENAGA_WAVE_TRIANGLE, ENAGA_WAVE_SINE };

/* The phase is a 32-bit fraction of a turn: it wraps by itself, which keeps the per-sample chain short. */
typedef struct { uint32_t phase; } enaga_oscillator;

static inline float enaga_oscillator_phase(const enaga_oscillator *o) { return enaga_unipolar(o->phase); }
static inline void enaga_oscillator_reset(enaga_oscillator *o, float phase) {
    o->phase = (uint32_t)(int32_t)(phase * 16777216.0f) << 8;
}
/* Adds level x the wave to out. dt (cycles per sample) in (0, 0.5) with inv_dt = 1 / dt, computed by the caller
 * at control rate; pulse width 0.05-0.95. */
void enaga_oscillator_add(enaga_oscillator *o, float *out, int n, int wave, float dt, float inv_dt, float level,
                          float width);
/* Moves the phase on n samples without sound, exactly as enaga_oscillator_add would: for a silent sync master. */
static inline void enaga_oscillator_advance(enaga_oscillator *o, int n, float dt) {
    o->phase += (uint32_t)n * (uint32_t)(int32_t)(dt * 4294967296.0f);
}
/* Per-sample pitch: out[i] = level x the wave at base_dt x (1 + mod[i] x amt). */
void enaga_oscillator_warp(enaga_oscillator *o, float *out, const float *mod, int n, int wave, float base_dt,
                           float amt, float level, float width);
/* Hard sync: adds level x the wave of o, its phase restarted whenever master's wraps, to out. master (dt_m, with
 * inv_dt_m = 1 / dt_m) is read, not moved on: call this before rendering master's own block. Every jump, the
 * restarts' and the wave's own, is band-limited by a correction spread over two samples, so each sample is
 * finished a sample later: the function runs a sample ahead (in step with enaga_oscillator_add) and *carry holds
 * the sample in hand between blocks (zero it when the note starts). */
void enaga_oscillator_sync_add(enaga_oscillator *o, float *carry, const enaga_oscillator *master, float dt_m,
                               float inv_dt_m, float *out, int n, int wave, float dt, float inv_dt, float level,
                               float width);

/* ---- State-variable filter (topology-preserving, trapezoidal) ---- */

/* a1 = 1 / (1 + g (g + k)), a2 = g a1, a3 = g a2, with g = tan(pi cutoff / rate) and k = 1 / Q (2 for none). */
typedef struct { float a1, a2, a3, k; } enaga_svf_coefficients;
typedef struct { float s1, s2; } enaga_svf;

enum { ENAGA_SVF_LOW, ENAGA_SVF_BAND, ENAGA_SVF_HIGH };

/* n sets of coefficients from g[i] and k[i] (see above), as SvfCoefficients::from_g: for many filters at once. */
void enaga_svf_coefficients_buffer(const float *g, const float *k, enaga_svf_coefficients *c, int n);

/* One sample: updates the state; *low, *band and *high get the three outputs. */
static inline void enaga_svf_step(enaga_svf *s, const enaga_svf_coefficients *c, float x, float *low, float *band,
                                  float *high) {
    float v3 = x - s->s2;
    float v1 = c->a1 * s->s1 + c->a2 * v3;
    float v2 = s->s2 + c->a2 * s->s1 + c->a3 * v3;
    s->s1 = 2.0f * v1 - s->s1;
    s->s2 = 2.0f * v2 - s->s2;
    *low = v2;
    *band = v1;
    *high = x - c->k * v1 - v2;
}
/* out = one output (ENAGA_SVF_LOW, _BAND or _HIGH) of in. out may be in. */
void enaga_svf_process(enaga_svf *s, const enaga_svf_coefficients *c, int output, const float *in, float *out,
                       int n);
/* Two filters in series, both giving `output` (a 24 dB low-pass from two low-passes, say): the same as two
 * enaga_svf_process calls, about twice as fast, since the two stages overlap. out may be in. */
void enaga_svf_cascade(enaga_svf *s1, const enaga_svf_coefficients *c1, enaga_svf *s2,
                       const enaga_svf_coefficients *c2, int output, const float *in, float *out, int n);

/* ---- One-pole low-pass: y += a (x - y) ---- */

typedef struct { float y; } enaga_one_pole;
/* a = 1 - exp(-2 pi cutoff / rate) */
static inline float enaga_one_pole_coefficient(float cutoff, float rate) {
    return 1.0f - enaga_exp(-2.0f * ENAGA_PI * cutoff * enaga_reciprocal(rate));
}
static inline float enaga_one_pole_step(enaga_one_pole *p, float x, float a) { return p->y += a * (x - p->y); }
void enaga_one_pole_process(enaga_one_pole *p, float a, const float *in, float *out, int n);   /* out may be in */

/* ---- DC blocker: y = x - x1 + r y1, a high-pass a few Hz up that takes out any offset ---- */

typedef struct { float x1, y1; } enaga_dc_blocker;
/* r = exp(-2 pi cutoff / rate); 10 Hz is usual (-3 dB there, 0.1 dB down at 50 Hz). */
static inline float enaga_dc_blocker_coefficient(float cutoff, float rate) {
    return enaga_exp(-2.0f * ENAGA_PI * cutoff * enaga_reciprocal(rate));
}
static inline float enaga_dc_blocker_step(enaga_dc_blocker *d, float x, float r) {
    float y = x - d->x1 + r * d->y1;
    d->x1 = x;
    return d->y1 = y;
}
void enaga_dc_blocker_process(enaga_dc_blocker *d, float r, const float *in, float *out, int n);   /* out may be in */

/* ---- Biquads: direct form I, coefficients from the Audio EQ Cookbook (R. Bristow-Johnson) ---- */

/* y = b0 x + b1 x1 + b2 x2 - a2 y2 - a1 y1, normalised so a0 = 1. */
typedef struct { float b0, b1, b2, a1, a2; } enaga_biquad_coefficients;
typedef struct { float x1, x2, y1, y2; } enaga_biquad;

enum {
    ENAGA_BIQUAD_LOW_PASS, ENAGA_BIQUAD_HIGH_PASS, ENAGA_BIQUAD_BAND_PASS,   /* band-pass: 0 dB at the centre */
    ENAGA_BIQUAD_NOTCH, ENAGA_BIQUAD_ALL_PASS, ENAGA_BIQUAD_PEAK, ENAGA_BIQUAD_LOW_SHELF, ENAGA_BIQUAD_HIGH_SHELF
};

/* frequency in Hz (clamped to 0.0001-0.49 of the rate); q > 0 (0.7071 is Butterworth; for the shelves, 0.7071 is
 * the steepest slope without overshoot); gain_db for PEAK and the shelves only. Control rate. */
void enaga_biquad_design(enaga_biquad_coefficients *c, int type, float frequency, float q, float gain_db,
                         float rate);
static inline float enaga_biquad_step(enaga_biquad *s, const enaga_biquad_coefficients *c, float x) {
    float y = c->b0 * x + c->b1 * s->x1 + c->b2 * s->x2 - c->a2 * s->y2 - c->a1 * s->y1;
    s->x2 = s->x1;
    s->x1 = x;
    s->y2 = s->y1;
    s->y1 = y;
    return y;
}
void enaga_biquad_process(enaga_biquad *s, const enaga_biquad_coefficients *c, const float *in, float *out,
                          int n);   /* out may be in */
/* Two biquads in series (a fourth-order filter): the same as two enaga_biquad_process calls, faster, since the two
 * stages overlap. out may be in. */
void enaga_biquad_cascade(enaga_biquad *s1, const enaga_biquad_coefficients *c1, enaga_biquad *s2,
                          const enaga_biquad_coefficients *c2, const float *in, float *out, int n);

/* ---- Compressor: feed-forward, stereo linked, peak detection, a soft knee, attack and release in dB ---- */

typedef struct {
    float threshold, slope, half_knee, knee_scale;   /* dB; slope = 1 - 1 / ratio; knee_scale = slope / (2 knee) */
    float attack, release;          /* one-pole coefficients for the gain reduction */
    float makeup;                   /* dB */
    float reduction;                /* the gain reduction now, dB (0 or more) */
    float rate;
} enaga_compressor;

/* Starts at -12 dB, 4:1, 5 ms attack, 100 ms release, a 6 dB knee, no makeup. */
void enaga_compressor_init(enaga_compressor *c, float rate);
/* threshold_db (0 and below); ratio 1 or more (20 or more is limiting); attack_s and release_s time constants;
 * knee_db the width of the soft knee around the threshold (0 hard); makeup_db added after. */
void enaga_compressor_set(enaga_compressor *c, float threshold_db, float ratio, float attack_s, float release_s,
                          float knee_db, float makeup_db);
/* Compresses left and right (in place; right may be NULL for mono) by the level of key_l / key_r, the side
 * chain, or of the signal itself where key_l is NULL (key_r NULL with key_l given: a mono key). */
void enaga_compressor_process(enaga_compressor *c, float *left, float *right, int n, const float *key_l,
                              const float *key_r);

/* ---- ADSR envelope: one-pole segments ---- */

enum { ENAGA_ENV_IDLE, ENAGA_ENV_ATTACK, ENAGA_ENV_DECAY, ENAGA_ENV_SUSTAIN, ENAGA_ENV_RELEASE };

/* One-pole coefficients per step, and the sustain level (0-1). See EnvelopeShape::make in modulation.hpp. */
typedef struct { float attack, decay, sustain, release; } enaga_envelope_shape;
typedef struct { int32_t stage; float level; } enaga_envelope;

#define ENAGA_ENV_ATTACK_TARGET 1.3f    /* the attack heads here and stops at 1: a curve like an analogue one */

/* One step; returns the new level. */
static inline float enaga_envelope_step(enaga_envelope *e, const enaga_envelope_shape *s) {
    float l = e->level;
    switch (e->stage) {
    case ENAGA_ENV_ATTACK:
        l += s->attack * (ENAGA_ENV_ATTACK_TARGET - l);
        if (l >= 1.0f) { l = 1.0f; e->stage = ENAGA_ENV_DECAY; }
        break;
    case ENAGA_ENV_DECAY:
        l += s->decay * (s->sustain - l);
        if (l - s->sustain < 1e-4f) e->stage = ENAGA_ENV_SUSTAIN;
        break;
    case ENAGA_ENV_SUSTAIN:
        l += s->decay * (s->sustain - l);          /* follows sustain changes smoothly */
        break;
    case ENAGA_ENV_RELEASE:
        l += s->release * (-0.001f - l);           /* aims just below zero so it ends in finite time */
        if (l <= 0.0f) { l = 0.0f; e->stage = ENAGA_ENV_IDLE; }
        break;
    default:
        break;
    }
    return e->level = l;
}
/* n steps into out: the same values as n calls of enaga_envelope_step. */
void enaga_envelope_advance(enaga_envelope *e, const enaga_envelope_shape *s, int n); /* render, no buffer */
void enaga_envelope_render(enaga_envelope *e, const enaga_envelope_shape *s, float *out, int n);

/* ---- Parameter smoothing: a one-pole glide towards a target, so knob changes do not click ---- */

typedef struct {
    float value, target;
    float a;                                 /* the per-step coefficient: enaga_smoother_coefficient */
} enaga_smoother;

/* The coefficient for gliding to within 1 % of a new target in `seconds`, stepped `rate` times a second. */
static inline float enaga_smoother_coefficient(float seconds, float rate) {
    float steps = seconds * rate;
    return steps < 1.0f ? 1.0f : 1.0f - enaga_exp(-4.60517019f * enaga_reciprocal(steps));
}
/* One step; returns the new value. A step too small to change the value (under half its last bit) lands on the
 * target, so the glide ends there. */
static inline float enaga_smoother_step(enaga_smoother *s) {
    float v = s->value + s->a * (s->target - s->value);
    return s->value = v == s->value ? s->target : v;
}
/* n steps into out: the same values as n calls of enaga_smoother_step. */
void enaga_smoother_render(enaga_smoother *s, float *out, int n);

#ifdef __cplusplus
}
#endif

#endif
