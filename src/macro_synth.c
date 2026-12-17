/* Macro synth engine — VA + FM + noise, one voice (SmplTrek 3.2.174).
 *
 * Freestanding C, no libc, no division, no heap, no BSS reliance — the
 * same rules as the other Enaga builds (Enaga flag recipe +
 * -fno-zero-initialized-in-bss). Library module: no _start, no shim,
 * no hooks. The EXTRA launcher's payload calls into it.
 *
 * Stock functions are called through pointers to their absolute
 * addresses (same contracts as synth.c): Cache_wbInv 0xC16ACA00,
 * draw_text 0xC166F4E0, file_open 0xC1602B88, file_write 0xC1602AE0,
 * file_close 0xC1602B0C, file_lseek 0xC1602B74, file_sync 0xC1602B64,
 * file_unlink 0xC1602A7C, file_mkdir 0xC1602B04. file_open mode 0x32
 * (FA_OPEN_APPEND|FA_WRITE) is the only proven mode.
 *
 * Memory: sub_va (1024 floats, also the WAV read window) and obuf (4096 u16)
 * fill the 12 KiB .bigdata region exactly; sub_fm, sub_nz, sub_work are in
 * .far and aud_ring (MS_RING_FRAMES floats) in .smfdata.
 * The voice renders in 1024-frame sub-blocks. The file render writes
 * 2048 frames (16 KiB) per file_write. The audition ring is fed up to a
 * few sub-blocks per draw visit and drained by the FX audio hook.
 */

#include <stdint.h>
#include <stddef.h>

#include <enaga/dsp.h>

#include "macro_synth.h"
#include "ui_fmt.h"

extern u8 synth_is_stepped(int pi);
extern u8 synth_pmax(int pi);

typedef struct { int x; int y; } Point;

typedef void (*cache_wbinv_fn)(u32 addr, u32 size, u32 type, int wait);
typedef void (*cache_wb_fn)(const void *addr, u32 size, u32 type, int wait);
typedef void (*draw_text_fn)(void *canvas, const char *text, const Point *pos,
                              int grey, int mode);
typedef void *(*file_open_fn)(const char *path, u32 mode);
typedef u32 (*file_write_fn)(void *fil, const void *buf, u32 *count);
typedef u32 (*file_close_fn)(void *fil);
typedef u32 (*file_lseek_fn)(void *fil, u32 offset);
typedef u32 (*file_sync_fn)(void *fil);
typedef u32 (*file_unlink_fn)(const char *path);
typedef u32 (*file_mkdir_fn)(const char *path);
typedef u32 (*file_read_fn)(void *fil, void *buf, u32 *count);

#define CACHE_WBINV ((cache_wbinv_fn)0xC16ACA00u)
#define CACHE_WB ((cache_wb_fn)0xC16ACA20u)
#define DRAW_TEXT ((draw_text_fn)0xC166F4E0u)
#define FILE_OPEN ((file_open_fn)0xC1602B88u)
#define FILE_WRITE ((file_write_fn)0xC1602AE0u)
#define FILE_CLOSE ((file_close_fn)0xC1602B0Cu)
#define FILE_LSEEK ((file_lseek_fn)0xC1602B74u)
#define FILE_SYNC ((file_sync_fn)0xC1602B64u)
#define FILE_UNLINK ((file_unlink_fn)0xC1602A7Cu)
#define FILE_MKDIR ((file_mkdir_fn)0xC1602B04u)
#define FILE_READ ((file_read_fn)0xC1602B80u)
#define MODE_READ 0x01u

#define MODE_APPEND_WRITE 0x32u
#define PAYLOAD_BYTES 0x20000u /* code + the .bigdata buffers, so the file DMA sees them */

/* Where ms_render_step is. 2 entered, 3 in the voice, 4 voice done,
 * 6 writing, 7 write returned. */
u32 ms_dbg_phase;
u32 ms_obuf_probe;

/* --- globals (payload RAM, .far; guard-initialised, never BSS-relied) --- */
ms_config_t ms_cfg;
ms_voice_t ms_voice;
ms_render_t ms_render;
ms_wav_src_t ms_wav __attribute__((section(".data"))) = {0};
ms_ring_t ms_ring;
ms_config_t ms_slots[MS_CONFIG_SLOTS];

/* --- quality / rate: internal sample rate = 48000 / ms_decim --- */
static u32 ms_decim = 1u;
static u32 ms_dshift = 0u;                   /* log2(decim) */
static float ms_inv_rate = 0.0000208333333f; /* 1/rate */
static float ms_rate_f = 48000.0f;
static float ms_khz = 48.0f;                 /* frames per ms */
static void ms_set_decim(u32 sh)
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
static float sub_va[1024] __attribute__((section(".bigdata"))) = {0.0f};
static float sub_fm[1024] __attribute__((aligned(8))); /* .far */
static float sub_nz[1024] __attribute__((aligned(8))); /* .far: cleared by ensure_init */
static float sub_work[1024] __attribute__((aligned(8))); /* .far */
u16 obuf[4096] __attribute__((section(".bigdata"))) = {0}; /* also skipback.c */
static float aud_ring[MS_RING_FRAMES] __attribute__((section(".smfdata")));

/* 44-byte RIFF header with placeholder lengths (patched at close), as V1. */
static const u8 wav_header[44] = {
    'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
    'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
    0x80, 0xBB, 0x00, 0x00, /* 48000 sample rate */
    0x00, 0xEE, 0x02, 0x00, /* 192000 byte rate */
    4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0
};

static const char *const pool_dirs[3] = {
    "SmplTrek", "SmplTrek/Pool", "SmplTrek/Pool/Audio"
};
/* 118-byte mono 48 kHz 16-bit WAV header as tools/stk_export.py dress_wav()
 * writes it (RIFF/fmt/cue/LIST/data); RIFF size at 4 and data size at 114
 * are patched per pad. */
static const u8 kit_wav_hdr[118] = {82, 73, 70, 70, 110, 0, 0, 0, 87, 65, 86, 69, 102, 109, 116, 32, 16, 0, 0, 0, 1, 0, 1, 0, 128, 187, 0, 0, 0, 119, 1, 0, 2, 0, 16, 0, 99, 117, 101, 32, 28, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 100, 97, 116, 97, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 76, 73, 83, 84, 30, 0, 0, 0, 97, 100, 116, 108, 108, 97, 98, 108, 18, 0, 0, 0, 1, 0, 0, 0, 84, 101, 109, 112, 111, 58, 32, 48, 48, 48, 46, 48, 0, 0, 100, 97, 116, 97, 0, 0, 0, 0};
static const char kit_dirs_k[3][20] = {"SmplTrek", "SmplTrek/Pool", "SmplTrek/Pool/Kit"};
static const char name_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
#define NAME_CHAR_COUNT 38u

/* LFO rates: cycles per beat (BPM fractions). */
static const float lfo_beats[8] = {
    0.0625f, 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f
};

/* File-exists check, plugged in by the launcher once D-exp-1 is answered.
 * NULL = unknown, so assume the file exists and always ask. */
static ms_file_exists_fn file_exists_fn = 0;

/* Release frame for the file render (the AEG release knob's time before
 * the file end); audition uses 0xFFFFFFFF (no scheduled release —
 * note-off releases). */
static u32 release_frame = 0xFFFFFFFFu;

/* --- small helpers (no division, no libcalls) --- */

static void put_u32_le(u8 *dst, u32 v)
{
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
    dst[2] = (u8)((v >> 16) & 0xFFu);
    dst[3] = (u8)((v >> 24) & 0xFFu);
}

static float knob01(u8 k) { return (float)k * 0.0078740157f; } /* k / 127 */

/* Knob 0-127 -> milliseconds, quadratic (0-2000 for attack, 0-4000 for
 * decay/release with the *0.248 factor at the call site). */
static float knob_ms(u8 k, float full)
{
    return (float)k * (float)k * (full * 0.000062f); /* k^2 * full/16129 */
}

/* One-pole ADSR coefficient for a time constant in ms. */
static float env_coefficient(float ms)
{
    if (ms < 0.5f) {
        return 1.0f;
    }
    return 1.0f - enaga_exp(-enaga_reciprocal(ms * ms_khz));
}

static void env_shape_from_knobs(enaga_envelope_shape *s, u8 a, u8 d, u8 sus, u8 r)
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
static void env_curve(float *buf, u32 m, u8 depth)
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
static u8 amp_decay_knob(const ms_config_t *c)
{
    int d = (int)c->aeg_d + ((int)c->flt_c2d * ((int)c->flt_cut - 64)) / 64;

    return (u8)(d < 0 ? 0 : d > 127 ? 127 : d);
}

/* Cutoff knob 0-127 -> Hz, log 20 Hz-18 kHz. */
static float cutoff_hz(u8 k)
{
    return 20.0f * enaga_exp2(knob01(k) * 9.813781f); /* log2(900) */
}

/* Resonance knob 0-127 -> Q 0.707-8. */
static float q_from_knob(u8 k) { return 0.7071f + knob01(k) * 7.2929f; }

/* Detune knob 0-127 (64 = centre) -> semitone offset, +/-50 cents. */
static float detune_semi(u8 k) { return ((float)k - 64.0f) * 0.0078125f; }

/* Note -> frequency: 440 * 2^((note-69)/12). */
static float note_freq(u8 note)
{
    return 440.0f * enaga_semitones((float)note - 69.0f);
}

static void set_text_status(const char *text)
{
    char *s = ms_render.status;
    u32 i = 0;
    while (text[i] != 0 && i < 18u) {
        s[i] = text[i];
        i++;
    }
    s[i] = 0;
}

/* Three decimal digits, zero-padded, no NUL. Subtraction loops, not
 * division. Values here are 1..118 (10 s = 118 blocks). */
static void put_u3(char *dst, u32 v)
{
    u32 hundreds = 0, tens = 0;
    while (v >= 100u) {
        v -= 100u;
        hundreds++;
    }
    while (v >= 10u) {
        v -= 10u;
        tens++;
    }
    dst[0] = (char)('0' + hundreds);
    dst[1] = (char)('0' + tens);
    dst[2] = (char)('0' + v);
}

static void set_progress_status(void)
{
    char *s = ms_render.status;
    s[0] = 'R'; s[1] = 'E'; s[2] = 'N'; s[3] = 'D'; s[4] = 'E'; s[5] = 'R';
    s[6] = ' ';
    put_u3(s + 7, ms_render.block_idx + 1u);
    s[10] = '/';
    put_u3(s + 11, ms_render.blocks_total);
    s[14] = 0;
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
    c->va_glide = 0;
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
    c->flt_lfod = 64;     /* no FLFO depth */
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
    c->plfo_depth = 64;   /* no depth */
    c->plfo_dest = 0;
    c->alfo_wave = 0;
    c->alfo_rate = 0;
    c->alfo_depth = 64;
    c->alfo_dest = 1;
    c->flfo_wave = 0;
    c->flfo_rate = 0;
    c->flfo_depth = 64;
    c->flfo_dest = 2;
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
    OFF(va_pulsew), OFF(va_sync), OFF(va_sub), OFF(va_glide),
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
    OFF(oct),
    OFF(dna_save), OFF(dna_load), OFF(dna_brda), OFF(dna_brdb),
    OFF(dna_mutate), OFF(dna_evolve), OFF(dna_seed),
    OFF(rnd_pitch), OFF(rnd_secs), OFF(rnd_name), OFF(vec_xdepth),
    OFF(vec_xrate), OFF(vec_ydepth), OFF(vec_yrate),
    OFF(vec_xwave), OFF(vec_ywave)
};

/* --- DNA: breed / mutate / slots (our flavour of the Woovebox dnA idea) --- */

void ms_breed(ms_config_t *child, const ms_config_t *a, const ms_config_t *b,
              u8 blend, uint32_t *seed)
{
    u32 i;
    for (i = 0; i < MS_PARAM_COUNT; i++) {
        u8 av = MS_PARAM(a, i);
        u8 bv = MS_PARAM(b, i);
        u8 v;
        if (blend) {
            /* Average, rounded up when the sum is odd. */
            v = (u8)(((u32)av + (u32)bv + 1u) >> 1);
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
#define MS_NOISE_SEED (*(volatile u32 *)0xC16F3EE4u ^ *(volatile u32 *)0xC1500CF4u)
#endif

static void voice_reset_dsp(ms_voice_t *v, const ms_config_t *c)
{
    u32 i;
    float freq = note_freq(v->note);
    float inv_rate = ms_inv_rate;
    float ratio = 1.0f;
    if (c->fm_ratio == 1u) {
        ratio = 2.0f;
    } else if (c->fm_ratio == 2u) {
        ratio = 3.0f;
    }
    v->dt_va = freq * inv_rate;
    v->inv_dt_va = enaga_reciprocal(v->dt_va);
    v->dt_fm = v->dt_va * fm_oct_ratio(c->fm_oct);
    v->dt_mod = v->dt_fm * ratio;
    v->dp_va = phase_inc(v->dt_va);
    v->dp_fm = phase_inc(v->dt_fm);
    v->dp_mod = phase_inc(v->dt_mod);
    v->bq_cut = 0.0f;
    for (i = 0; i < 7u; i++) {
        v->va_osc[i].phase = 0;
    }
    v->fm_car.phase = 0;
    v->fm_mod.phase = 0;
    v->fm_prev = 0.0f;
    v->sync_carry = 0.0f;
    v->sub_phase = 0;
    v->sync_osc.phase = 0;
    v->nz_tone_lp.y = 0.0f;
    v->svf1.s1 = 0.0f; v->svf1.s2 = 0.0f;
    v->svf2.s1 = 0.0f; v->svf2.s2 = 0.0f;
    v->bq.x1 = 0.0f; v->bq.x2 = 0.0f; v->bq.y1 = 0.0f; v->bq.y2 = 0.0f;
    v->nz_lp.y = 0.0f;
    v->dc.x1 = 0.0f; v->dc.y1 = 0.0f;
    env_shape_from_knobs(&v->aeg_s, c->aeg_a, amp_decay_knob(c), c->aeg_s, c->aeg_r);
    env_shape_from_knobs(&v->feg_s, c->feg_a, c->feg_d, c->feg_s, c->feg_r);
    env_shape_from_knobs(&v->meg_s, c->meg_a, c->meg_d, c->meg_s, c->meg_r);
    v->aeg.stage = ENAGA_ENV_ATTACK; v->aeg.level = 0.0f;
    v->feg.stage = ENAGA_ENV_ATTACK; v->feg.level = 0.0f;
    v->meg.stage = ENAGA_ENV_ATTACK; v->meg.level = 0.0f;
    v->plfo.phase = 0; v->alfo.phase = 0; v->flfo.phase = 0;
    v->lfo_hold[0] = 0.0f; v->lfo_hold[1] = 0.0f; v->lfo_hold[2] = 0.0f;
    enaga_compressor_init(&v->comp, ms_rate_f);
    /* Noise seed: clock ticks ^ tempo word ^ note (the V1 seed recipe). */
    v->noise_state = MS_NOISE_SEED ^ (u32)v->note;
    if (v->noise_state == 0u) {
        v->noise_state = 0x12345678u;
    }
    v->lfo_noise_state = v->noise_state ^ 0x9E3779B9u;
    if (v->lfo_noise_state == 0u) {
        v->lfo_noise_state = 0x85EBCA6Bu;
    }
}

/* Played note + octave shift (oct 3 = none), clamped to MIDI range. */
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
    v->glide_from = (float)note;
    v->glide_pos = 1.0f;
    voice_reset_dsp(v, c);
}

/* ===== vector layer =====
 * Corners A-D = slots dna_save/load/brda/brdb. X = dna_mutate, Y = dna_evolve,
 * MODE = dna_seed (0 MORPH one voice on a blended config, 1 XFADE up to four
 * corner voices). Motion: vec_xdepth/xrate, vec_ydepth/yrate. Quality (live + export): rnd_name
 * (0 HIFI 48k, 1 MID 24k, 2 LOFI 12k). The corner being edited reads
 * ms_cfg (live edit buffer), the others read ms_slots. */
#define VEC_MIN_W 322u /* ~2% of 16129 */
static float vec_acc[1024] __attribute__((section(".far")));
static ms_voice_t vec_vx[3] __attribute__((section(".far")));
static ms_config_t vec_cfg;
static u32 vec_w[4];
static float vec_up_prev[3];
static u32 vec_set; /* chord note being rendered; 0 outside chord kits */
static ms_voice_t ch_vx[2][4] __attribute__((section(".far")));
static float ch_mix[1024] __attribute__((section(".far")));
static u8 kit_up[30] __attribute__((section(".far"))); /* 3rd, 5th per pad */
static u8 kit_nv;
u8 ms_kit_choke; /* 1 = every pad in choke group 1 (mono) */
static u8 vec_xf;
u8 ms_vec_edit;
u8 ms_vec_x, ms_vec_y; /* effective X/Y after the LFOs (for the UI dot) */
static float vec_phx, vec_phy; /* LFO phases, turns */

static u32 vec_slot(u32 j)
{
    u8 v = j == 0u ? ms_cfg.dna_save : j == 1u ? ms_cfg.dna_load
         : j == 2u ? ms_cfg.dna_brda : ms_cfg.dna_brdb;
    return (u32)(v & 7u);
}

static const ms_config_t *vec_corner(u32 j)
{
    return j == (u32)ms_vec_edit ? &ms_cfg : &ms_slots[vec_slot(j)];
}

static void vec_wxy(u32 x, u32 y)
{
    u32 ix = 127u - x, iy = 127u - y;
    vec_w[0] = ix * iy;
    vec_w[1] = x * iy;
    vec_w[2] = ix * y;
    vec_w[3] = x * y;
}

/* LFO shape at p cycles (0..256), -1..1. RANDOM holds one value a cycle. */
static float vec_wave(u8 wave, float p, u32 axis)
{
    u32 cyc = (u32)p;
    p -= (float)cyc;
    if (wave == 1u) {
        return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
    }
    if (wave == 2u) {
        return p < 0.5f ? 2.0f * p : 2.0f * p - 2.0f;
    }
    if (wave == 3u) {
        u32 h = (cyc * 2u + axis + 1u) * 2654435761u;
        return (float)(h >> 24) * (1.0f / 127.5f) - 1.0f;
    }
    return enaga_sin_turns(p);
}

/* One axis: knob + shape * depth, clamped; advances the phase by `frames`
 * 48 kHz frames. 120 BPM like the voice LFOs (D-tmp-1). */
static float vec_axis(u8 knob, u8 depth, u8 rate, u8 wave, float *phase, u32 axis, u32 frames)
{
    float v = (float)knob;
    if (depth != 64u) {
        v += vec_wave(wave, *phase + (axis ? 0.25f : 0.0f), axis) * ((float)depth - 64.0f) * (127.0f / 64.0f);
        if (v < 0.0f) { v = 0.0f; }
        if (v > 127.0f) { v = 127.0f; }
    }
    *phase += lfo_beats[rate >> 4] * (2.0f * 0.0000208333333f) * (float)frames;
    if (*phase >= 256.0f) {
        *phase -= 256.0f;
    }
    return v;
}

static void vec_weights_s(u32 frames)
{
    float x = vec_axis(ms_cfg.dna_mutate, ms_cfg.vec_xdepth, ms_cfg.vec_xrate,
                       ms_cfg.vec_xwave, &vec_phx, 0u, frames);
    float y = vec_axis(ms_cfg.dna_evolve, ms_cfg.vec_ydepth, ms_cfg.vec_yrate,
                       ms_cfg.vec_ywave, &vec_phy, 1u, frames);
    ms_vec_x = (u8)(x + 0.5f);
    ms_vec_y = (u8)(y + 0.5f);
    vec_wxy((u32)ms_vec_x, (u32)ms_vec_y);
}

static void vec_weights(void)
{
    vec_weights_s(0u);
}

static void vec_blend(void)
{
    u32 i, j, best = 0;
    const u32 lim = (u32)offsetof(ms_config_t, dna_save);
    const ms_config_t *cc[4];
    ms_config_copy(&vec_cfg, &ms_cfg);
    for (j = 0; j < 4u; j++) {
        cc[j] = vec_corner(j);
        if (vec_w[j] > vec_w[best]) {
            best = j;
        }
    }
    for (i = 0; i < MS_PARAM_COUNT; i++) {
        u32 off = ms_param_offsets[i];
        u8 v;
        if (off >= lim) {
            continue;
        }
        if (synth_is_stepped((int)i)) {
            v = *((const u8 *)cc[best] + off);
        } else {
            u32 acc = 0;
            for (j = 0; j < 4u; j++) {
                acc += vec_w[j] * (u32)*((const u8 *)cc[j] + off);
            }
            v = (u8)((u32)((float)acc * (1.0f / 16129.0f) + 0.5f));
        }
        *((u8 *)&vec_cfg + off) = v;
    }
}

static ms_voice_t *vec_voice(u32 j)
{
    if (vec_set != 0u) {
        return &ch_vx[vec_set - 1u][j];
    }
    return j == 0u ? &ms_voice : &vec_vx[j - 1u];
}

/* Start a note on every voice in use. q: 0 HIFI 1 MID 2 LOFI. live=1
 * forces LOFI for XFADE (four voices). */
void ms_vec_begin(u8 note, u8 vel, u8 q, u8 live)
{
    u32 j;
    if (q > 2u) {
        q = 2u;
    }
    vec_xf = ms_cfg.dna_seed != 0u;
    if (vec_xf && live) {
        q = 2u;
    }
    ms_set_decim(q);
    vec_up_prev[vec_set] = 0.0f;
    vec_phx = 0.0f;
    vec_phy = 0.0f;
    vec_weights();
    if (!vec_xf) {
        vec_blend();
        ms_voice_init(vec_voice(0), &vec_cfg, note, vel);
    } else {
        for (j = 0; j < 4u; j++) {
            ms_voice_init(vec_voice(j), vec_corner(j), note, vel);
        }
    }
}

void ms_vec_release(void)
{
    u32 j;
    for (j = 0; j < 4u; j++) {
        ms_voice_t *v = vec_voice(j);
        v->gate = 0;
        v->aeg.stage = ENAGA_ENV_RELEASE;
        v->feg.stage = ENAGA_ENV_RELEASE;
        v->meg.stage = ENAGA_ENV_RELEASE;
    }
}

u32 ms_vec_idle(void)
{
    u32 j;
    if (!vec_xf) {
        return !ms_voice.gate && ms_voice.aeg.stage == ENAGA_ENV_IDLE;
    }
    vec_weights();
    for (j = 0; j < 4u; j++) {
        ms_voice_t *v = vec_voice(j);
        if (vec_w[j] >= VEC_MIN_W && (v->gate || v->aeg.stage != ENAGA_ENV_IDLE)) {
            return 0;
        }
    }
    return 1;
}

/* n output frames (<= 1024) -> sub_work at 48 kHz. */
void ms_vec_render(u32 n)
{
    u32 m = (n + ms_decim - 1u) >> ms_dshift;
    u32 i;
    vec_weights_s(n);
    if (!vec_xf) {
        vec_blend();
        ms_voice_render(vec_voice(0), &vec_cfg, sub_work, m);
    } else {
        u32 j, total = 0, best = 0;
        float rt;
        for (j = 0; j < 4u; j++) {
            if (vec_w[j] >= VEC_MIN_W) {
                total += vec_w[j];
            }
            if (vec_w[j] > vec_w[best]) {
                best = j;
            }
        }
        if (total == 0u) {
            vec_w[best] = 1u;
            total = 1u;
        }
        rt = enaga_reciprocal((float)total);
        for (i = 0; i < m; i++) {
            vec_acc[i] = 0.0f;
        }
        for (j = 0; j < 4u; j++) {
            float g;
            if (vec_w[j] < VEC_MIN_W && !(j == best && total == 1u)) {
                continue;
            }
            g = (float)vec_w[j] * rt;
            ms_voice_render(vec_voice(j), vec_corner(j), sub_work, m);
            for (i = 0; i < m; i++) {
                vec_acc[i] += sub_work[i] * g;
            }
        }
        for (i = 0; i < m; i++) {
            sub_work[i] = vec_acc[i];
        }
    }
    if (ms_dshift != 0u) {
        static const float fr[3][4] = {
            {1.0f, 1.0f, 1.0f, 1.0f}, {0.5f, 1.0f, 1.0f, 1.0f}, {0.25f, 0.5f, 0.75f, 1.0f}
        };
        const float *f = fr[ms_dshift];
        u32 k, r;
        float last = sub_work[m - 1u];
        for (k = m; k-- > 0u;) {
            float cur = sub_work[k];
            float pv = k ? sub_work[k - 1u] : vec_up_prev[vec_set];
            float diff = cur - pv;

            for (r = ms_decim; r-- > 0u;) {
                sub_work[(k << ms_dshift) + r] = pv + diff * f[r];
            }
        }
        vec_up_prev[vec_set] = last;
    }
}

/* Edit buffer <-> corner slot. The vector fields stay in ms_cfg. */
static void vec_keep_swap(const ms_config_t *src)
{
    ms_config_t k;
    ms_config_copy(&k, &ms_cfg);
    ms_config_copy(&ms_cfg, src);
    ms_cfg.dna_save = k.dna_save; ms_cfg.dna_load = k.dna_load;
    ms_cfg.dna_brda = k.dna_brda; ms_cfg.dna_brdb = k.dna_brdb;
    ms_cfg.dna_mutate = k.dna_mutate; ms_cfg.dna_evolve = k.dna_evolve;
    ms_cfg.dna_seed = k.dna_seed;
    ms_cfg.rnd_pitch = k.rnd_pitch; ms_cfg.rnd_secs = k.rnd_secs;
    ms_cfg.rnd_name = k.rnd_name; 
    ms_cfg.vec_xdepth = k.vec_xdepth; ms_cfg.vec_xrate = k.vec_xrate;
    ms_cfg.vec_ydepth = k.vec_ydepth; ms_cfg.vec_yrate = k.vec_yrate;
    ms_cfg.vec_xwave = k.vec_xwave; ms_cfg.vec_ywave = k.vec_ywave;
}

void ms_vec_commit(void)
{
    ms_config_copy(&ms_slots[vec_slot(ms_vec_edit)], &ms_cfg);
}

void ms_vec_load_edit(void)
{
    vec_keep_swap(&ms_slots[vec_slot(ms_vec_edit)]);
}

void ms_vec_set_edit(u8 j)
{
    ms_vec_commit();
    ms_vec_edit = (u8)(j & 3u);
    ms_vec_load_edit();
}

void ms_vec_init(void)
{
    ms_vec_edit = 0;
    ms_vec_load_edit();
}

void ms_note_on(u8 note, u8 vel)
{
    u8 prev = ms_voice.note;
    u8 was_gate = ms_voice.gate;
    ms_vec_begin(note, vel, ms_cfg.rnd_name, 1u);
    /* Legato glide: set AFTER init, which resets the glide state. */
    if (was_gate && ms_cfg.va_glide > 0u && prev != oct_note(&vec_cfg, note) && !vec_xf) {
        ms_voice.glide_from = (float)prev;
        ms_voice.glide_pos = 0.0f;
    }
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
    (void)note;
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
static void lfo_step(ms_voice_t *v, const ms_config_t *c, u32 n,
                     float *plfo, float *alfo, float *flfo)
{
    float bpm = 120.0f; /* D-tmp-1: project tempo word when pinned */
    float beats_per_sec = bpm * 0.0166666667f;
    float dt_p = lfo_beats[c->plfo_rate >> 4] * beats_per_sec * ms_inv_rate;
    float dt_a = lfo_beats[c->alfo_rate >> 4] * beats_per_sec * ms_inv_rate;
    float dt_f = lfo_beats[c->flfo_rate >> 4] * beats_per_sec * ms_inv_rate;
    u32 old_p = v->plfo.phase, old_a = v->alfo.phase, old_f = v->flfo.phase;
    v->plfo.phase += (u32)(i32)(dt_p * (float)n * 4294967296.0f);
    v->alfo.phase += (u32)(i32)(dt_a * (float)n * 4294967296.0f);
    v->flfo.phase += (u32)(i32)(dt_f * (float)n * 4294967296.0f);
    *plfo = lfo_value(v, c->plfo_wave, 0, enaga_unipolar(v->plfo.phase),
                      (u8)(v->plfo.phase < old_p));
    *alfo = lfo_value(v, c->alfo_wave, 1, enaga_unipolar(v->alfo.phase),
                      (u8)(v->alfo.phase < old_a));
    *flfo = lfo_value(v, c->flfo_wave, 2, enaga_unipolar(v->flfo.phase),
                      (u8)(v->flfo.phase < old_f));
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
        float va_dt, va_inv_dt, va_level, va_width;
        float fm_index, fm_level, nz_level;
        float plfo_v, alfo_v, flfo_v;
        float feg_level, meg_level, cut_hz, q;
        float g, k, a1;
        float master, vel_scale;
        u32 combine = c->mix_combine;
        if (m > 1024u) {
            m = 1024u;
        }
        /* Where the release starts inside this sub-block, if anywhere. */
        if (release_frame != 0xFFFFFFFFu) {
            u32 f0 = (ms_render.frame_in_file >> ms_dshift) + done;
            u32 rf = release_frame >> ms_dshift;
            if (rf >= f0 && rf < f0 + m) {
                rel_at = rf - f0;
            }
        }
        /* Glide: advance the pitch toward the target note. */
        if (v->glide_pos < 1.0f && c->va_glide > 0u) {
            float glide_ms = knob_ms(c->va_glide, 2000.0f);
            float step = (float)m * enaga_reciprocal(glide_ms * ms_khz);
            v->glide_pos += step;
            if (v->glide_pos > 1.0f) {
                v->glide_pos = 1.0f;
            }
            {
                float semi = v->glide_from
                           + (v->glide_pos * ((float)v->note - v->glide_from));
                float freq = 440.0f * enaga_semitones(semi - 69.0f);
                v->dt_va = freq * ms_inv_rate;
                v->inv_dt_va = enaga_reciprocal(v->dt_va);
                v->dt_fm = v->dt_va * fm_oct_ratio(c->fm_oct);
                v->dp_va = phase_inc(v->dt_va);
                v->dp_fm = phase_inc(v->dt_fm);
            }
        }
        /* LFOs at control rate (once per sub-block). */
        lfo_step(v, c, m, &plfo_v, &alfo_v, &flfo_v);
        /* FEG / MEG are read as scalars. FOLD also feeds the MEG curve
         * into the carrier (through sub_nz), so it still needs the buffer. */
        feg_level = env_split_advance(&v->feg, &v->feg_s, m, rel_at);
        if (combine == MS_COMBINE_FOLD) {
            render_env_split(&v->meg, &v->meg_s, sub_nz, m, rel_at);
            meg_level = v->meg.level;
        } else {
            meg_level = env_split_advance(&v->meg, &v->meg_s, m, rel_at);
        }
        /* PLFO pitch offset (semitones, +/-12). */
        {
            float semi = plfo_v * knob01(c->plfo_depth) * 12.0f;
            float ratio = enaga_semitones(semi);
            va_dt = v->dt_va * ratio;
            va_inv_dt = enaga_reciprocal(va_dt);
        }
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
        if (combine != MS_COMBINE_WARP) {
            /* SYNC 0-127 blends the free stack into the synced oscillator. */
            float synced = combine == MS_COMBINE_SYNC ? 1.0f : knob01(c->va_sync);

            if (synced > 0.0f) {
                enaga_oscillator_sync_add(&v->sync_osc, &v->sync_carry,
                                          &v->fm_car, v->dt_mod,
                                          enaga_reciprocal(v->dt_mod),
                                          sub_va, (int)m, (int)c->va_wave,
                                          va_dt, va_inv_dt, va_level * synced,
                                          va_width);
            }
            if (synced < 1.0f) {
                float stack_level = va_level * (1.0f - synced)
                                  * enaga_reciprocal((float)stack_count);

                for (i = 0; i < stack_count; i++) {
                    /* Per-voice detune in semitones: the knob's +/-50
                     * cents spread across the stack. */
                    float semi_off = ((float)i - (float)(stack_count - 1u) * 0.5f)
                                   * detune_semi(c->va_detune) * 0.5f;
                    float dt_i = va_dt * enaga_semitones(semi_off);
                    enaga_oscillator_add(&v->va_osc[i], sub_va, (int)m,
                                         (int)c->va_wave, dt_i,
                                         enaga_reciprocal(dt_i),
                                         stack_level,
                                         va_width);
                }
            }
        }
        /* --- FM (per-sample, V1's loop, generalised) --- */
        fm_index = knob01(c->fm_index) * 8.0f;
        fm_level = knob01(c->fm_level);
        {
            float mod_lvl = knob01(c->fm_modlvl);
            float fdbk = knob01(c->fm_fdbk) * 0.9f;
            u32 dp_m = v->dp_mod;
            u32 dp_c = c->fm_detune == 64u ? v->dp_fm
                     : phase_inc(v->dt_fm * enaga_semitones(detune_semi(c->fm_detune)));
            /* Carrier deviation in turns per unit of modulator. */
            float fm_dev = fm_index * v->dt_fm;

            /* FOLD: VA + noise modulate the carrier frequency. */
            float fold_dev = combine == MS_COMBINE_FOLD ? knob01(c->mix_camt) * v->dt_fm : 0.0f;
            u32 square = c->fm_wave == 1u; /* modulator: sine, or its sign */

            for (i = 0; i < m; i++) {
                float mod_s = enaga_sin_turns(enaga_unipolar(v->fm_mod.phase));
                float turns;

                if (square) {
                    mod_s = mod_s >= 0.0f ? 1.0f : -1.0f;
                }
                turns = (mod_s * mod_lvl + v->fm_prev * fdbk) * fm_dev;
                if (fold_dev != 0.0f) {
                    turns += (sub_va[i] + sub_nz[i]) * fold_dev;
                }
                v->fm_mod.phase += dp_m;
                v->fm_car.phase += dp_c + phase_inc(turns);
                v->fm_prev = enaga_sin_turns(enaga_unipolar(v->fm_car.phase));
                sub_fm[i] = v->fm_prev * fm_level;
            }
        }
        /* --- NOISE --- */
        nz_level = knob01(c->nz_level);
        enaga_noise_add(&v->noise_state, sub_nz, (int)m, nz_level);
        {
            float a = enaga_one_pole_coefficient(cutoff_hz(c->nz_lpcut), ms_rate_f);
            enaga_one_pole_process(&v->nz_lp, a, sub_nz, sub_nz, (int)m);
            if (c->nz_type == 1u) {
                enaga_one_pole_process(&v->nz_lp, a * 0.5f, sub_nz, sub_nz, (int)m);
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
            enaga_clear(sub_work, (int)m);
            switch (combine) {
            case MS_COMBINE_SUM:
                enaga_mix(sub_work, sub_va, (int)m, lva);
                enaga_mix(sub_work, sub_fm, (int)m, lfm);
                enaga_mix(sub_work, sub_nz, (int)m, lnz);
                break;
            case MS_COMBINE_RING:
                enaga_mix_product(sub_work, sub_va, sub_fm, (int)m, lva * lfm * 2.0f);
                enaga_mix(sub_work, sub_nz, (int)m, lnz);
                break;
            case MS_COMBINE_FOLD:
            case MS_COMBINE_SYNC:
            case MS_COMBINE_WARP:
                /* Sources are already combined by the generation loops. */
                enaga_mix(sub_work, sub_va, (int)m, lva);
                enaga_mix(sub_work, sub_fm, (int)m, lfm);
                enaga_mix(sub_work, sub_nz, (int)m, lnz);
                break;
            case MS_COMBINE_AMIX:
                for (i = 0; i < m; i++) {
                    float a = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    sub_work[i] = sub_va[i] * lva * (0.5f + 0.5f * a * amt)
                                  + sub_fm[i] * lfm * 0.5f + sub_nz[i] * lnz;
                }
                break;
            case MS_COMBINE_XOR:
                for (i = 0; i < m; i++) {
                    float av = sub_va[i] < 0.0f ? -sub_va[i] : sub_va[i];
                    float af = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    float s = ((sub_va[i] >= 0.0f) == (sub_fm[i] >= 0.0f)) ? 1.0f : -1.0f;
                    sub_work[i] = s * (av * lva + af * lfm) * 0.5f + sub_nz[i] * lnz;
                }
                break;
            case MS_COMBINE_GATE:
                for (i = 0; i < m; i++) {
                    float af = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    float gated = af > amt * lva ? 0.0f : sub_va[i];
                    sub_work[i] = gated * lva + sub_fm[i] * lfm + sub_nz[i] * lnz;
                }
                break;
            case MS_COMBINE_FLIP:
                for (i = 0; i < m; i++) {
                    float af = sub_fm[i] < 0.0f ? -sub_fm[i] : sub_fm[i];
                    float va = af > amt * lva ? -sub_va[i] : sub_va[i];
                    sub_work[i] = va * lva + sub_fm[i] * lfm + sub_nz[i] * lnz;
                }
                break;
            default:
                enaga_mix(sub_work, sub_va, (int)m, lva);
                enaga_mix(sub_work, sub_fm, (int)m, lfm);
                enaga_mix(sub_work, sub_nz, (int)m, lnz);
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
            cut_hz = cutoff_hz(c->flt_cut) * enaga_semitones(total_semi);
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
                                  sub_work, sub_work, (int)m);
                break;
            case MS_FILT_LP24:
                enaga_svf_cascade(&v->svf1, &v->svf_c, &v->svf2, &v->svf_c,
                                  ENAGA_SVF_LOW, sub_work, sub_work, (int)m);
                break;
            case MS_FILT_BP12:
                enaga_svf_process(&v->svf1, &v->svf_c, ENAGA_SVF_BAND,
                                  sub_work, sub_work, (int)m);
                break;
            case MS_FILT_BP24:
                enaga_svf_cascade(&v->svf1, &v->svf_c, &v->svf2, &v->svf_c,
                                  ENAGA_SVF_BAND, sub_work, sub_work, (int)m);
                break;
            case MS_FILT_HP12:
                enaga_svf_process(&v->svf1, &v->svf_c, ENAGA_SVF_HIGH,
                                  sub_work, sub_work, (int)m);
                break;
            case MS_FILT_HP24:
                enaga_svf_cascade(&v->svf1, &v->svf_c, &v->svf2, &v->svf_c,
                                  ENAGA_SVF_HIGH, sub_work, sub_work, (int)m);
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
                enaga_biquad_process(&v->bq, &v->bq_c, sub_work, sub_work, (int)m);
                break;
            }
        }
        /* --- DRIVE + DYNAMICS --- */
        if (c->mix_drive > 0u) {
            enaga_tanh_buffer(sub_work, (int)m, 1.0f + knob01(c->mix_drive) * 3.0f);
        }
        if (c->mix_crush > 0u) {
            /* CRSH: 12 bits at 1 down to 2 bits at 127. */
            float steps = enaga_exp2(11.0f - (float)(c->mix_crush - 1u) * (10.0f / 126.0f));
            float step = enaga_reciprocal(steps);

            for (i = 0; i < m; i++) {
                sub_work[i] = (float)enaga_floor_int(sub_work[i] * steps + 0.5f) * step;
            }
        }
        compress(&v->comp, sub_work, m);
        if (dc_rate != ms_rate_f) {
            dc_rate = ms_rate_f;
            dc_coef = enaga_dc_blocker_coefficient(10.0f, ms_rate_f);
        }
        enaga_dc_blocker_process(&v->dc, dc_coef,
                                 sub_work, sub_work, (int)m);
        /* --- SUB sine (post-filter, follows the note one octave down) --- */
        if (c->va_sub != 0u) {
            float sub_freq = note_freq(v->note) * 0.5f;
            float sub_level = knob01(c->va_sub) * 0.8f;
            u32 sub_dp = (u32)(i32)(sub_freq * ms_inv_rate * 4294967296.0f);
            for (i = 0; i < m; i++) {
                v->sub_phase += sub_dp;
                sub_work[i] += enaga_sin_turns(enaga_unipolar(v->sub_phase))
                               * sub_level;
            }
        }
        /* --- AEG (rendered here, at the end: sub_va is free now that the
         * VA render has consumed it) + master + velocity --- */
        render_env_split(&v->aeg, &v->aeg_s, sub_va, m, rel_at);
        env_curve(sub_va, m, c->aeg_depth);
        {
            float depth = knob01(c->alfo_depth);
            float gain = 1.0f + alfo_v * depth;
            if (gain < 0.0f) {
                gain = 0.0f;
            }
            enaga_scale(sub_va, (int)m, gain);
        }
        enaga_multiply(sub_work, sub_va, (int)m);
        master = knob01(c->mix_master);
        /* Velocity: 1 when VEL is 0, vel/127 when VEL is 127. */
        vel_scale = (1.0f - knob01(c->env_vel)) + knob01(c->env_vel) * knob01(v->vel);
        enaga_scale(sub_work, (int)m, master * vel_scale);
        /* Copy out when the destination is not the work buffer itself. */
        if (out != sub_work) {
            for (i = 0; i < m; i++) {
                out[done + i] = sub_work[i];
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
    while (ms_ring.active && blocks < MS_RING_MAX_BLOCKS &&
           ms_ring.write - ms_ring.read < MS_RING_TARGET) {
        if (ms_vec_idle()) {
            ms_ring.active = 0;
            return;
        }
        ms_vec_render(1024u);
        w = ms_ring.write % MS_RING_FRAMES;
        for (i = 0; i < 1024u; i++) {
            aud_ring[w] = sub_work[i];
            if (++w == MS_RING_FRAMES) {
                w = 0;
            }
        }
        ms_ring.write += 1024u;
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

/* --- render to WAV (chunked, V1's state machine generalised) --- */

static void *wav_fil = 0;

static u32 write_all(const void *buf, u32 nbytes)
{
    u32 r;
    ms_render.wr_count = nbytes;
    r = FILE_WRITE(ms_render.fil, buf, &ms_render.wr_count);
    if (r != 0u) {
        return r;
    }
    if (ms_render.wr_count != nbytes) {
        return 0xFFFFu; /* short write */
    }
    return 0u;
}

static void wav_close(void)
{
    if (wav_fil != 0) {
        (void)FILE_CLOSE(wav_fil);
        wav_fil = 0;
    }
}

static void render_fail(u32 err)
{
    ms_render.err = err;
    wav_close();
    if (ms_render.fil != 0) {
        (void)FILE_SYNC(ms_render.fil);
        (void)FILE_CLOSE(ms_render.fil);
        ms_render.fil = 0;
    }
    ms_render.state = MS_R_ERROR;
    set_text_status("RENDER ERR");
}

void ms_render_init(void)
{
    u32 i;
    ms_render.magic = MS_MAGIC;
    ms_render.state = MS_R_IDLE;
    ms_render.frames_total = 0;
    ms_render.frame_in_file = 0;
    ms_render.block_idx = 0;
    ms_render.blocks_total = 0;
    ms_render.fil = 0;
    ms_render.err = 0;
    ms_render.wr_count = 0;
    ms_render.overwrite_ask = 0;
    ms_render.name_cursor = 0;
    for (i = 0; i < 8u; i++) {
        ms_render.name_base[i] = 0;
    }
    ms_render.filename[0] = 0;
    ms_render.path[0] = 0;
    ms_render.status[0] = 0;
    ms_render.kit = 0;
    ms_render.kit_pad = 0;
    release_frame = 0xFFFFFFFFu;
}

static void rebuild_path(void)
{
    const char *dir = "SmplTrek/Pool/Audio/";
    u32 i = 0, j = 0;
    while (dir[i] != 0 && j + 1u < sizeof ms_render.path) {
        ms_render.path[j++] = dir[i++];
    }
    i = 0;
    while (ms_render.filename[i] != 0 && j + 1u < sizeof ms_render.path) {
        ms_render.path[j++] = ms_render.filename[i++];
    }
    ms_render.path[j] = 0;
}

static void rebuild_filename_from_base(void)
{
    u32 i = 0;
    while (i < 8u && ms_render.name_base[i] != 0) {
        ms_render.filename[i] = (char)ms_render.name_base[i];
        i++;
    }
    ms_render.filename[i] = '.';
    ms_render.filename[i + 1] = 'w';
    ms_render.filename[i + 2] = 'a';
    ms_render.filename[i + 3] = 'v';
    ms_render.filename[i + 4] = 0;
    rebuild_path();
}

/* 4 letters A-Z from an FNV-1a hash of the whole patch. */
void ms_param_hash4(char *out4)
{
    const u8 *b = (const u8 *)&ms_cfg;
    u32 h = 2166136261u;
    u32 i;
    for (i = 0; i < sizeof(ms_cfg); i++) {
        h = (h ^ b[i]) * 16777619u;
    }
    for (i = 0; i < 4u; i++) {
        out4[i] = (char)('A' + (h % 26u));
        h /= 26u;
    }
}

void ms_name_set(const char *s)
{
    u32 i = 0;
    while (i < 8u && s[i] != 0) {
        ms_render.name_base[i] = (u8)s[i];
        i++;
    }
    while (i < 8u) {
        ms_render.name_base[i] = (u8)'_';
        i++;
    }
    ms_render.name_base[8] = 0;
    ms_render.name_cursor = 0;
}

static void set_name_base_from_default(u8 note)
{
    char n[9];
    (void)note;
    n[0] = 'C'; n[1] = 'H'; n[2] = 'S'; n[3] = '-';
    ms_param_hash4(n + 4);
    n[8] = 0;
    ms_name_set(n);
}

static u32 render_frames(void)
{
    u32 secs = ms_cfg.rnd_secs;

    return (secs < MS_SECS_MIN ? MS_SECS_MIN : secs) * MS_RATE;
}

/* Replace a file. Opening it first means a card that will not open files
 * keeps the old one (there is no rename to do better with). */
static void *open_fresh(const char *path)
{
    void *f = FILE_OPEN(path, MODE_APPEND_WRITE);

    if (f == 0 || FILE_CLOSE(f) != 0u) {
        return 0;
    }
    (void)FILE_UNLINK(path);
    return FILE_OPEN(path, MODE_APPEND_WRITE);
}

static u32 open_render_file(void)
{
    u32 r;
    float rel_ms;
    u32 rel_frames;
    ms_vec_begin(ms_cfg.rnd_pitch, 127, ms_cfg.rnd_name, 0);
    rel_ms = knob_ms(ms_cfg.aeg_r, 4000.0f);
    rel_frames = (u32)(rel_ms * 48.0f);
    /* Keep the attack. A release longer than the file used to start at
     * frame 0, so the envelope never opened and the WAV was silence.
     * The release now starts no earlier than a quarter of the way in
     * (at least 10 ms), and runs to the end. */
    {
        u32 hold = ms_render.frames_total / 4u;
        if (hold < 480u) {
            hold = 480u;
        }
        if (hold > ms_render.frames_total) {
            hold = 0u;
        }
        if (rel_frames > ms_render.frames_total - hold) {
            rel_frames = ms_render.frames_total - hold;
        }
    }
    release_frame = ms_render.frames_total - rel_frames;
    ms_render.fil = open_fresh(ms_render.path);
    if (ms_render.fil == 0) {
        return 0xFFFEu;
    }
    ms_render.block_idx = 0;
    ms_render.frame_in_file = 0;
    r = write_all(wav_header, 44u);
    if (r != 0u) {
        return r;
    }
    return 0u;
}

static u32 patch_render_header(void)
{
    u32 r;
    u32 data_bytes = ms_render.frames_total * 4u;
    put_u32_le(ms_render.size_buf, data_bytes);
    r = FILE_LSEEK(ms_render.fil, 40u);
    if (r != 0u) {
        return r;
    }
    r = write_all(ms_render.size_buf, 4u);
    if (r != 0u) {
        return r;
    }
    put_u32_le(ms_render.size_buf, 36u + data_bytes);
    r = FILE_LSEEK(ms_render.fil, 4u);
    if (r != 0u) {
        return r;
    }
    r = write_all(ms_render.size_buf, 4u);
    if (r != 0u) {
        return r;
    }
    return FILE_SYNC(ms_render.fil);
}

/* Closes the file whether or not the header could be finished. */
static u32 finish_render_file(void)
{
    u32 r = patch_render_header();
    u32 c = FILE_CLOSE(ms_render.fil);

    return r != 0u ? r : c;
}

int ms_kit_shift; /* WAV kits: semitones from the sample's note to ROOT */

/* --- STK kit job: 15 pads, each the synth voice at kit_notes[p] --- */

/* --- WAV source: pad p = the file repitched by (note[p] - note[0]) semitones --- */

#define WAV_PAD_MAX (2u * MS_RATE) /* same 2 s cap as the synth pads */
#define WAV_FADE 240u              /* 5 ms fade when the cap cuts the sample */
#define WAV_WIN_BYTES 4096u        /* input window lives in sub_va */
#define WAV_SILENT 48u
#define WAV_SLICE_IN 48u           /* 1 ms fade in on a slice */

static u32 wav_win_at, wav_win_n;  /* frames held in the window */
static u32 wav_pos[3], wav_frac[3]; /* read position, frames 16.16; one per chord voice */
static u32 wav_step[3];             /* 16.16 */
static u32 wav_len;                /* output frames of the current pad */
static u32 wav_cut;                /* 1 = pad was truncated */

static float wav_semis(u32 p)
{
    if (ms_wav.on && ms_wav.slices) {
        return 0.0f; /* slices are never repitched */
    }
    return (float)((int)ms_render.kit_notes[p] - (int)ms_render.kit_notes[0] + ms_kit_shift);
}

static u32 kit_channels(void)
{
    return ms_wav.on && ms_wav.ch == 2u ? 2u : 1u;
}

static u32 kit_pad_frames(u32 p)
{
    u32 s = ms_cfg.rnd_secs;
    if (ms_wav.on && ms_wav.slices) {
        u32 n;
        if (p >= ms_wav.slices) {
            return WAV_SILENT; /* a pad with no slice */
        }
        n = ms_wav.cut[p + 1u] - ms_wav.cut[p];
        return n > WAV_PAD_MAX ? WAV_PAD_MAX : n;
    }
    if (ms_wav.on) {
        float st = wav_semis(p);
        float inv = st == 0.0f ? 1.0f : enaga_semitones(-st);
        u32 n = (u32)((float)(ms_wav.frames - 1u) * inv) + 1u;
        return n > WAV_PAD_MAX ? WAV_PAD_MAX : n;
    }
    if (s > 2u) {
        s = 2u; /* 2 s mono = 192 KB a pad, like the factory kits */
    }
    if (s < 1u) {
        s = 1u;
    }
    return s * MS_RATE;
}

static void wav_start_pad(u32 p)
{
    float st = wav_semis(p);
    float inv = st == 0.0f ? 1.0f : enaga_semitones(-st);
    u32 v;
    for (v = 0; v < kit_nv; v++) {
        float up = v ? (float)((int)kit_up[(v - 1u) * 15u + p] - (int)ms_render.kit_notes[0] + ms_kit_shift) : st;
        float ratio = up == 0.0f ? 1.0f : enaga_semitones(up);
        wav_step[v] = (u32)(ratio * 65536.0f + 0.5f);
        wav_pos[v] = 0;
        wav_frac[v] = 0;
    }
    wav_len = kit_pad_frames(p);
    wav_cut = (u32)((float)(ms_wav.frames - 1u) * inv) + 1u > WAV_PAD_MAX;
    if (ms_wav.slices) {
        wav_pos[0] = p < ms_wav.slices ? ms_wav.cut[p] : 0u;
        wav_cut = 0;
    }
}

/* Make frames [lo, hi] (clamped to the file) available in the window. */
static u32 wav_need(u32 lo, u32 hi)
{
    u32 ch = ms_wav.ch;
    u32 cap = WAV_WIN_BYTES >> ch; /* 2048 mono, 1024 stereo frames */
    u32 n, bytes, got, r;
    if (hi >= ms_wav.frames) {
        hi = ms_wav.frames - 1u;
    }
    if (lo >= wav_win_at && hi < wav_win_at + wav_win_n) {
        return 0u;
    }
    n = ms_wav.frames - lo;
    if (n > cap) {
        n = cap;
    }
    bytes = n * 2u * ch;
    r = FILE_LSEEK(wav_fil, ms_wav.data_off + lo * 2u * ch);
    if (r != 0u) {
        return r;
    }
    got = bytes;
    CACHE_WBINV((u32)sub_va, WAV_WIN_BYTES, 0x7fffu, 1);
    r = FILE_READ(wav_fil, sub_va, &got);
    CACHE_WBINV((u32)sub_va, WAV_WIN_BYTES, 0x7fffu, 1);
    if (r != 0u) {
        return r;
    }
    if (got != bytes) {
        return 0xFFFDu;
    }
    wav_win_at = lo;
    wav_win_n = n;
    return 0u;
}

/* n output frames (interleaved) into obuf. Catmull-Rom; exact copy at ratio 1. */
static u32 wav_render(u32 n)
{
    u32 ch = ms_wav.ch;
    const short *in = (const short *)(const void *)sub_va;
    u32 k, c, q;
    for (q = 0; q < kit_nv; q++) { /* chord voices are summed at half level */
    for (k = 0; k < n; k++) {
        u32 i = wav_pos[q];
        u32 lo = i ? i - 1u : 0u;
        u32 frame = ms_render.frame_in_file + k;
        float t = (float)wav_frac[q] * (1.0f / 65536.0f);
        float gain = 1.0f;
        /* upper voices run out of file before the pad ends */
        int live = i < ms_wav.frames;
        u32 need = i + 2u < ms_wav.frames ? i + 2u : ms_wav.frames - 1u;
        u32 off[4], j;
        /* refill only when the taps leave the window */
        if (live && (lo < wav_win_at || need >= wav_win_at + wav_win_n)) {
            u32 r = wav_need(lo, i + 2u);
            if (r != 0u) {
                return r;
            }
        }
        if (wav_cut && frame + WAV_FADE >= wav_len) {
            gain = (float)(wav_len - 1u - frame) * (1.0f / (float)WAV_FADE);
        }
        if (ms_wav.slices) { /* fade both ends so cuts do not click */
            u32 left = wav_len - 1u - frame;
            if (ms_render.kit_pad >= ms_wav.slices) {
                gain = 0.0f;
            } else if (left < WAV_FADE) {
                gain = (float)left * (1.0f / (float)WAV_FADE);
            }
            if (frame < WAV_SLICE_IN) {
                gain *= (float)frame * (1.0f / (float)WAV_SLICE_IN);
            }
        }
        for (j = 0; j < 4u; j++) { /* sample offsets of the taps; ~0 = past the end */
            u32 at = j == 0u ? lo : i + j - 1u;
            off[j] = live && at < ms_wav.frames ? (at - wav_win_at) * ch : 0xFFFFFFFFu;
        }
        if (kit_nv > 1u) {
            gain *= 0.5f;
        }
        for (c = 0; c < ch; c++) {
            float x[4], v;
            i32 s;
            for (j = 0; j < 4u; j++) {
                x[j] = off[j] != 0xFFFFFFFFu ? (float)in[off[j] + c] : 0.0f;
            }
            v = x[1] + 0.5f * t * (x[2] - x[0] +
                    t * (2.0f * x[0] - 5.0f * x[1] + 4.0f * x[2] - x[3] +
                    t * (3.0f * (x[1] - x[2]) + x[3] - x[0])));
            v *= gain;
            s = (i32)(v + (v >= 0.0f ? 0.5f : -0.5f));
            if (q) {
                s += (short)obuf[k * ch + c];
            }
            if (s < -32768) {
                s = -32768;
            } else if (s > 32767) {
                s = 32767;
            }
            obuf[k * ch + c] = (u16)(s & 0xFFFF);
        }
        wav_frac[q] += wav_step[q];
        wav_pos[q] += wav_frac[q] >> 16;
        wav_frac[q] &= 0xFFFFu;
    }
    }
    return 0u;
}

static void kit_set_release(u32 frames)
{
    float rel_ms = knob_ms(ms_cfg.aeg_r, 4000.0f);
    u32 rel = (u32)(rel_ms * 48.0f);
    u32 hold = frames / 4u;
    if (hold < 480u) {
        hold = 480u;
    }
    if (rel > frames - hold) {
        rel = frames - hold;
    }
    release_frame = frames - rel;
}

static void kit_voices_begin(u32 p)
{
    u32 k;
    for (k = kit_nv; k-- > 0u;) {
        vec_set = k;
        ms_vec_begin(k ? kit_up[(k - 1u) * 15u + p] : ms_render.kit_notes[p], 127,
                     ms_cfg.rnd_name, 0);
    }
}

/* n <= 1024 frames of the pad (one note, or a triad) -> sub_work. */
static void kit_voices_render(u32 n)
{
    float px = vec_phx, py = vec_phy;
    u32 i, k;
    if (kit_nv < 2u) {
        ms_vec_render(n);
        return;
    }
    for (i = 0; i < n; i++) {
        ch_mix[i] = 0.0f;
    }
    for (k = 0; k < 3u; k++) {
        vec_set = k;
        vec_phx = px; /* all three notes share one motion */
        vec_phy = py;
        ms_vec_render(n);
        for (i = 0; i < n; i++) {
            ch_mix[i] += sub_work[i] * 0.5f;
        }
    }
    vec_set = 0;
    for (i = 0; i < n; i++) {
        sub_work[i] = ch_mix[i];
    }
}

/* Start of pad p: the 118-byte header (and the 18-byte ISDT prefix for
 * p > 0) go out as one write, then the voice restarts at the pad's note. */
static u32 kit_start_pad(u32 p)
{
    u8 *b = (u8 *)obuf;
    u32 n = 0, i;
    u32 frames = kit_pad_frames(p);
    u32 ch = kit_channels();
    u32 data = frames * 2u * ch;
    u32 wavlen = 118u + data;
    if (p > 0u) {
        b[0] = 0; b[1] = 0;
        b[2] = 'I'; b[3] = 'S'; b[4] = 'D'; b[5] = 'T';
        put_u32_le(b + 6, wavlen + 18u);
        put_u32_le(b + 10, p);
        put_u32_le(b + 14, 1u);
        n = 18u;
    }
    for (i = 0; i < 118u; i++) {
        b[n + i] = kit_wav_hdr[i];
    }
    put_u32_le(b + n + 4, 110u + data);
    put_u32_le(b + n + 114, data);
    if (ch == 2u) {
        b[n + 22] = 2;                       /* channels */
        put_u32_le(b + n + 28, 192000u);     /* byte rate */
        b[n + 32] = 4;                       /* block align */
    }
    CACHE_WB(b, n + 118u, 0x7fffu, 1);
    if (ms_wav.on) {
        wav_start_pad(p);
    } else {
        kit_voices_begin(p);
        kit_set_release(frames);
    }
    ms_render.frame_in_file = 0;
    return write_all(b, n + 118u);
}

/* The .stk prelude: 32-byte header, KTDT (15 x 280-byte pad entries,
 * 12-byte footer, first ISDT header). 0x10A4 bytes, one write. */
static u32 kit_write_prelude(void)
{
    u8 *b = (u8 *)obuf;
    static const u8 magic[16] = {'V', 'D', 'K', '0', 0, 0, 0, 0,
                                 0, 0, 0, 0, 0x10, 0, 0, 0};
    static const char dir[] = "SmplTrek/Pool/Audio/Drum/";
    u32 i, p, j, frames = kit_pad_frames(0);
    for (i = 0; i < 0x10A4u; i++) {
        b[i] = 0;
    }
    for (i = 0; i < 16u; i++) {
        b[i] = magic[i];
    }
    b[16] = 'K'; b[17] = 'T'; b[18] = 'D'; b[19] = 'T';
    put_u32_le(b + 20, 0x1084u);
    {   /* bytes 4-7 = whole file size; stock plays nothing if it is short */
        u32 total = 0x10A4u + 14u * 18u + 2u;
        for (p = 0; p < 15u; p++) {
            total += 118u + kit_pad_frames(p) * 2u * kit_channels();
        }
        put_u32_le(b + 4, total);
    }
    put_u32_le(b + 28, 1u);
    for (p = 0; p < 15u; p++) {
        u8 *e = b + 0x20u + p * 280u;
        u32 k = 0;
        for (i = 0; dir[i] != 0; i++) {
            e[k++] = (u8)dir[i];
        }
        for (j = 0; j < 8u && ms_render.name_base[j] != 0; j++) {
            e[k++] = ms_render.name_base[j];
        }
        e[k++] = '/'; e[k++] = 'p'; e[k++] = 'a'; e[k++] = 'd';
        e[k++] = (u8)('0' + (p >= 10u ? 1u : 0u));
        e[k++] = (u8)('0' + (p >= 10u ? p - 10u : p));
        e[k++] = '.'; e[k++] = 'w'; e[k++] = 'a'; e[k++] = 'v';
        e[256] = (u8)(ms_render.kit_notes[p] & 0x7Fu); /* pad note, like BASS_CMaj3 (hw: 100 here showed 0 notes) */
        e[259] = 0x7F;
        e[273] = ms_kit_choke;
        {   /* colour: root note pink, other octaves alternate blue/green;
             * slices are not notes, so one colour */
            u32 d = (u32)ms_render.kit_notes[p] - (u32)ms_render.kit_notes[0];
            e[274] = ms_wav.on && ms_wav.slices ? 2u
                   : (d % 12u == 0u) ? 22u : ((d / 12u) & 1u) ? 6u : 2u;
        }
    }
    b[0x20u + 4200u + 8u] = 0x64;
    {
        u8 *t = b + 0x20u + 4212u;
        t[0] = 'I'; t[1] = 'S'; t[2] = 'D'; t[3] = 'T';
        put_u32_le(t + 4, 118u + frames * 2u * kit_channels() + 18u);
        put_u32_le(t + 8, 0u);
        put_u32_le(t + 12, 1u);
    }
    CACHE_WB(b, 0x10A4u, 0x7fffu, 1);
    return write_all(b, 0x10A4u);
}

static u32 kit_open(void)
{
    u32 r;
    if (ms_wav.on) { /* open the source before touching the old kit */
        wav_close();
        wav_fil = FILE_OPEN(ms_wav.path, MODE_READ);
        if (wav_fil == 0) {
            return 0xFFFDu;
        }
    }
    ms_render.fil = open_fresh(ms_render.path);
    if (ms_render.fil == 0) {
        return 0xFFFEu;
    }
    r = kit_write_prelude();
    if (r != 0u) {
        return r;
    }
    ms_render.kit_pad = 0;
    ms_render.block_idx = 0;
    ms_render.blocks_total = 15u;
    return kit_start_pad(0);
}

static void kit_set_path(void)
{
    static const char dir[] = "SmplTrek/Pool/Kit/";
    u32 i = 0, j = 0;
    while (dir[i] != 0) {
        ms_render.path[j++] = dir[i++];
    }
    for (i = 0; i < 8u && ms_render.name_base[i] != 0; i++) {
        ms_render.path[j++] = (char)ms_render.name_base[i];
    }
    ms_render.path[j++] = '.'; ms_render.path[j++] = 's'; /* lowercase: hw ignores .STK */
    ms_render.path[j++] = 't'; ms_render.path[j++] = 'k';
    ms_render.path[j] = 0;
}

void ms_kit_begin(const u8 *notes, u32 nv)
{
    u32 i;
    kit_nv = (u8)(nv == 3u && !(ms_wav.on && ms_wav.slices) ? 3u : 1u);
    for (i = 0; i < 30u; i++) {
        kit_up[i] = kit_nv == 3u ? notes[15u + i] : 0;
    }
    for (i = 0; i < 15u; i++) {
        ms_render.kit_notes[i] = notes[i];
    }
    for (i = 0; i < 3u; i++) {
        (void)FILE_MKDIR(kit_dirs_k[i]);
    }
    ms_render.kit = 1;
    kit_set_path();
    ms_render.state = MS_R_OVERWRITE_ASK;
    if (file_exists_fn && !file_exists_fn(ms_render.path)) {
        if (kit_open() != 0u) {
            render_fail(0xFFFEu);
            return;
        }
        ms_render.state = MS_R_RENDERING;
        set_text_status("KIT 01/15");
        return;
    }
    ms_render.overwrite_ask = 1;
    set_text_status("OVERWRITE?");
}

static void kit_status(void)
{
    char *s = ms_render.status;
    u32 p = (u32)ms_render.kit_pad + 1u;
    s[0] = 'K'; s[1] = 'I'; s[2] = 'T'; s[3] = ' ';
    s[4] = (char)('0' + (p >= 10u ? 1u : 0u));
    s[5] = (char)('0' + (p >= 10u ? p - 10u : p));
    s[6] = '/'; s[7] = '1'; s[8] = '5'; s[9] = 0;
}

/* One draw visit: up to 8192 mono frames, 2048 a file_write. */
static u32 kit_step(void)
{
    u32 budget = ms_wav.on ? 4096u : 8192u;
    wav_win_n = 0; /* sub_va may have been used since the last visit */
    while (budget > 0u && ms_render.state == MS_R_RENDERING) {
        u32 frames = kit_pad_frames(ms_render.kit_pad);
        u32 ch = kit_channels();
        u32 left = frames - ms_render.frame_in_file;
        u32 n = left < 2048u ? left : 2048u;
        u32 done = 0;
        u32 r;
        if (ms_wav.on) {
            r = wav_render(n);
            if (r != 0u) {
                render_fail(r);
                return ms_render.state;
            }
            done = n;
            ms_render.frame_in_file += n;
        }
        while (done < n) {
            u32 m = n - done;
            u32 i;
            if (m > 1024u) {
                m = 1024u;
            }
            kit_voices_render(m);
            for (i = 0; i < m; i++) {
                i32 s;
                float v = sub_work[i];
                if (v < -1.0f) {
                    v = -1.0f;
                } else if (v > 1.0f) {
                    v = 1.0f;
                }
                s = (i32)(v * 32767.0f + (v >= 0.0f ? 0.5f : -0.5f));
                obuf[done + i] = (u16)(s & 0xFFFF);
            }
            done += m;
            ms_render.frame_in_file += m;
        }
        CACHE_WB(obuf, n * 2u * ch, 0x7fffu, 1);
        r = write_all(obuf, n * 2u * ch);
        if (r != 0u) {
            render_fail(r);
            return ms_render.state;
        }
        budget = budget > n ? budget - n : 0u;
        if (ms_render.frame_in_file >= frames) {
            ms_render.kit_pad++;
            ms_render.block_idx = ms_render.kit_pad;
            if (ms_render.kit_pad >= 15u) {
                static const u8 trailer[2] = {0, 0};
                r = write_all(trailer, 2u);
                if (r == 0u) {
                    r = FILE_SYNC(ms_render.fil);
                }
                {
                    u32 cl = FILE_CLOSE(ms_render.fil);

                    r = r != 0u ? r : cl;
                }
                ms_render.fil = 0;
                wav_close();
                release_frame = 0xFFFFFFFFu;
                if (r != 0u) {
                    render_fail(r);
                    return ms_render.state;
                }
                ms_render.kit = 0;
                ms_render.state = MS_R_DONE;
                set_text_status("KIT DONE");
                return ms_render.state;
            }
            r = kit_start_pad(ms_render.kit_pad);
            if (r != 0u) {
                render_fail(r);
                return ms_render.state;
            }
        }
    }
    kit_status();
    return ms_render.state;
}

void ms_render_begin(const ms_config_t *c)
{
    u32 i;
    u32 exists;
    (void)c;
    if (ms_render.state == MS_R_RENDERING) {
        return; /* one render at a time */
    }
    ms_render.kit = 0;
    for (i = 0; i < 3u; i++) {
        (void)FILE_MKDIR(pool_dirs[i]); /* ignore: may already exist */
    }
    rebuild_filename_from_base();
    /* Never silently overwrite: check first, ask if it exists. The
     * default (no check plugged in) assumes it exists, so the popup
     * always shows until D-exp-1 pins the real primitive. */
    exists = file_exists_fn ? file_exists_fn(ms_render.path) : 1u;
    if (exists) {
        ms_render.state = MS_R_OVERWRITE_ASK;
        ms_render.overwrite_ask = 1;
        set_text_status("OVERWRITE?");
        return;
    }
    ms_render.frames_total = render_frames();
    ms_render.blocks_total = (ms_render.frames_total + 4095u) / 4096u;
    if (open_render_file() != 0u) {
        render_fail(0xFFFEu);
        return;
    }
    ms_render.state = MS_R_RENDERING;
    set_progress_status();
}

void ms_overwrite_confirm(void)
{
    u32 r;
    if (ms_render.state != MS_R_OVERWRITE_ASK) {
        return;
    }
    ms_render.overwrite_ask = 0;
    if (ms_render.kit) {
        r = kit_open();
        if (r != 0u) {
            render_fail(r);
            return;
        }
        ms_render.state = MS_R_RENDERING;
        kit_status();
        return;
    }
    ms_render.frames_total = render_frames();
    ms_render.blocks_total = (ms_render.frames_total + 4095u) / 4096u;
    r = open_render_file(); /* unlinks first, then opens */
    if (r != 0u) {
        render_fail(r);
        return;
    }
    ms_render.state = MS_R_RENDERING;
    set_progress_status();
}

void ms_overwrite_cancel(void)
{
    if (ms_render.state != MS_R_OVERWRITE_ASK) {
        return;
    }
    if (ms_render.fil != 0) {
        (void)FILE_CLOSE(ms_render.fil);
        ms_render.fil = 0;
    }
    wav_close();
    ms_render.overwrite_ask = 0;
    ms_render.kit = 0;
    ms_render.state = MS_R_IDLE; /* back to the filename pane */
    set_text_status("RENDER ARMED");
}

void ms_render_abort(void)
{
    if (ms_render.fil != 0) {
        (void)FILE_SYNC(ms_render.fil);
        (void)FILE_CLOSE(ms_render.fil);
        ms_render.fil = 0;
    }
    wav_close();
    ms_render.kit = 0;
    ms_render.state = MS_R_IDLE;
    release_frame = 0xFFFFFFFFu;
    set_text_status("RENDER ARMED");
}

/* One draw visit's work: up to MS_BLOCKS_PER_VISIT blocks of 4096 frames.
 * The voice renders in 1024-frame sub-blocks; every 2048 frames
 * (two sub-blocks, 16 KiB) is one file_write — four writes per visit,
 * the same 32 KiB per visit V1 wrote. */
u32 ms_render_step(void)
{
    u32 b;
    if (ms_render.state != MS_R_RENDERING) {
        return ms_render.state;
    }
    if (ms_render.kit) {
        return kit_step();
    }
    /* Do not Cache_wbInv the staging buffer before the write. That
     * dropped the samples and the file came back all zeros. file_write
     * copies from the CPU's view of the buffer, which already has them. */
    ms_dbg_phase = 2;
    for (b = 0; b < MS_BLOCKS_PER_VISIT; b++) {
        u32 remaining = ms_render.frames_total - ms_render.frame_in_file;
        u32 n = remaining < 4096u ? remaining : 4096u;
        u32 sub = 0;
        u32 chunk_frames = 0; /* frames staged in obuf since the last write */
        u32 r;
        if (n == 0u) {
            break;
        }
        while (sub < n) {
            u32 m = n - sub;
            u32 i;
            if (m > 1024u) {
                m = 1024u;
            }
            ms_dbg_phase = 3;
            ms_vec_render(m);
            ms_dbg_phase = 4;
            /* sub_work (float mono) -> obuf (stereo int16) at the
             * current chunk offset (chunk_frames * 2 u16 per frame). */
            for (i = 0; i < m; i++) {
                i32 s;
                float v = sub_work[i];
                if (v < -1.0f) {
                    v = -1.0f;
                } else if (v > 1.0f) {
                    v = 1.0f;
                }
                s = (i32)(v * 32767.0f + (v >= 0.0f ? 0.5f : -0.5f));
                obuf[chunk_frames * 2u + i * 2u] = (u16)(s & 0xFFFF);
                obuf[chunk_frames * 2u + i * 2u + 1u] = (u16)(s & 0xFFFF);
            }
            sub += m;
            ms_render.frame_in_file += m;
            chunk_frames += m;
            if (chunk_frames == 2048u || sub >= n) {
                if (ms_obuf_probe == 0u) {
                    ms_obuf_probe = (u32)obuf[0] | ((u32)obuf[1] << 16);
                    if (ms_obuf_probe == 0u) {
                        ms_obuf_probe = 0x80000000u;
                    }
                }
                /* file_write DMAs from RAM. Write the staging buffer back
                 * first (0xC16ACA20, the writeback the SD driver uses
                 * before a write). wbInv here discarded the samples. */
                ms_dbg_phase = 5;
                CACHE_WB(obuf, chunk_frames * 4u, 0x7fffu, 1);
                ms_dbg_phase = 6;
                r = write_all(obuf, chunk_frames * 4u);
                ms_dbg_phase = 7;
                if (r != 0u) {
                    render_fail(r);
                    return ms_render.state;
                }
                chunk_frames = 0;
            }
            if (ms_render.frame_in_file >= ms_render.frames_total) {
                break;
            }
        }
        ms_render.block_idx++;
        if (ms_render.frame_in_file >= ms_render.frames_total) {
            r = finish_render_file();
            ms_render.fil = 0;
            release_frame = 0xFFFFFFFFu;
            if (r != 0u) {
                render_fail(r);
                return ms_render.state;
            }
            ms_render.state = MS_R_DONE;
            set_text_status("RENDER DONE");
            return ms_render.state;
        }
    }
    set_progress_status();
    return ms_render.state;
}

/* --- filename pane --- */

void ms_name_cursor_left(void)
{
    if (ms_render.name_cursor > 0u) {
        ms_render.name_cursor--;
    }
}

void ms_name_cursor_right(void)
{
    if (ms_render.name_cursor < 7u) {
        ms_render.name_cursor++;
    }
}

static void name_char_step(i32 dir)
{
    u8 cur = ms_render.name_base[ms_render.name_cursor];
    u32 idx = 0;
    u32 k;
    for (k = 0; k < NAME_CHAR_COUNT; k++) {
        if (name_chars[k] == (char)cur) {
            idx = k;
            break;
        }
    }
    idx = (u32)((i32)idx + dir);
    if ((i32)idx < 0) {
        idx = NAME_CHAR_COUNT - 1u;
    } else if (idx >= NAME_CHAR_COUNT) {
        idx = 0;
    }
    ms_render.name_base[ms_render.name_cursor] = (u8)name_chars[idx];
}

void ms_name_char_up(void) { name_char_step(1); }
void ms_name_char_down(void) { name_char_step(-1); }

void ms_set_file_exists_fn(ms_file_exists_fn fn)
{
    file_exists_fn = fn;
}

/* The launcher calls this once on entry to the synth window: defaults
 * for a fresh boot, filename from the current pitch. */
void ms_render_arm_defaults(void)
{
    set_name_base_from_default(ms_cfg.rnd_pitch);
    rebuild_filename_from_base();
    set_text_status("RENDER ARMED");
}
