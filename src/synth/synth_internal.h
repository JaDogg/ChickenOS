/* Shared synth engine internals (not public API). */
#ifndef SYNTH_INTERNAL_H
#define SYNTH_INTERNAL_H

#include "core/obuf.h"
#include "macro_synth.h"

#define PAYLOAD_BYTES 0x20000u

extern u32 ms_dbg_phase;
extern u32 ms_obuf_probe;
extern ms_config_t ms_cfg;
extern ms_voice_t ms_voice;
extern ms_render_t ms_render;
extern ms_wav_src_t ms_wav;
extern ms_ring_t ms_ring;
extern ms_config_t ms_slots[MS_CONFIG_SLOTS];

extern u32 ms_decim;
extern u32 ms_dshift;
extern float ms_inv_rate;
extern float ms_rate_f;
extern float ms_khz;
void ms_set_decim(u32 sh);

extern float sub_va[MS_SUB_FRAMES];
extern float sub_fm[MS_SUB_FRAMES];
extern float sub_nz[MS_SUB_FRAMES];
extern float sub_work[MS_SUB_FRAMES];
extern u16 obuf[OBUF_SAMPLES];
extern float aud_ring[MS_RING_FRAMES];

extern const float lfo_beats[8];
extern u32 release_frame;
extern ms_file_exists_fn file_exists_fn;

extern const u8 wav_header[44];
extern const char *const pool_dirs[3];
extern const char kit_dirs_k[3][20];

void put_u32_le(u8 *dst, u32 v);
void set_text_status(const char *text);
void set_progress_status(void);

float knob01(u8 k);
float knob_ms(u8 k, float full);
float env_coefficient(float ms);
void env_shape_from_knobs(enaga_envelope_shape *s, u8 a, u8 d, u8 sus, u8 r);
void env_curve(float *buf, u32 m, u8 depth);
u8 amp_decay_knob(const ms_config_t *c);
float cutoff_hz(u8 k);
void ms_ladder_process(float *z, float fc_n, float q, float *buf, int n);
float q_from_knob(u8 k);
float detune_semi(u8 k);
float note_freq(u8 note);

extern u32 vec_set;
extern float vec_phx;
extern float vec_phy;
extern u8 kit_nv;
extern u8 kit_up[30];
void kit_voices_begin(u32 p);
void kit_voices_render(u32 n);
float vec_wave(u8 wave, float p, u32 axis);

#endif
