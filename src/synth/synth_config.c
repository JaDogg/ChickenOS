// Config defaults, DNA, slots, and knob mapping helpers.
#include <stdint.h>
#include <stddef.h>

#include <enaga/dsp.h>

#include "macro_synth.h"
#include "synth_internal.h"
#include "stk_layout.h"
#include "core/str.h"
#include "core/stock.h"
#include "name_edit.h"

extern u8 synth_is_stepped(int pi);
extern u8 synth_pmax(int pi);

float knob01(u8 k) { return (float)k * 0.0078740157f; } /* k / 127 */

/* Knob 0-127 -> milliseconds, quadratic (0-2000 for attack, 0-4000 for
 * decay/release with the *0.248 factor at the call site). */
float knob_ms(u8 k, float full)
{
    return (float)k * (float)k * (full * 0.000062f); /* k^2 * full/16129 */
}

/* One-pole ADSR coefficient for a time constant in ms. */
float env_coefficient(float ms)
{
    if (ms < 0.5f) {
        return 1.0f;
    }
    return 1.0f - enaga_exp(-enaga_reciprocal(ms * ms_khz));
}

void env_shape_from_knobs(enaga_envelope_shape *s, u8 a, u8 d, u8 sus, u8 r)
{
    s->attack = env_coefficient(knob_ms(a, 2000.0f));
    s->decay = env_coefficient(knob_ms(d, 4000.0f));
    s->sustain = knob01(sus);
    /* Release (the V1 lesson, generalised): the one-pole release reaches
     * exactly 0 after ~6.5 time constants, so the coefficient uses
     * tau = release_ms / 10 — the same 10:1 ratio as V1's 50 ms tau in
     * its 500 ms tail — and the file render starts the release exactly
     * release_ms before the file end (see open_render_file). The
     * envelope therefore finishes at ~0 at the file end for any
     * release setting, instead of ending at ~37% of sustain. */
    s->release = env_coefficient(knob_ms(r, 4000.0f) * 0.1f);
}

/* AMP DEP: bends the amp envelope. 64 = as is, 0 = squared (snappier),
 * 127 = rounded (fuller). The end points 0 and 1 never move. */
void env_curve(float *buf, u32 m, u8 depth)
{
    float bend = (float)((int)depth - 64) * (1.0f / 64.0f);
    u32 i;

    if (depth == 64u) {
        return;
    }
    for (i = 0; i < m; i++) {
        buf[i] += bend * buf[i] * (1.0f - buf[i]);
    }
}

/* FILTER C2 (CDEC): cutoff above centre lengthens the amp decay, below shortens it. */
u8 amp_decay_knob(const ms_config_t *c)
{
    int d = (int)c->aeg_d + ((int)c->flt_c2d * ((int)c->flt_cut - 64)) / 64;

    return (u8)(d < 0 ? 0 : d > 127 ? 127 : d);
}

/* Cutoff knob 0-127 -> Hz, log 20 Hz-18 kHz. */
float cutoff_hz(u8 k)
{
    return 20.0f * enaga_exp2(knob01(k) * 9.813781f); /* log2(900) */
}

/* Resonance knob 0-127 -> Q 0.707-8. */
float q_from_knob(u8 k) { return 0.7071f + knob01(k) * 7.2929f; }

/* Detune knob 0-127 (64 = centre) -> semitone offset, +/-50 cents. */
float detune_semi(u8 k) { return ((float)k - 64.0f) * 0.0078125f; }

/* Note -> frequency: 440 * 2^((note-69)/12). */
float note_freq(u8 note)
{
    return 440.0f * enaga_semitones((float)note - 69.0f);
}
/* --- config --- */

void ms_config_defaults(ms_config_t *c)
{
    u32 i;
    for (i = 0; i < (u32)sizeof(ms_config_t); i++) {
        ((u8 *)c)[i] = 0;
    }
    c->oct = 3;           /* no shift */
    c->va_wave = MS_WAVE_SAW;
    c->va_stack = 0;      /* 1 saw */
    c->va_detune = 64;
    c->va_level = 100;
    c->va_pulsew = 64;    /* 50% */
    c->va_sync = 0;
    c->va_sub = 0;        /* sub off */
    c->va_drop = 0;
    c->fm_ratio = 1;      /* ratio 2, as V1 */
    c->fm_index = 32;     /* index 2.0, as V1 */
    c->fm_level = 80;
    c->fm_fdbk = 0;
    c->fm_wave = 0;       /* sine modulator */
    c->fm_detune = 64;
    c->fm_modlvl = 100;
    c->fm_oct = 0;
    c->nz_type = 0;
    c->nz_level = 100;    /* internal gain; mix_nz still gates output */
    c->nz_lpcut = 100;
    c->nz_tone = 64;
    c->mix_va = 100;
    c->mix_fm = 80;
    c->mix_nz = 0;
    c->mix_combine = MS_COMBINE_SUM;
    c->mix_camt = 64;
    c->mix_drive = 0;
    c->mix_crush = 0;
    c->mix_master = 100;
    c->flt_type = MS_FILT_LP24;
    c->flt_cut = 90;      /* ~4 kHz, as V1 */
    c->flt_reso = 0;      /* Q 0.7071, as V1 */
    c->flt_keytrk = 0;
    c->flt_fegd = 64;     /* no FEG depth */
    c->flt_lforate = 0;
    c->flt_lfod = 0;      /* no FLFO depth */
    c->flt_c2d = 0;
    c->aeg_a = 8;         /* ~10 ms */
    c->aeg_d = 28;        /* ~200 ms */
    c->aeg_s = 89;        /* 0.7 */
    c->aeg_r = 64;
    c->feg_a = 8;
    c->feg_d = 28;
    c->feg_s = 89;
    c->feg_r = 64;
    c->meg_a = 8;
    c->meg_d = 28;
    c->meg_s = 89;
    c->meg_r = 64;
    c->aeg_depth = 64;
    c->feg_depth = 64;
    c->meg_depth = 64;
    c->env_vel = 64;
    c->plfo_wave = 0;
    c->plfo_rate = 0;
    c->plfo_depth = 0;    /* no depth */
    c->plfo_dest = 0;
    c->alfo_wave = 0;
    c->alfo_rate = 0;
    c->alfo_depth = 0;
    c->alfo_dest = 1;
    c->flfo_wave = 0;
    c->flfo_rate = 0;
    c->flfo_depth = 0;
    c->flfo_dest = 2;
    c->mlfo_dest = MS_LFO_DEST_MORPH;
    c->osc2_engine = MS_OSC2_FM;
    c->dna_save = 0;   /* vector corner A slot */
    c->dna_load = 1;   /* corner B slot */
    c->dna_brda = 2;   /* corner C slot */
    c->dna_brdb = 3;   /* corner D slot */
    c->dna_mutate = 0; /* vector X */
    c->dna_evolve = 0;
    c->dna_seed = 0;
    c->rnd_pitch = 60;
    c->rnd_secs = MS_SECS_DEFAULT;
    c->rnd_name = 0;
    c->vec_xdepth = 64; /* vector LFOs off */
    c->vec_xrate = 64;
    c->vec_ydepth = 64;
    c->vec_yrate = 64;
    c->vec_xwave = 0;
    c->vec_ywave = 0;
}

void ms_config_copy(ms_config_t *dst, const ms_config_t *src)
{
    u32 i;
    for (i = 0; i < (u32)sizeof(ms_config_t); i++) {
        ((u8 *)dst)[i] = ((const u8 *)src)[i];
    }
}

/* The flat 0-127 parameter table: byte offsets into ms_config_t, in
 * page order. BREED and MUTATE walk this table. */
#define OFF(f) ((u16)offsetof(ms_config_t, f))
const u16 ms_param_offsets[MS_PARAM_COUNT] = {
    OFF(va_wave), OFF(va_stack), OFF(va_detune), OFF(va_level),
    OFF(va_pulsew), OFF(va_sync), OFF(va_sub), OFF(va_drop),
    OFF(fm_ratio), OFF(fm_index), OFF(fm_level), OFF(fm_fdbk),
    OFF(fm_wave), OFF(fm_detune), OFF(fm_modlvl), OFF(fm_oct),
    OFF(nz_type), OFF(nz_level), OFF(nz_lpcut), OFF(nz_tone),
    OFF(mix_va), OFF(mix_fm), OFF(mix_nz), OFF(mix_combine),
    OFF(mix_camt), OFF(mix_drive), OFF(mix_crush), OFF(mix_master),
    OFF(flt_type), OFF(flt_cut), OFF(flt_reso), OFF(flt_keytrk),
    OFF(flt_fegd), OFF(flt_lforate), OFF(flt_lfod), OFF(flt_c2d),
    OFF(aeg_a), OFF(aeg_d), OFF(aeg_s), OFF(aeg_r),
    OFF(feg_a), OFF(feg_d), OFF(feg_s), OFF(feg_r),
    OFF(meg_a), OFF(meg_d), OFF(meg_s), OFF(meg_r),
    OFF(aeg_depth), OFF(feg_depth), OFF(meg_depth), OFF(env_vel),
    OFF(plfo_wave), OFF(plfo_rate), OFF(plfo_depth), OFF(plfo_dest),
    OFF(alfo_wave), OFF(alfo_rate), OFF(alfo_depth), OFF(alfo_dest),
    OFF(flfo_wave), OFF(flfo_rate), OFF(flfo_depth), OFF(flfo_dest),
    OFF(mlfo_wave), OFF(mlfo_rate), OFF(mlfo_depth), OFF(mlfo_dest),
    OFF(oct), OFF(osc2_engine),
    OFF(dna_save), OFF(dna_load), OFF(dna_brda), OFF(dna_brdb),
    OFF(dna_mutate), OFF(dna_evolve), OFF(dna_seed),
    OFF(rnd_pitch), OFF(rnd_secs), OFF(rnd_name), OFF(vec_xdepth),
    OFF(vec_xrate), OFF(vec_ydepth), OFF(vec_yrate),
    OFF(vec_xwave), OFF(vec_ywave)
};

/* --- DNA: breed / mutate / slots (our flavour of the Woovebox dnA idea) --- */

static void dna_seed_nz(uint32_t *seed)
{
    if (*seed == 0u) {
        *seed = 0xA5A5A5A5u;
    }
}

void ms_breed(ms_config_t *child, const ms_config_t *a, const ms_config_t *b,
              u8 blend, uint32_t *seed)
{
    const u32 lim = (u32)offsetof(ms_config_t, dna_save);
    u32 i;

    dna_seed_nz(seed);
    for (i = 0; i < MS_PARAM_COUNT; i++) {
        u32 off = ms_param_offsets[i];
        u8 av = MS_PARAM(a, i);
        u8 bv = MS_PARAM(b, i);
        u8 v;
        if (blend) {
            if (synth_is_stepped((int)i) || off >= lim) {
                v = av;
            } else {
                /* Average, rounded up when the sum is odd. */
                v = (u8)(((u32)av + (u32)bv + 1u) >> 1);
            }
        } else if (enaga_xorshift(seed) & 1u) {
            v = bv;
        } else {
            v = av;
        }
        MS_PARAM(child, i) = v;
    }
}

/* Walk 1-16 voice params by up to +/-32 (stepped ones by 1). OCT, master
 * level and the vector/render fields are left alone. */
void ms_mutate(ms_config_t *c, u8 amount, uint32_t *seed)
{
    dna_seed_nz(seed);
    u32 n = 1u + ((u32)amount >> 3);
    u32 step_max = 1u + ((u32)amount >> 2);
    u32 k;
    for (k = 0; k < n; k++) {
        u32 idx = enaga_xorshift(seed) % PI_OCT;
        u32 r = enaga_xorshift(seed);
        i32 delta, v, hi;
        if (idx == PI_MIX_MASTER || idx == PI_MIX_WIDTH) {
            continue;
        }
        delta = synth_is_stepped((int)idx) ? 1 : (i32)(1u + r % step_max);
        if (r & 0x10000u) {
            delta = -delta;
        }
        hi = (i32)synth_pmax((int)idx);
        v = (i32)MS_PARAM(c, idx) + delta;
        if (v < 0) {
            v = 0;
        } else if (v > hi) {
            v = hi;
        }
        MS_PARAM(c, idx) = (u8)v;
    }
}

void ms_slot_save(u8 slot, const ms_config_t *c)
{
    if (slot < MS_CONFIG_SLOTS) {
        ms_config_copy(&ms_slots[slot], c);
    }
}

void ms_slot_load(u8 slot, ms_config_t *c)
{
    if (slot < MS_CONFIG_SLOTS) {
        ms_config_copy(c, &ms_slots[slot]);
    }
}
