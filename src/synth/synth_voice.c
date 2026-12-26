// Voice init, LFO, render, note on/off, and audition ring.
#include <stdint.h>
#include <stddef.h>

#include <enaga/dsp.h>

#include "macro_synth.h"
#include "synth_internal.h"
#include "stk_layout.h"
#include "core/str.h"
#include "core/stock.h"
#include "name_edit.h"
#include "wv_bank.h"
#include "wv_dsp.h"

#define WV_MQ_NONE 255u
#define WV_MQ_STEPS 64u /* SPEC rebuilds the cycle only when MORF moves to another of these steps */

extern u8 synth_is_stepped(int pi);
extern u8 synth_pmax(int pi);

u32 ms_dbg_phase;
u32 ms_obuf_probe;
/* --- globals (payload RAM, .far; guard-initialised, never BSS-relied) --- */
ms_config_t ms_cfg;
ms_voice_t ms_voice;
ms_render_t ms_render;
ms_wav_src_t ms_wav SEC_DATA = {0};
ms_ring_t ms_ring;
ms_config_t ms_slots[MS_CONFIG_SLOTS];

/* --- quality / rate: internal sample rate = 48000 / ms_decim --- */
u32 ms_decim = 1u;
u32 ms_dshift = 0u;                   /* log2(decim) */
float ms_inv_rate = 0.0000208333333f; /* 1/rate */
float ms_rate_f = 48000.0f;
float ms_khz = 48.0f;                 /* frames per ms */
void ms_set_decim(u32 sh)
{
    static const float inv[3] = {0.0000208333333f, 0.0000416666667f, 0.0000833333333f};
    static const float rate[3] = {48000.0f, 24000.0f, 12000.0f};
    static const float khz[3] = {48.0f, 24.0f, 12.0f};
    if (sh > 2u) {
        sh = 2u;
    }
    ms_dshift = sh;
    ms_decim = 1u << sh;
    ms_inv_rate = inv[sh];
    ms_rate_f = rate[sh];
    ms_khz = khz[sh];
}
/* --- .bigdata (see the header comment) --- */
float sub_va[MS_SUB_FRAMES] SEC_BIG = {0.0f};
float sub_fm[MS_SUB_FRAMES] __attribute__((aligned(8))); /* .far */
float sub_nz[MS_SUB_FRAMES] __attribute__((aligned(8))); /* .far: cleared every sub-block */
float sub_work[MS_SUB_FRAMES] __attribute__((aligned(8))); /* .far */
u16 obuf[OBUF_SAMPLES] SEC_BIG = {0}; /* also skipback.c */
float aud_ring[MS_RING_FRAMES] SEC_SMF;
const float lfo_beats[8] = {
    0.0625f, 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f
};

/* --- voice --- */

/* Phase increment for dt turns per sample. Only the fraction of a turn
 * matters, and a float outside i32 range must never be cast. */
static inline u32 phase_inc(float dt)
{
    dt -= (float)(i32)dt;
    if (dt >= 0.5f) {
        dt -= 1.0f;
    } else if (dt < -0.5f) {
        dt += 1.0f;
    }
    return (u32)(i32)(dt * 4294967296.0f);
}

/* FOCT: 0 none, 1 +1, 2 +2, 3 -1, 4 -2 octaves (FM pair only). */
static float fm_oct_ratio(u8 v)
{
    static const float r[5] = {1.0f, 2.0f, 4.0f, 0.5f, 0.25f};

    return r[v < 5u ? v : 0u];
}

#ifndef MS_NOISE_SEED /* host unit tests give a constant: these are stock RAM words */
#define MS_NOISE_SEED (CLOCK_MS ^ NOISE_SRC2)
#endif

/* Phase increments at or above 0.5 (Nyquist) overflow the oscillator's
 * float->int phase maths (UB): clamp to just under it. */
#define DT_MAX 0.49f
static float dt_clamp(float d)
{
    return d > DT_MAX ? DT_MAX : d;
}

/* Set the oscillator pitch; the FM pair follows the VA frequency. */
static __attribute__((noinline)) void voice_set_pitch(ms_voice_t *v,
                                                     const ms_config_t *c, float freq)
{
    u32 wv = c->osc2_engine != MS_OSC2_FM; /* WV and CHIP: fm_ratio is not a ratio */
    /* WV: wave A is the reference pitch (fm_ratio is a wave index there, FOCT is B's octave). */
    float ratio = wv ? 1.0f : c->fm_ratio == 1u ? 2.0f : c->fm_ratio == 2u ? 3.0f : 1.0f;

    v->dt_va = dt_clamp(freq * ms_inv_rate);
    v->inv_dt_va = enaga_reciprocal(v->dt_va);
    v->dt_fm = dt_clamp(v->dt_va * (wv ? 1.0f : fm_oct_ratio(c->fm_oct)));
    v->dt_mod = dt_clamp(v->dt_fm * ratio);
    v->dp_va = phase_inc(v->dt_va);
    v->dp_fm = phase_inc(v->dt_fm);
    v->dp_mod = phase_inc(v->dt_mod);
}

/* Scale an envelope's rates (the sustain level stays). */
static void env_vary(enaga_envelope_shape *s, float k)
{
    s->attack = enaga_clamp(s->attack * k, 0.0f, 1.0f);
    s->decay = enaga_clamp(s->decay * k, 0.0f, 1.0f);
    s->release = enaga_clamp(s->release * k, 0.0f, 1.0f);
}

static void voice_reset_dsp(ms_voice_t *v, const ms_config_t *c)
{
    u32 i;
    voice_set_pitch(v, c, note_freq(v->note));
    v->bq_cut = 0.0f;
    for (i = 0; i < 7u; i++) {
        v->va_osc[i].phase = 0; /* randomised below, once the note seed exists */
    }
    v->fm_car.phase = 0;
    v->fm_mod.phase = 0;
    v->fm_prev = 0.0f;
    v->fm_prev2 = 0.0f;
    chip_reset(&v->chip);
    v->wv_phb = 0.0f;
    v->wv_built = 0;
    v->wv_mq = WV_MQ_NONE;
    v->mlfo.phase = 0;
    v->sync_carry = 0.0f;
    v->sub_phase = 0;
    v->sync_osc.phase = 0;
    v->nz_tone_lp.y = 0.0f;
    v->svf1.s1 = 0.0f; v->svf1.s2 = 0.0f;
    v->lad_z[0] = v->lad_z[1] = v->lad_z[2] = v->lad_z[3] = 0.0f;
    v->svf2.s1 = 0.0f; v->svf2.s2 = 0.0f;
    v->bq.x1 = 0.0f; v->bq.x2 = 0.0f; v->bq.y1 = 0.0f; v->bq.y2 = 0.0f;
    v->nz_lp.y = 0.0f;
    v->nz_lp2.y = 0.0f;
    v->dc.x1 = 0.0f; v->dc.y1 = 0.0f;
    env_shape_from_knobs(&v->aeg_s, c->aeg_a, amp_decay_knob(c), c->aeg_s, c->aeg_r);
    env_shape_from_knobs(&v->feg_s, c->feg_a, c->feg_d, c->feg_s, c->feg_r);
    env_shape_from_knobs(&v->meg_s, c->meg_a, c->meg_d, c->meg_s, c->meg_r);
    v->aeg.stage = ENAGA_ENV_ATTACK; v->aeg.level = 0.0f;
    v->feg.stage = ENAGA_ENV_ATTACK; v->feg.level = 0.0f;
    v->meg.stage = ENAGA_ENV_ATTACK; v->meg.level = 0.0f;
    v->plfo.phase = 0; v->alfo.phase = 0; v->flfo.phase = 0;
    enaga_compressor_init(&v->comp, ms_rate_f);
    /* Noise seed: clock ticks ^ tempo word ^ note (the V1 seed recipe). */
    v->noise_state = MS_NOISE_SEED ^ ((u32)v->note * 0x9E3779B1u) ^ ((u32)v->vel * 0x85EBCA6Bu)
                     ^ (ms_note_seq * 0xC2B2AE3Du);
    if (v->noise_state == 0u) {
        v->noise_state = 0x12345678u;
    }
    v->lfo_noise_state = v->noise_state ^ 0x9E3779B9u;
    if (v->lfo_noise_state == 0u) {
        v->lfo_noise_state = 0x85EBCA6Bu;
    }
    for (i = 0; i < 4u; i++) { /* S&H: a random level from the first cycle on, not 0 */
        v->lfo_hold[i] = enaga_bipolar(enaga_xorshift(&v->lfo_noise_state));
    }
    /* Analog feel: every note starts the VA saws at random phases and a hair
     * off pitch (+/-2 cents), so the same note is never quite identical. */
    {
        uint32_t r = v->noise_state ^ 0xC2B2AE35u;

        if (r == 0u) {
            r = 0x27D4EB2Fu;
        }
        for (i = 0; i < 7u; i++) {
            v->va_osc[i].phase = enaga_xorshift(&r) >> 3; /* within 1/8 turn: at zero detune stacked sines must not cancel */
        }
        v->va_drift = enaga_bipolar(enaga_xorshift(&r)) * 0.02f;
        for (i = 0; i < 7u; i++) {
            v->va_saw_off[i] = enaga_bipolar(enaga_xorshift(&r)) * 0.01f;
        }
        v->sync_osc.phase = enaga_xorshift(&r);
        v->va_wcur = 0.0f;
        v->va_wtgt = enaga_bipolar(enaga_xorshift(&r)) * 0.01f;
        for (i = 0; i < 7u; i++) {
            v->va_wob[i] = 0.0f;
            v->va_wob_tgt[i] = enaga_bipolar(enaga_xorshift(&r)) * 0.01f;
        }
        /* Analog feel: with VA in the mix each note's filter and envelopes differ a hair. */
        v->cut_var = 1.0f;
        v->env_var = 1.0f;
        if (c->mix_va > 0u && c->va_level > 0u) {
            v->cut_var += enaga_bipolar(enaga_xorshift(&r)) * 0.02f;
            v->env_var += enaga_bipolar(enaga_xorshift(&r)) * 0.03f;
            env_vary(&v->aeg_s, v->env_var);
            env_vary(&v->feg_s, v->env_var);
            env_vary(&v->meg_s, v->env_var);
        }
        v->drift_rng = r;
    }
}

/* Played note + octave shift (oct 3 = none), clamped to MIDI range. */
/* VA ladder: four TPT one-poles with tanh-saturated feedback, solved with zero delay.
 * fc_n = cutoff / sample rate, q = 0.707-8. Feedback reaches 4 (self-oscillation) near
 * the top of the RESO range. z holds the four stage states. */
static float soft_clip(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

void ms_ladder_process(float *z, float fc_n, float q, float *buf, int n)
{
    float g = enaga_tan_pi(fc_n);
    float gg = g / (1.0f + g);
    float fb = 4.2f * (q - 0.7071f) / 7.2929f;
    float g2 = gg * gg, g3 = g2 * gg, g4 = g3 * gg;
    float inv = enaga_reciprocal(1.0f + fb * g4);
    float a = 1.0f - gg;
    int i;

    for (i = 0; i < n; i++) {
        float s = g3 * a * z[0] + g2 * a * z[1] + gg * a * z[2] + a * z[3];
        float u = soft_clip((buf[i] - fb * s) * inv);
        int j;
        for (j = 0; j < 4; j++) {
            float vv = (u - z[j]) * gg;
            float o = vv + z[j];
            z[j] = o + vv;
            u = o;
        }
        buf[i] = u;
    }
}

static u8 oct_note(const ms_config_t *c, u8 note)
{
    int n = (int)note + 12 * ((int)c->oct - 3);

    return (u8)(n < 0 ? 0 : (n > 127 ? 127 : n));
}

void ms_voice_init(ms_voice_t *v, const ms_config_t *c, u8 note, u8 vel)
{
    note = oct_note(c, note);
    v->note = note;
    v->vel = vel;
    v->gate = 1;
    v->drop = 1.0f;
    voice_reset_dsp(v, c);
}
static u8 held_note; /* the pad note sounding now */

void ms_note_on(u8 note, u8 vel)
{
    if (ms_render.state == MS_R_RENDERING) {
        return; /* the file render owns the voices */
    }
    held_note = note;
    ms_vec_begin(note, vel, ms_cfg.rnd_name, 1u);
    ms_ring.active = 1;
    ms_cfg.rnd_pitch = note; /* the render uses the last auditioned pitch */
}

void ms_audition_clear(void)
{
    u32 i;
    ms_ring.active = 0;
    ms_ring.write = 0;
    ms_ring.read = 0;
    for (i = 0; i < MS_RING_FRAMES; i++) {
        aud_ring[i] = 0.0f; /* NOLOAD: junk on hardware */
    }
}

void ms_note_off(u8 note)
{
    if (ms_render.state == MS_R_RENDERING || note != held_note) {
        return; /* rendering, or an earlier pad let go: the newer note plays on */
    }
    ms_vec_release();
}

/* LFO value at the current phase, -1..1. `wrapped` is 1 when the phase
 * wrapped past a cycle boundary this step: the noise wave re-rolls its
 * held value then (sample & hold). */
static float lfo_value(ms_voice_t *v, u8 wave, u32 which, float phase, u8 wrapped)
{
    float p = phase - (float)((u32)phase); /* wrap to [0,1) */
    switch (wave) {
    case MS_LFO_TRI:
        return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    case MS_LFO_SAW:
        return 2.0f * p - 1.0f;
    case MS_LFO_SQR:
        return p < 0.5f ? 1.0f : -1.0f;
    case MS_LFO_NOISE:
        if (wrapped) {
            v->lfo_hold[which] = enaga_bipolar(enaga_xorshift(&v->lfo_noise_state));
        }
        return v->lfo_hold[which];
    default: /* sine */
        return enaga_sin_turns(p);
    }
}

/* Step the three LFO phases by n samples (32-bit phase wraps by itself);
 * returns their values. */
/* Phase advance for n frames at dt cycles/frame, as a u32 fraction of a cycle.
 * Whole cycles are dropped first so the float->int cast cannot overflow. */
static u32 lfo_inc(float dt, u32 n)
{
    float cyc = dt * (float)n;

    if (!(cyc >= 0.0f) || cyc > 1.0e6f) {
        return 0u;
    }
    cyc -= (float)(i32)cyc;
    return (u32)(cyc * 4294967040.0f);
}

static void lfo_step(ms_voice_t *v, const ms_config_t *c, u32 n,
                     float *plfo, float *alfo, float *flfo, float *mlfo)
{
    float bpm = 120.0f; /* D-tmp-1: project tempo word when pinned */
    float beats_per_sec = bpm * 0.0166666667f;
    float dt_p = lfo_beats[(c->plfo_rate >> 4) & 7u] * beats_per_sec * ms_inv_rate;
    float dt_a = lfo_beats[(c->alfo_rate >> 4) & 7u] * beats_per_sec * ms_inv_rate;
    float dt_f = lfo_beats[(c->flfo_rate >> 4) & 7u] * beats_per_sec * ms_inv_rate;
    float dt_m = lfo_beats[(c->mlfo_rate >> 4) & 7u] * beats_per_sec * ms_inv_rate;
    u32 old_p = v->plfo.phase, old_a = v->alfo.phase, old_f = v->flfo.phase;
    u32 old_m = v->mlfo.phase;

    v->plfo.phase += lfo_inc(dt_p, n);
    v->alfo.phase += lfo_inc(dt_a, n);
    v->flfo.phase += lfo_inc(dt_f, n);
    v->mlfo.phase += lfo_inc(dt_m, n);
    *plfo = lfo_value(v, c->plfo_wave, 0, enaga_unipolar(v->plfo.phase),
                      (u8)(v->plfo.phase < old_p));
    *alfo = lfo_value(v, c->alfo_wave, 1, enaga_unipolar(v->alfo.phase),
                      (u8)(v->alfo.phase < old_a));
    *flfo = lfo_value(v, c->flfo_wave, 2, enaga_unipolar(v->flfo.phase),
                      (u8)(v->flfo.phase < old_f));
    *mlfo = lfo_value(v, c->mlfo_wave, 3, enaga_unipolar(v->mlfo.phase),
                      (u8)(v->mlfo.phase < old_m));
}

static float dc_rate, dc_coef; /* redone when the sample rate changes */

/* Below the knee (-15 dB peak) with nothing left to release, the gain is
 * exactly 1: skip the log/exp passes. */
static void compress(enaga_compressor *comp, float *buf, u32 n)
{
    float peak = 0.0f;
    u32 i;

    for (i = 0; i < n; i++) {
        float a = enaga_abs(buf[i]);

        peak = a > peak ? a : peak;
    }
    if (peak <= 0.1778f && comp->reduction < 0.001f) {
        comp->reduction = 0.0f;
        return;
    }
    enaga_compressor_process(comp, buf, 0, (int)n, 0, 0);
}

/* Render one envelope for m steps into buf, splitting at rel_at (the
 * frame inside this sub-block where the release starts, or 0xFFFFFFFF
 * for no split): the envelope runs its current stage up to rel_at, then
 * switches to RELEASE for the rest. */
static void render_env_split(enaga_envelope *e, const enaga_envelope_shape *s,
                             float *buf, u32 m, u32 rel_at)
{
    if (rel_at != 0xFFFFFFFFu && rel_at < m) {
        enaga_envelope_render(e, s, buf, (int)rel_at);
        e->stage = ENAGA_ENV_RELEASE;
        enaga_envelope_render(e, s, buf + rel_at, (int)(m - rel_at));
    } else {
        enaga_envelope_render(e, s, buf, (int)m);
    }
}

/* The same split with no buffer, for envelopes only read at block end. */
static float env_split_advance(enaga_envelope *e, const enaga_envelope_shape *s,
                               u32 m, u32 rel_at)
{
    if (rel_at != 0xFFFFFFFFu && rel_at < m) {
        enaga_envelope_advance(e, s, (int)rel_at);
        e->stage = ENAGA_ENV_RELEASE;
        enaga_envelope_advance(e, s, (int)(m - rel_at));
    } else {
        enaga_envelope_advance(e, s, (int)m);
    }
    return e->level;
}


/* WV engine: wave A is the pitch reference, B has its own octave and detune.
 * The cycles are band-limited at note start, and again when the wave picks change. */
static float wv_pool[MS_WV_SLOTS][3][WV_LEN] SEC_WV;

void ms_voice_wv_bind(ms_voice_t *v, u32 slot)
{
    slot %= MS_WV_SLOTS;
    v->wv_ca = wv_pool[slot][0];
    v->wv_cb = wv_pool[slot][1];
    v->wv_cm = wv_pool[slot][2];
}

/* The highest the pitch LFO can bend a note, as a ratio: wavetables are band-limited for it. */
static float plfo_top(const ms_config_t *c)
{
    return enaga_semitones(knob01(c->plfo_depth) * 12.0f);
}

static int wv_legacy_limit(const ms_voice_t *v, const ms_config_t *c)
{
    /* Highest partial below Nyquist for the top pitch this note can reach
     * (B up two octaves + detune; a pitch drop adds up to 48 semitones). */
    float top = note_freq(v->note) * 4.0f * 1.03f * plfo_top(c) * (c->va_drop > 0u ? 16.0f : 1.0f);
    int hl = (int)(0.5f * ms_rate_f * enaga_reciprocal(top));

    return hl < 1 ? 1 : hl > 255 ? 255 : hl;
}

static int wv_cap_limit(float top_hz)
{
    int hl;

    if (top_hz < 1.0f) {
        top_hz = 1.0f;
    }
    hl = (int)(0.49f * ms_rate_f * enaga_reciprocal(top_hz));
    if (hl < 1) {
        hl = 1;
    }
    if (hl > (int)WV_LEN / 2 - 1) {
        hl = (int)WV_LEN / 2 - 1;
    }
    return hl;
}

static void wv_prepare(ms_voice_t *v, const ms_config_t *c)
{
    u8 ia, ib;
    int mode, limit_a, limit_b, rebuilt = 0;

    if (!v->wv_ca) {
        ms_voice_wv_bind(v, 0u); /* unbound (host tests): the live slot */
    }
    ia = (u8)(c->wv_wave_a % WV_N_WAVES);
    ib = (u8)(c->wv_wave_b % WV_N_WAVES);
    mode = (int)(c->wv_mode % WV_N_MODES);
    if (c->wv_warp == 0u && (mode == WV_XFADE || mode == WV_SPEC)) {
        float peak_a = note_freq(v->note) * plfo_top(c) * enaga_semitones(48.0f * knob01(c->va_drop));

        if (mode == WV_SPEC) {
            limit_a = limit_b = wv_cap_limit(peak_a);
        } else {
            float b_ratio = fm_oct_ratio(c->wv_oct_b) * enaga_semitones(detune_semi(c->wv_detune));

            limit_a = wv_cap_limit(peak_a);
            limit_b = wv_cap_limit(peak_a * b_ratio);
        }
    } else {
        limit_a = limit_b = wv_legacy_limit(v, c);
    }

    if (!v->wv_built || v->wv_ia != ia || v->wv_hl != (u16)limit_a) {
        wv_band_limit(v->wv_ca, wv_bank_wave(ia), limit_a);
        v->wv_hl = (u16)limit_a;
        v->wv_ia = ia;
        rebuilt = 1;
    }
    if (!v->wv_built || v->wv_ib != ib || v->wv_hb != (u16)limit_b) {
        wv_band_limit(v->wv_cb, wv_bank_wave(ib), limit_b);
        v->wv_hb = (u16)limit_b;
        v->wv_ib = ib;
        rebuilt = 1;
    }
    v->wv_built = 1;
    if (rebuilt) {
        v->wv_mq = WV_MQ_NONE;
    }
}

/* m samples of the WV oscillator into sub_fm (the FM slot of the mix). `morph` is 0-1. */
static void wv_render(ms_voice_t *v, const ms_config_t *c, u32 m, float morph)
{
    float level = knob01(c->wv_level);
    float warp = knob01(c->wv_warp);
    float dA = v->dt_fm;
    float dB = dA * fm_oct_ratio(c->wv_oct_b) * enaga_semitones(detune_semi(c->wv_detune));
    int mode = (int)(c->wv_mode % WV_N_MODES);
    u32 i;

    const float *cyc_a;

    wv_prepare(v, c);
    cyc_a = v->wv_ca;
    if (mode == WV_SPEC) {
        u8 q = (u8)(morph * (float)WV_MQ_STEPS + 0.5f);

        q = q > WV_MQ_STEPS ? (u8)WV_MQ_STEPS : q;
        if (v->wv_mq != q) {
            wv_spec_morph(v->wv_cm, v->wv_ca, v->wv_cb, (float)q * (1.0f / (float)WV_MQ_STEPS), v->wv_hl);
            v->wv_mq = q;
        }
        cyc_a = v->wv_cm;
    }
    if (mode == WV_FM && morph > 0.0f) {
        float phA = (float)(v->fm_car.phase >> 8) * (1.0f / 16777216.0f);

        for (i = 0; i < m; i++) {
            sub_fm[i] = wv_sample(cyc_a, v->wv_cb, mode, morph, warp, &phA, dA,
                                  &v->wv_phb, dB) * level;
            v->fm_mod.phase += v->dp_mod;
        }
        v->fm_car.phase = phase_inc(phA);
    } else {
        for (i = 0; i < m; i++) {
            float phA = (float)(v->fm_car.phase >> 8) * (1.0f / 16777216.0f);

            sub_fm[i] = wv_sample(cyc_a, v->wv_cb, mode, morph, warp, &phA, dA,
                                  &v->wv_phb, dB) * level;
            v->fm_car.phase += v->dp_fm; /* VA SYNC follows the modulator, advanced below */
            v->fm_mod.phase += v->dp_mod;
        }
    }
}

/* m samples of the CHIP oscillator into sub_fm (the FM slot of the mix). `crush` is 0-1. */
static void chip_render_block(ms_voice_t *v, const ms_config_t *c, u32 m, float crush)
{
    float level = knob01(c->wv_level);
    float dt = dt_clamp(v->dt_fm * fm_oct_ratio(c->wv_oct_b) * enaga_semitones(detune_semi(c->wv_detune)));
    int mode = chip_mode_of(c->chip_mode);
    const int8_t *wave = mode == CHIP_WAVE ? chip_wave_steps(c->chip_wave) : 0;
    float aux = mode == CHIP_NOISE ? (c->chip_lfsr >= 64u ? 1.0f : 0.0f) : knob01(c->chip_lfsr);
    u32 i;

    chip_render(&v->chip, mode, knob01(c->chip_duty_k), aux, mode == CHIP_WAVE ? crush : 0.0f, wave,
                &v->fm_car.phase, phase_inc(dt), dt, sub_fm, m);
    for (i = 0; i < m; i++) {
        sub_fm[i] *= level;
        v->fm_mod.phase += v->dp_mod;
    }
}

/* Render one 1024-frame sub-block of the voice. Larger n is chunked
 * internally. `out` receives the mono float result; it must be sub_work
 * itself or a buffer that does not alias the sub_* scratch buffers.
 * The release frame (file render tail) is honoured via the
 * module-static release_frame. */
void ms_voice_render(ms_voice_t *v, const ms_config_t *c, float *out, u32 n)
{
    u32 done = 0;
    while (done < n) {
        u32 m = n - done;
        u32 i;
        u32 stack_count = 1u;
        u32 rel_at = 0xFFFFFFFFu;
        float va_dt, va_inv_dt, va_level, va_width, saw_off_scale;
        float fm_index, fm_level, nz_level;
        float plfo_v, alfo_v, flfo_v, mlfo_v;
        float feg_level, meg_level, cut_hz, q;
        float g, k, a1;
        float master, vel_scale;
        u32 combine = c->mix_combine;
        float pitch_factor = 1.0f;
        /* This chunk's place: short chunks must not overwrite earlier ones. */
        float *w = out == sub_work ? sub_work + done : sub_work;
        if (m > MS_SUB_FRAMES) {
            m = MS_SUB_FRAMES;
        }
        if (v->drop > 0.0f && c->va_drop > 0u && m > 64u) {
            m = 64u; /* short blocks while the pitch is moving */
        }
        /* Where the release starts inside this sub-block, if anywhere. */
        if (release_frame != 0xFFFFFFFFu) {
            u32 f0 = (ms_render.frame_in_file >> ms_dshift) + done;
            u32 rf = release_frame >> ms_dshift;
            if (rf >= f0 && rf < f0 + m) {
                rel_at = rf - f0;
            }
        }
        /* Pitch drop: starts up to 48 semitones high and falls onto the
         * note (tau 30 ms). FM pair follows, so ratios hold. */
        if (v->drop > 0.0f && c->va_drop > 0u) {
            float semi = v->drop * knob01(c->va_drop) * 48.0f;
            pitch_factor = enaga_semitones(semi);
            if (semi < 0.02f) {
                v->drop = 0.0f; /* this pass already set the pitch within 2 cents */
            } else {
                /* exp(-m/tau) written as a semitone ratio: 12/ln 2 = 17.31 */
                v->drop *= enaga_semitones(-17.31f * (float)m
                                           * enaga_reciprocal(30.0f * ms_khz));
            }
        }
        /* LFOs at control rate (once per sub-block). */
        lfo_step(v, c, m, &plfo_v, &alfo_v, &flfo_v, &mlfo_v);
        /* PLFO pitch offset (semitones, +/-12): every pitched source follows. */
        pitch_factor *= enaga_semitones(plfo_v * knob01(c->plfo_depth) * 12.0f);
        /* Every block: MORPH can change the engine, MULT, FOCT or DROP mid note. */
        voice_set_pitch(v, c, note_freq(v->note) * pitch_factor);
        /* FEG / MEG are read as scalars. FOLD also feeds the MEG curve
         * into the carrier (through sub_nz), so it still needs the buffer. */
        feg_level = env_split_advance(&v->feg, &v->feg_s, m, rel_at);
        enaga_clear(sub_nz, (int)m); /* noise is added, so start empty */
        if (combine == MS_COMBINE_FOLD) {
            render_env_split(&v->meg, &v->meg_s, sub_nz, m, rel_at);
            meg_level = v->meg.level;
        } else {
            meg_level = env_split_advance(&v->meg, &v->meg_s, m, rel_at);
        }
        va_dt = dt_clamp(v->dt_va * enaga_semitones(v->va_drift));
        va_inv_dt = enaga_reciprocal(va_dt);
        /* --- VA (skipped for WARP: it renders after the FM loop, below) --- */
        if (c->va_stack == 1u) {
            stack_count = 2u;
        } else if (c->va_stack == 2u) {
            stack_count = 3u;
        } else if (c->va_stack == 3u) {
            stack_count = 7u;
        }
        va_level = knob01(c->va_level);
        va_width = 0.05f + knob01(c->va_pulsew) * 0.9f;
        enaga_clear(sub_va, (int)m);
        {   /* slow wander: glide (~2 s) to a random target, then pick the next */
            float d = v->va_wtgt - v->va_wcur;

            v->va_wcur += d * enaga_clamp((float)m * ms_inv_rate * 0.5f, 0.0f, 1.0f);
            if (d < 0.0005f && d > -0.0005f) {
                v->va_wtgt = enaga_bipolar(enaga_xorshift(&v->drift_rng)) * 0.01f;
            }
            va_dt = dt_clamp(va_dt * enaga_semitones(v->va_wcur));
            va_inv_dt = enaga_reciprocal(va_dt);
        }
        /* Per-saw offsets fade in with the detune knob: at zero detune stacked
         * oscillators must stay locked or sines would beat to silence. */
        saw_off_scale = enaga_clamp(((float)c->va_detune - 64.0f) * (1.0f / 16.0f), -1.0f, 1.0f);
        saw_off_scale = saw_off_scale < 0.0f ? -saw_off_scale : saw_off_scale;
        if (combine != MS_COMBINE_WARP) {
            /* SYNC 0-127 blends the free stack into the synced oscillator. */
            float synced = combine == MS_COMBINE_SYNC ? 1.0f : knob01(c->va_sync);

            if (synced > 0.0f) {
                enaga_oscillator_sync_add(&v->sync_osc, &v->sync_carry,
                                          &v->fm_mod, v->dt_mod,
                                          enaga_reciprocal(v->dt_mod),
                                          sub_va, (int)m, (int)c->va_wave,
                                          va_dt, va_inv_dt, va_level * synced,
                                          va_width);
            }
            if (synced < 1.0f) {
                float stack_level = va_level * (1.0f - synced)
                                  * enaga_reciprocal((float)stack_count);

                if (stack_count > 1u) { /* each glides to its own random target (~2 s) */
                    float a = enaga_clamp((float)m * ms_inv_rate * 0.5f, 0.0f, 1.0f);

                    for (i = 0; i < stack_count; i++) {
                        float d = v->va_wob_tgt[i] - v->va_wob[i];

                        v->va_wob[i] += d * a;
                        if (d < 0.0005f && d > -0.0005f) {
                            v->va_wob_tgt[i] = enaga_bipolar(enaga_xorshift(&v->drift_rng)) * 0.01f;
                        }
                    }
                }
                for (i = 0; i < stack_count; i++) {
                    /* Per-voice detune in semitones: the knob's +/-50
                     * cents spread across the stack. */
                    float semi_off = ((float)i - (float)(stack_count - 1u) * 0.5f)
                                   * detune_semi(c->va_detune) * 0.5f
                                   + (v->va_saw_off[i] + v->va_wob[i]) * saw_off_scale;
                    float dt_i = dt_clamp(va_dt * enaga_semitones(semi_off));
                    enaga_oscillator_add(&v->va_osc[i], sub_va, (int)m,
                                         (int)c->va_wave, dt_i,
                                         enaga_reciprocal(dt_i),
                                         stack_level,
                                         va_width);
                }
            }
        }
        /* --- FM (per-sample, V1's loop, generalised) --- */
        fm_index = knob01(c->fm_index);
        fm_level = knob01(c->fm_level);
        /* MLFO drives the FM index (FM) or the morph (WV); MEG also drives the morph. */
        fm_index += mlfo_v * knob01(c->mlfo_depth);
        if (c->osc2_engine != MS_OSC2_FM) {
            fm_index += meg_level * ((float)((int)c->meg_depth - 64) * (1.0f / 63.0f));
        }
        fm_index = fm_index < 0.0f ? 0.0f : fm_index > 1.0f ? 1.0f : fm_index;
        if (c->osc2_engine == MS_OSC2_CHIP) {
            chip_render_block(v, c, m, fm_index);
        } else if (c->osc2_engine == MS_OSC2_WV) {
            wv_render(v, c, m, fm_index);
        } else {
        fm_index *= 8.0f;
        {
            float mod_lvl = knob01(c->fm_modlvl);
            /* Phase feedback in turns per unit of output (mean of two samples, so it does not
             * hunt). Feeding the output into the frequency instead bent the note flat, then silent.
             * INDX scales it, up to 2 radians. */
            float fdbk = knob01(c->fm_fdbk) * 0.9f * enaga_clamp(fm_index, 0.0f, 2.0f) * (0.5f * 0.15915494f);
            u32 dp_m = v->dp_mod;
            u32 dp_c = c->fm_detune == 64u ? v->dp_fm
                     : phase_inc(v->dt_fm * enaga_semitones(detune_semi(c->fm_detune)));
            /* Carrier deviation in turns per unit of modulator. */
            float fm_dev = fm_index * v->dt_fm;

            /* FOLD: VA + noise modulate the carrier frequency. */
            float fold_dev = combine == MS_COMBINE_FOLD ? knob01(c->mix_camt) * v->dt_fm : 0.0f;
            u32 square = c->fm_wave == 1u; /* modulator: sine, or a band-limited pulse */

            if (square) {
                enaga_oscillator tmp = v->fm_mod;

                enaga_clear(sub_fm, (int)m);
                enaga_oscillator_add(&tmp, sub_fm, (int)m, ENAGA_WAVE_PULSE,
                                     v->dt_mod, enaga_reciprocal(v->dt_mod), 1.0f, 0.5f);
            }
            for (i = 0; i < m; i++) {
                float mod_s = square ? sub_fm[i]
                            : enaga_sin_turns(enaga_unipolar(v->fm_mod.phase));
                float turns;
                turns = mod_s * mod_lvl * fm_dev;
                if (fold_dev != 0.0f) {
                    turns += (sub_va[i] + sub_nz[i]) * fold_dev;
                }
                v->fm_mod.phase += dp_m;
                v->fm_car.phase += dp_c + phase_inc(turns);
                {
                    u32 at = v->fm_car.phase + phase_inc((v->fm_prev + v->fm_prev2) * fdbk);

                    v->fm_prev2 = v->fm_prev;
                    v->fm_prev = enaga_sin_turns(enaga_unipolar(at));
                }
                sub_fm[i] = v->fm_prev * fm_level;
            }
        }
        }
        /* --- NOISE --- */
        if (combine == MS_COMBINE_FOLD) {
            enaga_clear(sub_nz, (int)m); /* MEG curve was only for FM fold */
        }
        nz_level = knob01(c->nz_level);
        enaga_noise_add(&v->noise_state, sub_nz, (int)m, nz_level);
        {
            float a = enaga_one_pole_coefficient(cutoff_hz(c->nz_lpcut), ms_rate_f);
            enaga_one_pole_process(&v->nz_lp, a, sub_nz, sub_nz, (int)m);
            if (c->nz_type == 1u) {
                enaga_one_pole_process(&v->nz_lp2, a * 0.5f, sub_nz, sub_nz, (int)m);
            }
        }
        /* TONE: 64 = flat, above = high-pass, below = low-pass. */
        if (c->nz_tone != 64u) {
            u32 high = c->nz_tone > 64u;
            u32 t = high ? ((u32)c->nz_tone - 64u) * 2u : (u32)c->nz_tone * 2u;
            float a = enaga_one_pole_coefficient(cutoff_hz((u8)(t > 127u ? 127u : t)),
                                                 ms_rate_f);

            for (i = 0; i < m; i++) {
                float low = enaga_one_pole_step(&v->nz_tone_lp, sub_nz[i], a);

                sub_nz[i] = high ? sub_nz[i] - low : low;
            }
        }
        /* --- VA for WARP (after the FM loop: the FM output scales the
         * VA phase increment, so the VA renders one sample at a time) --- */
        if (combine == MS_COMBINE_WARP) {
            enaga_oscillator_warp(&v->va_osc[0], sub_va, sub_fm, (int)m,
                                  (int)c->va_wave, va_dt, knob01(c->mix_camt),
                                  va_level, va_width);
        }
        /* --- COMBINE into sub_work --- */
        {
            float lva = knob01(c->mix_va);
            float lfm = knob01(c->mix_fm);
            float lnz = knob01(c->mix_nz);
            float camt = knob01(c->mix_camt);
            float meg = meg_level * ((float)((int)c->meg_depth - 64) * (1.0f / 63.0f));
            float amt = camt + meg; /* MEG drives the combine amount */
            if (amt < 0.0f) {
                amt = 0.0f;
            } else if (amt > 1.0f) {
                amt = 1.0f;
            }
            enaga_clear(w, (int)m);
            switch (combine) {
            case MS_COMBINE_SUM:
                enaga_mix(w, sub_va, (int)m, lva);
                enaga_mix(w, sub_fm, (int)m, lfm);
                enaga_mix(w, sub_nz, (int)m, lnz);
                break;
            case MS_COMBINE_RING:
                enaga_mix_product(w, sub_va, sub_fm, (int)m, lva * lfm * 2.0f);
                enaga_mix(w, sub_nz, (int)m, lnz);
                break;
            case MS_COMBINE_FOLD:
            case MS_COMBINE_SYNC:
            case MS_COMBINE_WARP:
                /* Sources are already combined by the generation loops. */
                enaga_mix(w, sub_va, (int)m, lva);
                enaga_mix(w, sub_fm, (int)m, lfm);
                enaga_mix(w, sub_nz, (int)m, lnz);
                break;
            case MS_COMBINE_AMIX:
                for (i = 0; i < m; i++) {
                    float a = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    w[i] = sub_va[i] * lva * (0.5f + 0.5f * a * amt)
                                  + sub_fm[i] * lfm * 0.5f + sub_nz[i] * lnz;
                }
                break;
            case MS_COMBINE_XOR:
                for (i = 0; i < m; i++) {
                    float av = sub_va[i] < 0.0f ? -sub_va[i] : sub_va[i];
                    float af = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    float s = ((sub_va[i] >= 0.0f) == (sub_fm[i] >= 0.0f)) ? 1.0f : -1.0f;
                    w[i] = s * (av * lva + af * lfm) * 0.5f + sub_nz[i] * lnz;
                }
                break;
            case MS_COMBINE_GATE:
                for (i = 0; i < m; i++) {
                    float af = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    float gated = af > amt * lva ? 0.0f : sub_va[i];
                    w[i] = gated * lva + sub_fm[i] * lfm + sub_nz[i] * lnz;
                }
                break;
            case MS_COMBINE_FLIP:
                for (i = 0; i < m; i++) {
                    float af = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    float va = af > amt * lva ? -sub_va[i] : sub_va[i];
                    w[i] = va * lva + sub_fm[i] * lfm + sub_nz[i] * lnz;
                }
                break;
            default:
                enaga_mix(w, sub_va, (int)m, lva);
                enaga_mix(w, sub_fm, (int)m, lfm);
                enaga_mix(w, sub_nz, (int)m, lnz);
                break;
            }
        }
        /* --- FILTER: cutoff per sub-block from base + FEG + FLFO + key-track --- */
        {
            /* FILTER ENV plus FENV DEP, both centred on 64 */
            float fegd_semi = ((float)c->flt_fegd + (float)c->feg_depth - 128.0f) * 0.75f;
            float feg_contrib;
            float flfo_semi = flfo_v * knob01(c->flt_lfod) * 48.0f;
            float key_semi = (float)((int)v->note - 60) * knob01(c->flt_keytrk);
            float total_semi;
            if (fegd_semi < 0.0f) {
                feg_contrib = feg_level * feg_level * fegd_semi; /* exponential */
            } else {
                feg_contrib = feg_level * fegd_semi;
            }
            total_semi = feg_contrib + flfo_semi + key_semi;
            cut_hz = cutoff_hz(c->flt_cut) * enaga_semitones(total_semi) * v->cut_var;
            if (cut_hz < 20.0f) {
                cut_hz = 20.0f;
            } else if (cut_hz > 18000.0f) {
                cut_hz = 18000.0f;
            }
            q = q_from_knob(c->flt_reso);
            g = enaga_tan_pi(cut_hz * ms_inv_rate);
            k = enaga_reciprocal(q);
            a1 = enaga_reciprocal(1.0f + g * (g + k));
            v->svf_c.a1 = a1;
            v->svf_c.a2 = g * a1;
            v->svf_c.a3 = g * v->svf_c.a2;
            v->svf_c.k = k;
            switch (c->flt_type) {
            case MS_FILT_LP12:
                enaga_svf_process(&v->svf1, &v->svf_c, ENAGA_SVF_LOW,
                                  w, w, (int)m);
                break;
            case MS_FILT_LP24:
                enaga_svf_cascade(&v->svf1, &v->svf_c, &v->svf2, &v->svf_c,
                                  ENAGA_SVF_LOW, w, w, (int)m);
                break;
            case MS_FILT_BP12:
                enaga_svf_process(&v->svf1, &v->svf_c, ENAGA_SVF_BAND,
                                  w, w, (int)m);
                break;
            case MS_FILT_BP24:
                enaga_svf_cascade(&v->svf1, &v->svf_c, &v->svf2, &v->svf_c,
                                  ENAGA_SVF_BAND, w, w, (int)m);
                break;
            case MS_FILT_HP12:
                enaga_svf_process(&v->svf1, &v->svf_c, ENAGA_SVF_HIGH,
                                  w, w, (int)m);
                break;
            case MS_FILT_HP24:
                enaga_svf_cascade(&v->svf1, &v->svf_c, &v->svf2, &v->svf_c,
                                  ENAGA_SVF_HIGH, w, w, (int)m);
                break;
            case MS_FILT_LADDER:
                ms_ladder_process(v->lad_z, cut_hz * ms_inv_rate, q, w, (int)m);
                break;
            case MS_FILT_NOTCH:
            case MS_FILT_PEAK:
            default:
                if (cut_hz != v->bq_cut || q != v->bq_q
                    || ms_rate_f != v->bq_rate || c->flt_type != v->bq_type) {
                    v->bq_cut = cut_hz;
                    v->bq_q = q;
                    v->bq_rate = ms_rate_f;
                    v->bq_type = c->flt_type;
                    enaga_biquad_design(&v->bq_c,
                                        c->flt_type == MS_FILT_NOTCH
                                            ? ENAGA_BIQUAD_NOTCH : ENAGA_BIQUAD_PEAK,
                                        cut_hz, q, 0.0f, ms_rate_f);
                }
                enaga_biquad_process(&v->bq, &v->bq_c, w, w, (int)m);
                break;
            }
        }
        /* --- DRIVE + DYNAMICS --- */
        if (c->mix_drive > 0u) {
            enaga_tanh_buffer(w, (int)m, 1.0f + knob01(c->mix_drive) * 3.0f);
        }
        if (c->mix_crush > 0u) {
            /* CRSH: 12 bits at 1 down to 2 bits at 127. */
            float steps = enaga_exp2(11.0f - (float)(c->mix_crush - 1u) * (10.0f / 126.0f));
            float step = enaga_reciprocal(steps);

            for (i = 0; i < m; i++) {
                w[i] = (float)enaga_floor_int(w[i] * steps + 0.5f) * step;
            }
        }
        compress(&v->comp, w, m);
        if (dc_rate != ms_rate_f) {
            dc_rate = ms_rate_f;
            dc_coef = enaga_dc_blocker_coefficient(10.0f, ms_rate_f);
        }
        enaga_dc_blocker_process(&v->dc, dc_coef,
                                 w, w, (int)m);
        /* --- SUB sine (post-filter, follows the note one octave down) --- */
        if (c->va_sub != 0u) {
            float sub_dt = dt_clamp(note_freq(v->note) * 0.5f * pitch_factor * ms_inv_rate);
            float sub_level = knob01(c->va_sub) * 0.8f;
            u32 sub_dp = phase_inc(sub_dt);
            for (i = 0; i < m; i++) {
                v->sub_phase += sub_dp;
                w[i] += enaga_sin_turns(enaga_unipolar(v->sub_phase))
                               * sub_level;
            }
        }
        /* --- AEG (rendered here, at the end: sub_va is free now that the
         * VA render has consumed it) + master + velocity --- */
        render_env_split(&v->aeg, &v->aeg_s, sub_va, m, rel_at);
        env_curve(sub_va, m, c->aeg_depth);
        /* CHIP CRSH outside WAVE: the loudness moves in chip-style volume steps, 15 down to 2. */
        if (c->osc2_engine == MS_OSC2_CHIP && c->mix_fm > 0u && chip_mode_of(c->chip_mode) != CHIP_WAVE) {
            int cut = (int)(fm_index * 14.0f + 0.5f);

            if (cut > 0) {
                float steps = (float)(16 - cut);
                float step = enaga_reciprocal(steps);

                for (i = 0; i < m; i++) {
                    sub_va[i] = (float)enaga_floor_int(sub_va[i] * steps + 0.5f) * step;
                }
            }
        }
        {
            float depth = knob01(c->alfo_depth);
            float gain = 1.0f + alfo_v * depth;
            if (gain < 0.0f) {
                gain = 0.0f;
            }
            enaga_scale(sub_va, (int)m, gain);
        }
        enaga_multiply(w, sub_va, (int)m);
        master = knob01(c->mix_master);
        /* Velocity: 1 when VEL is 0, vel/127 when VEL is 127. */
        vel_scale = (1.0f - knob01(c->env_vel)) + knob01(c->env_vel) * knob01(v->vel);
        enaga_scale(w, (int)m, master * vel_scale);
        /* Copy out when the destination is not the work buffer itself. */
        if (out != sub_work) {
            for (i = 0; i < m; i++) {
                out[done + i] = w[i];
            }
        }
        done += m;
    }
}

/* --- audition: one 1024-frame sub-block per draw visit into the ring --- */
void ms_audition_step(void)
{
    u32 w;
    u32 i;
    u32 blocks = 0;
    if (ms_render.state == MS_R_RENDERING) {
        return;
    }
    while (ms_ring.active && blocks < MS_RING_MAX_BLOCKS &&
           ms_ring.write - ms_ring.read < MS_RING_TARGET) {
        if (ms_vec_idle()) {
            ms_ring.active = 0;
            return;
        }
        ms_vec_render(MS_SUB_FRAMES);
        w = ms_ring.write % MS_RING_FRAMES;
        for (i = 0; i < MS_SUB_FRAMES; i++) {
            aud_ring[w] = sub_work[i];
            if (++w == MS_RING_FRAMES) {
                w = 0;
            }
        }
        ms_ring.write += MS_SUB_FRAMES;
        blocks++;
    }
    /* Audio hook too slow: drop the oldest rather than overrun. */
    if (ms_ring.write - ms_ring.read > MS_RING_FRAMES) {
        ms_ring.read = ms_ring.write - MS_RING_FRAMES;
    }
}

u32 ms_audition_peak(void)
{
    u32 i;
    u32 n;
    u32 at;
    float peak = 0.0f;
    n = ms_ring.write - ms_ring.read;
    if (n > MS_RING_FRAMES) {
        n = MS_RING_FRAMES;
    }
    if (n > 256u) {
        n = 256u;
    }
    at = ms_ring.read % MS_RING_FRAMES;
    for (i = 0; i < n; i++) {
        float s = aud_ring[at];
        at = at + 1u == MS_RING_FRAMES ? 0u : at + 1u;
        if (s < 0.0f) {
            s = -s;
        }
        if (s > peak) {
            peak = s;
        }
    }
    return (u32)(peak * 1000.0f);
}

void ms_audition_mix(float *out_l, float *out_r, u32 frames)
{
    u32 i;
    u32 n;
    u32 at;
    if (out_l == 0 || out_r == 0 || frames == 0u) {
        return;
    }
    n = ms_ring.write - ms_ring.read;
    if (n > MS_RING_FRAMES) {
        n = MS_RING_FRAMES;
    }
    if (n > frames) {
        n = frames;
    }
    at = ms_ring.read % MS_RING_FRAMES;
    for (i = 0; i < n; i++) {
        float s = aud_ring[at];
        at = at + 1u == MS_RING_FRAMES ? 0u : at + 1u;
        float l = out_l[i] + s;
        float r = out_r[i] + s;
        if (l > 1.0f) {
            l = 1.0f;
        }
        if (l < -1.0f) {
            l = -1.0f;
        }
        if (r > 1.0f) {
            r = 1.0f;
        }
        if (r < -1.0f) {
            r = -1.0f;
        }
        out_l[i] = l;
        out_r[i] = r;
    }
    ms_ring.read += n;
}
