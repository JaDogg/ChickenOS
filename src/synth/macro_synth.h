/* Macro synth engine — VA + FM + noise, one voice (SmplTrek 3.2.174).
 *
 * Freestanding C, no libc, no division, no heap, no BSS reliance — the
 * same rules as the other Enaga builds (Enaga flag recipe +
 * -fno-zero-initialized-in-bss). This is a LIBRARY module: it defines no
 * _start, no entry shim and no hooks. The EXTRA launcher's payload calls
 * into it (draw the synth pages, pad note on/off, render begin/step).
 *
 * DSP is the vendored Enaga C library (src/vendor/enaga/):
 *   enaga_oscillator_add / _sync_add — VA PolyBLEP oscillators
 *   enaga_sin_turns / enaga_semitones / enaga_reciprocal — FM + pitch
 *   enaga_noise_add / enaga_xorshift — white noise
 *   enaga_svf_* / enaga_biquad_* — filter (SVF 12/24 dB, RBJ biquad)
 *   enaga_envelope_* — the three ADSRs (one-pole)
 *   enaga_mix / enaga_mix_product / enaga_tanh_buffer — combine + drive
 *   enaga_compressor_* — dynamics, fixed at the init defaults: -12 dB,
 *     4:1, 5 ms attack, 100 ms release, 6 dB knee, no makeup
 * Float to int16 conversion is done here; vendor sample.c is not built.
 *
 * The config is one flat 0-127 parameter space (the Woovebox unified-
 * parameter idea, our own flavour): every parameter is a u8 in
 * ms_config_t, and ms_param_ptrs[] points at each one so the corner blend and
 * MUTATE can walk the whole voice without knowing the field names.
 */

#ifndef MACRO_SYNTH_H
#define MACRO_SYNTH_H

#include <stdint.h>

#include <enaga/dsp.h>

#include "chip_dsp.h"

#include "core/types.h"
#include "core/stock.h"

/* --- constants --- */
#define MS_RATE 48000u
#define MS_BLOCK_FRAMES 4096u
/* The voice is synthesised in sub-blocks this long: the size of the sub_*
 * scratch buffers, which caps their RAM use however long a block is. */
#define MS_SUB_FRAMES 1024u
#define MS_BLOCKS_PER_VISIT 2u /* 8192 frames per draw visit, as V1 */
#define MS_SECS_MIN 0u
#define MS_SECS_MAX 127u
#define MS_SECS_DEFAULT 2u
#define MS_LEN_MS_STEP 10u /* rnd_ms counts 10 ms */
#define MS_LEN_MS_MAX 99u
#define MS_MAGIC 0x4D43524Fu /* "MCRo" — macro render magic */
#define MS_CONFIG_SLOTS 4u /* one per VECTOR corner */
#define MS_PAD_COUNT SMPLTREK_PAD_COUNT

/* C major, octaves 4+5, pads 0-14: C4..C6 (2 octaves + 1 note). */
static const u8 MS_PAD_NOTES[MS_PAD_COUNT] = {
    60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81, 83, 84
};

/* --- combine modes (our own set; Woovebox algorithms are the inspiration) --- */
enum {
    MS_COMBINE_SUM = 0,  /* va + fm + nz */
    MS_COMBINE_FOLD,     /* va/nz modulate the FM carrier frequency */
    MS_COMBINE_RING,     /* va * fm, then + nz */
    MS_COMBINE_AMIX,     /* va amplitude-modulated by |fm| */
    MS_COMBINE_XOR,      /* sign-XOR of va and fm */
    MS_COMBINE_SYNC,     /* hard sync: VA restarts on the FM modulator wrap */
    MS_COMBINE_GATE,     /* va muted while |fm| exceeds the threshold */
    MS_COMBINE_FLIP,     /* va inverted while |fm| exceeds the threshold */
    MS_COMBINE_WARP,     /* fm scales the VA phase increment */
    MS_COMBINE_COUNT
};

/* --- filter types --- */
enum {
    MS_FILT_LP12 = 0,
    MS_FILT_LP24,
    MS_FILT_BP12,
    MS_FILT_BP24,
    MS_FILT_HP12,
    MS_FILT_HP24,
    MS_FILT_NOTCH,
    MS_FILT_PEAK,
    MS_FILT_LADDER, /* VA 4-pole ladder: saturating, self-oscillating */
    MS_FILT_COUNT
};

/* --- VA waves (Enaga wave ids) --- */
enum { MS_WAVE_SAW = 0, MS_WAVE_PULSE, MS_WAVE_TRI, MS_WAVE_SINE };

/* --- LFO waves --- */
enum { MS_LFO_SINE = 0, MS_LFO_TRI, MS_LFO_SAW, MS_LFO_SQR, MS_LFO_NOISE };

/* --- LFO destinations --- */
enum { MS_LFO_DEST_PITCH = 0, MS_LFO_DEST_AMP, MS_LFO_DEST_CUTOFF, MS_LFO_DEST_MORPH };

/* --- OSC2 engine: the FM page bytes read as FM, or as WV (wavetable) --- */
enum { MS_OSC2_FM = 0, MS_OSC2_WV = 1, MS_OSC2_CHIP = 2 };

/* --- the config: one flat 0-127 space, grouped by page --- */
typedef struct {
    /* VA page 1 */
    u8 va_wave;    /* 0-3: saw/pulse/tri/sine */
    u8 va_stack;   /* 0-3: 1/2/3/7 detuned saws */
    u8 va_detune;  /* 0-127: -50..+50 cents, 64 = centre */
    u8 va_level;   /* 0-127 */
    /* VA page 2 */
    u8 va_pulsew;  /* 0-127: pulse width 5-95% */
    u8 va_sync;    /* 0-127: blend to hard sync with the FM modulator */
    u8 va_sub;     /* 0-127: sub sine level, one octave down */
    u8 va_drop;    /* 0-127: pitch drop at note start, 0 = off */
    /* FM page 1 */
    u8 fm_ratio;   /* 0-2: carrier:modulator 1/2/3 */
    u8 fm_index;   /* 0-127: 0-8 */
    u8 fm_level;   /* 0-127 */
    u8 fm_fdbk;    /* 0-127: feedback 0-0.9 */
    /* FM page 2 */
    u8 fm_wave;    /* 0-1: sine/square modulator */
    u8 fm_detune;  /* 0-127: -50..+50 cents */
    u8 fm_modlvl;  /* 0-127: modulator level */
    u8 fm_oct;     /* FOCT, FM pair only: 0 none, 1 +1, 2 +2, 3 -1, 4 -2 */
    /* NOISE page */
    u8 nz_type;    /* 0-1: white / dark (extra LP) */
    u8 nz_level;   /* 0-127 */
    u8 nz_lpcut;   /* 0-127: noise LP cutoff */
    u8 nz_tone;    /* 0-127: 64 flat, above high-pass, below low-pass */
    /* MIX page 1 */
    u8 mix_va;     /* 0-127 */
    u8 mix_fm;     /* 0-127 */
    u8 mix_nz;     /* 0-127 */
    u8 mix_combine; /* 0-8: combine mode */
    /* MIX page 2 */
    u8 mix_camt;   /* 0-127: combine amount / threshold */
    u8 mix_drive;  /* 0-127: saturation drive */
    u8 mix_crush;  /* CRSH bit crush: 0 off, 1 (12 bit) to 127 (2 bit) */
    u8 mix_master; /* 0-127 */
    /* FILTER page 1 */
    u8 flt_type;   /* 0-8: filter type */
    u8 flt_cut;    /* 0-127: cutoff 20 Hz-18 kHz, log */
    u8 flt_reso;   /* 0-127: Q 0.707-8 */
    u8 flt_keytrk; /* 0-127: key-track 0-100% */
    /* FILTER page 2 */
    u8 flt_fegd;   /* 0-127: FEG depth, semitones */
    u8 flt_lforate; /* 0-127: FLFO rate, BPM fractions */
    u8 flt_lfod;   /* 0-127: FLFO depth, semitones */
    u8 flt_c2d;    /* 0-127: cutoff-to-AEG-decay feed */
    /* ENV pages: AEG / FEG / MEG, each A/D/S/R */
    u8 aeg_a, aeg_d, aeg_s, aeg_r;
    u8 feg_a, feg_d, feg_s, feg_r;
    u8 meg_a, meg_d, meg_s, meg_r;
    /* ENV page 4: depths + velocity */
    u8 aeg_depth;  /* 0-127: <64 exponential, >64 linear (Woovebox depth rule) */
    u8 feg_depth;
    u8 meg_depth;
    u8 env_vel;    /* 0-127: velocity sensitivity */
    /* LFO pages: PLFO / ALFO / FLFO, each wave/rate/depth/dest */
    u8 plfo_wave, plfo_rate, plfo_depth, plfo_dest;
    u8 alfo_wave, alfo_rate, alfo_depth, alfo_dest;
    u8 flfo_wave, flfo_rate, flfo_depth, flfo_dest;
    u8 mlfo_wave, mlfo_rate, mlfo_depth, mlfo_dest; /* MLFO: WV morph / FM index */
    /* OSC page 3 */
    u8 oct;        /* 0-6: octave shift -3..+3, 3 = none (applied to the played note) */
    u8 osc2_engine; /* 0 FM, 1 WV, 2 CHIP: how the fm_* bytes below are read */
    /* VECTOR page */
    u8 vec_a;      /* corner preset last picked for A: 0-9 built-in, 10-25 card */
    u8 vec_b;      /* same for corner B */
    u8 vec_c;      /* same for corner C */
    u8 vec_d;      /* same for corner D */
    u8 vec_x;      /* 0-127: vector X position */
    u8 vec_y;      /* 0-127: vector Y position */
    u8 vec_mode;   /* 0 MORPH (blend one voice), 1 XFADE (up to four voices) */
    /* RENDER page */
    u8 rnd_pitch;  /* render pitch, MIDI note (last auditioned pad note) */
    u8 rnd_secs;   /* 0-127 seconds, rnd_ms added */
    u8 rnd_name;   /* quality: 0 HIFI, 1 MID, 2 LOFI */
    /* vector LFOs (sine, tempo synced, phase reset per note) */
    u8 vec_xdepth; /* signed, 64 = off */
    u8 vec_xrate;  /* lfo_beats[rate >> 4] */
    u8 vec_ydepth; /* signed, 64 = off; Y runs 90 degrees ahead of X */
    u8 vec_yrate;
    u8 vec_xwave;  /* 0 SIN 1 TRI 2 SAW 3 RANDOM */
    u8 vec_ywave;
    u8 rnd_ms;     /* 0-99: extra render length in 10 ms steps; last so old presets keep their layout */
} ms_config_t;

/* WV aliases: same bytes as the fm_* fields (ms_config_t keeps one field per byte). */
#define wv_wave_a fm_ratio  /* 0-23 */
#define wv_wave_b fm_wave   /* 0-23 */
#define wv_morph  fm_index  /* 0-127: A to B */
#define wv_mode   fm_modlvl /* morph mechanism, wrapped % 8 */
#define wv_warp   fm_fdbk   /* read-phase bend */
#define wv_detune fm_detune /* B vs A, cents (64 = centre) */
#define wv_oct_b  fm_oct    /* B octave vs A: same codes as FOCT */
#define wv_level  fm_level
/* CHIP engine (osc2_engine = 2) reads the same bytes again: */
#define chip_wave  fm_ratio  /* 0-31: built-in chip wave for the WAVE mode (chip_wave_steps) */
#define chip_lfsr  fm_wave   /* NOISE: >=64 short register; POKEY: poly counter 0-3 */
#define chip_crush fm_index  /* 0-127: bit-crush */
#define chip_mode  fm_modlvl /* PULSE, WAVE, NOISE, POKEY (above 3 = POKEY) */
#define chip_duty_k fm_fdbk  /* PULSE duty (4 steps) */

/* Number of blendable/mutable parameters: every u8 in the config above. */
#define MS_PARAM_COUNT 87u

/* --- render states --- */
enum {
    MS_R_IDLE = 0,
    MS_R_ARMED,
    MS_R_RENDERING,
    MS_R_DONE,
    MS_R_ERROR,
    MS_R_OVERWRITE_ASK /* waiting on the overwrite popup */
};

/* --- the voice: DSP state for one note --- */
typedef struct {
    /* source phases */
    enaga_oscillator va_osc[7]; /* VA stack: up to 7 detuned saws */
    enaga_oscillator fm_car;
    enaga_oscillator fm_mod;
    uint32_t noise_state;
    float va_drift;     /* per-note VA pitch offset, semitones (analog-style, +/-0.02) */
    float va_saw_off[7]; /* per-saw fixed offset, semitones (+/-0.01), added to the stack spread */
    float va_wcur, va_wtgt; /* slow random pitch wander, semitones (+/-0.01, ~2 s glide) */
    uint32_t drift_rng; /* generator for the wander targets */
    float va_wob[7], va_wob_tgt[7]; /* each stacked oscillator's own wander, semitones */
    float cut_var, env_var; /* this note's cutoff and envelope-rate factor (1 without VA) */
    float fm_prev, fm_prev2; /* FM feedback memory: the last two outputs */
    float sync_carry;   /* enaga_oscillator_sync_add carry */
    u32 sub_phase;      /* sub sine phase (32-bit fraction of a turn) */
    /* filter */
    enaga_svf svf1, svf2;
    enaga_svf_coefficients svf_c;
    float lad_z[4];   /* ladder stage states */
    enaga_biquad bq;
    enaga_biquad_coefficients bq_c;
    float bq_cut, bq_q, bq_rate; /* what bq_c was designed for */
    u32 bq_type;
    enaga_one_pole nz_lp;
    enaga_one_pole nz_lp2; /* DRK: the second pole */
    enaga_one_pole nz_tone_lp;
    enaga_oscillator sync_osc;
    /* envelopes */
    enaga_envelope aeg, feg, meg;
    enaga_envelope_shape aeg_s, feg_s, meg_s;
    /* LFOs */
    enaga_oscillator plfo, alfo, flfo;
    uint32_t lfo_noise_state;
    float lfo_hold[4];  /* S&H held values: PLFO/ALFO/FLFO/MLFO */
    enaga_oscillator mlfo;
    float *wv_ca, *wv_cb; /* band-limited cycles of A and B: 512 floats each, in wv_pool */
    float *wv_cm;       /* SPEC: the spectrally morphed cycle, in wv_pool */
    u8 wv_mq;           /* MORF step (0..64) wv_cm holds, WV_MQ_NONE if stale */
    chip_state_t chip; /* CHIP engine: LFSR / divider state */
    float wv_phb;       /* B phase, turns */
    u16 wv_hl;          /* harmonic limit the A cycle was built for */
    u16 wv_hb;          /* harmonic limit the B cycle was built for */
    u8 wv_ia, wv_ib;    /* wave indexes the cycles hold */
    u8 wv_built;        /* 0 until the first build */
    /* dynamics */
    enaga_compressor comp;
    enaga_dc_blocker dc;
    /* pitch / gate */
    u8 note;            /* sounding MIDI note */
    u8 vel;             /* velocity 0-127 */
    u8 gate;            /* 1 = held, 0 = released */
    float drop;         /* pitch drop left, 1 at note start, 0 = done */
    float dt_va, inv_dt_va, dt_fm, dt_mod;
    u32 dp_va, dp_fm, dp_mod;
} ms_voice_t;

/* --- the render job: chunked file render state --- */
typedef struct {
    u32 magic;
    u32 state;
    u32 frames_total;   /* seconds * 48000 */
    u32 frame_in_file;
    u32 block_idx;
    u32 blocks_total;
    void *fil;
    u32 err;
    u32 wr_count;
    u8 size_buf[4];
    char filename[13];  /* "MS_C4.wav" + NUL (8.3 + .wav) */
    char path[40];      /* "SmplTrek/Pool/Audio/" + 8-char base + ".wav" + NUL (33) */
    u8 name_base[9];    /* kit .stk name: editable 8-char base, NUL-terminated */
    u8 synth_name[9];   /* synth .wav name, kept apart so the kit screen cannot change it */
    u8 name_cursor;     /* filename pane cursor 0-7 */
    u8 overwrite_ask;   /* 1 = popup is showing */
    char status[20];    /* status line the launcher draws ("RENDER 03/24", "DONE", "ERR") */
    u8 kit;             /* 1 = STK kit job (15 pads rendered into one .stk) */
    u8 kit_pad;         /* pad being rendered 0-14 */
    u8 kit_notes[15];   /* MIDI note rendered into each pad */
} ms_render_t;

/* --- STK kit from a WAV (48 kHz 16-bit PCM, mono or stereo) --- */
typedef struct {
    u32 data_off;   /* byte offset of the sample data in the file */
    u32 frames;
    u8 ch;          /* 1 or 2 */
    u8 on;          /* 1 = ms_kit_begin uses this file instead of the synth */
    u8 slices;      /* 0 = repitch the whole file; else pad p plays cut[p]..cut[p+1] */
    u32 cut[16];
    char path[192];
} ms_wav_src_t;
extern ms_wav_src_t ms_wav;
extern u8 ms_kit_choke;

/* --- audition ring: rendered audition blocks waiting for the audio path --- */
#define MS_RING_FRAMES 6144u /* 24 KiB in .smfdata (NOLOAD) */
#define MS_RING_TARGET 4096u /* keep this many frames buffered */
#define MS_RING_MAX_BLOCKS 3u /* 1024-frame blocks rendered per draw visit */
typedef struct {
    u32 write;                 /* frames written (monotonic) */
    u32 read;                  /* frames consumed by the audio hook */
    u8 active;                 /* 1 = a pad is held, ring is being fed */
} ms_ring_t;

/* --- API: config --- */
void ms_config_defaults(ms_config_t *c);
void ms_config_copy(ms_config_t *dst, const ms_config_t *src);
/* The flat 0-127 array blend/MUTATE walk: byte offsets of each
 * parameter inside ms_config_t (offsetof), defined in synth_config.c.
 * MS_PARAM(c, i) is the i-th parameter of config c. */
extern const u16 ms_param_offsets[MS_PARAM_COUNT];
#define MS_PARAM(c, i) (*(u8 *)((char *)(c) + ms_param_offsets[i]))

/* --- API: vector layer (see synth_vector.c) --- */
extern u8 ms_vec_edit;
extern u8 ms_vec_x, ms_vec_y;
void ms_vec_begin(u8 note, u8 vel, u8 q, u8 live);
void ms_vec_render(u32 n);
void ms_vec_release(void);
u32 ms_vec_idle(void);
void ms_vec_commit(void);
void ms_vec_load_edit(void);
void ms_vec_set_edit(u8 j);
void ms_vec_init(void);

/* --- API: config blend / mutate / slots --- */
void ms_blend(ms_config_t *child, const ms_config_t *a, const ms_config_t *b,
              u8 blend, uint32_t *seed);
extern u32 ms_note_seq;
void ms_mutate(ms_config_t *c, u8 amount, uint32_t *seed);
void ms_slot_save(u8 slot, const ms_config_t *c);
void ms_slot_load(u8 slot, ms_config_t *c);

/* --- API: voice --- */
#define MS_WV_SLOTS 12u /* live + 3 vector + 2x4 chord voices */
void ms_voice_wv_bind(ms_voice_t *v, u32 slot); /* give v its WV cycle buffers */
void ms_voice_init(ms_voice_t *v, const ms_config_t *c, u8 note, u8 vel);
void ms_note_on(u8 note, u8 vel);
void ms_note_off(u8 note);
/* Render n frames of the voice at its current note into out (mono float).
 * Used by both the audition ring feed and the file render. */
void ms_voice_render(ms_voice_t *v, const ms_config_t *c, float *out, u32 n);
/* One audition block per draw visit while a pad is held; feeds the ring. */
void ms_audition_step(void);
/* Peak absolute sample of the unread ring, in thousandths. A reader so the
 * ring stores survive -O2, and so a host can check audition without audio. */
u32 ms_audition_peak(void);
/* Add unread audition frames into a stereo block and advance the read
 * cursor. The stock FX process slot that should call this is not pinned. */
void ms_audition_mix(float *out_l, float *out_r, u32 frames);

/* --- API: render to WAV (chunked, V1's state machine generalised) --- */
void ms_render_init(void);
void ms_render_arm_defaults(void);
void ms_render_apply_name(void); /* filename and path from synth_name */
/* Build the default filename for a pitch: "MS_C4.wav" (S = sharp). */
/* Start an export: arms the job and, if the file exists, raises the
 * overwrite popup (state MS_R_OVERWRITE_ASK) instead of writing. */
void ms_render_begin(const ms_config_t *c);
/* One draw visit's work: up to MS_BLOCKS_PER_VISIT blocks of 4096 frames.
 * Returns the render state (MS_R_*). */
u32 ms_render_step(void);
void ms_render_abort(void);
/* STK kit: render the synth at notes[0..14] (nv 3: triads, 3rds at [15..29],
 * 5ths at [30..44]) into SmplTrek/Pool/Kit/<name>.stk
 * (name from the filename pane). Same states/overwrite popup as the WAV render. */
extern int ms_kit_shift;
void ms_kit_begin(const u8 *notes, u32 nv);
/* The overwrite popup's answers, called by the launcher's key hook. */
void ms_overwrite_confirm(void); /* user pressed OK: unlink + write */
void ms_overwrite_cancel(void);  /* user pressed CLR: back to the filename pane */
/* Filename pane: move the cursor, change the character at the cursor. */
void ms_param_hash4(char *out4);
void ms_name_set(const char *s);
/* File-exists check, plugged in by the launcher once D-exp-1 is answered.
 * Default (NULL): assume the file exists, so the popup always shows.
 * The launcher requirement is the same rule for VA_C4.wav etc. */
typedef u32 (*ms_file_exists_fn)(const char *path);
void ms_set_file_exists_fn(ms_file_exists_fn fn);

/* --- API: accessors for the launcher UI --- */
extern ms_config_t ms_cfg;       /* the live config */
extern ms_voice_t ms_voice;     /* the live voice */
extern ms_render_t ms_render;   /* the render job */
extern ms_ring_t ms_ring;       /* the audition ring */
void ms_audition_clear(void);   /* silence: empty the ring and its samples */
extern ms_config_t ms_slots[MS_CONFIG_SLOTS]; /* saved configs */

/* 0 when all nbytes were written to the open firmware file. */
u32 ms_file_write(void *fil, const void *buf, u32 nbytes);

#endif
