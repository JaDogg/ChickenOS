// Vector corner synth and kit chord voices.
#include <stdint.h>
#include <stddef.h>

#include <enaga/dsp.h>

#include "macro_synth.h"
#include "synth_internal.h"
#include "stk_layout.h"
#include "core/str.h"
#include "core/stock.h"
#include "name_edit.h"

extern u8 synth_stepped_for(int pi, u8 engine);
extern u8 synth_pmax(int pi);

/* ===== vector layer =====
 * Corners A-D = slots 0-3, one each. X = vec_x, Y = vec_y,
 * MODE = vec_mode (0 MORPH one voice on a blended config, 1 XFADE up to four
 * corner voices). Motion: vec_xdepth/xrate, vec_ydepth/yrate. Quality (live + export): rnd_name
 * (0 HIFI 48k, 1 MID 24k, 2 LOFI 12k). The corner being edited reads
 * ms_cfg (live edit buffer), the others read ms_slots. */
#define VEC_MIN_W 322u /* ~2% of 16129 */
static float vec_acc[MS_SUB_FRAMES] SEC_FAR;
static ms_voice_t vec_vx[3] SEC_FAR;
static ms_config_t vec_cfg;
static u32 vec_w[4];
static float vec_up_prev[3];
u32 vec_set; /* chord note being rendered; 0 outside chord kits */
static ms_voice_t ch_vx[2][4] SEC_FAR;
static float ch_mix[MS_SUB_FRAMES] SEC_FAR;
u8 kit_up[30] SEC_FAR; /* 3rd, 5th per pad */
u8 kit_nv;
u8 ms_kit_choke; /* 1 = every pad in choke group 1 (mono) */
static u8 vec_xf;
u8 ms_vec_edit;
u8 ms_vec_x, ms_vec_y; /* effective X/Y after the LFOs (for the UI dot) */
float vec_phx, vec_phy; /* LFO phases, turns */
u32 ms_note_seq; /* bumped per note: RANDOM, noise and VA randoms differ every press */

static const ms_config_t *vec_corner(u32 j)
{
    return j == (u32)ms_vec_edit ? &ms_cfg : &ms_slots[j];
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
float vec_wave(u8 wave, float p, u32 axis)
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
        u32 h = ((cyc + ms_note_seq * 40503u) * 2u + axis + 1u) * 2654435761u;
        h ^= h >> 15;
        h *= 2246822519u;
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
    *phase += lfo_beats[(rate >> 4) & 7u] * (2.0f * 0.0000208333333f) * (float)frames;
    if (*phase >= 256.0f) {
        *phase -= 256.0f;
    }
    return v;
}

static void vec_weights_s(u32 frames)
{
    float x = vec_axis(ms_cfg.vec_x, ms_cfg.vec_xdepth, ms_cfg.vec_xrate,
                       ms_cfg.vec_xwave, &vec_phx, 0u, frames);
    float y = vec_axis(ms_cfg.vec_y, ms_cfg.vec_ydepth, ms_cfg.vec_yrate,
                       ms_cfg.vec_ywave, &vec_phy, 1u, frames);
    ms_vec_x = (u8)(x + 0.5f);
    ms_vec_y = (u8)(y + 0.5f);
    vec_wxy((u32)ms_vec_x, (u32)ms_vec_y);
}

static void vec_weights(void)
{
    vec_weights_s(0u);
}

/* OSC2 bytes that mean something else in each engine (LVL, DET and the octave do not). */
static int vec_osc2_byte(u32 i)
{
    return i == PI_FM_RATIO || i == PI_FM_INDEX || i == PI_FM_FDBK || i == PI_FM_WAVE || i == PI_FM_MODLVL;
}

static void vec_blend(void)
{
    u8 eng;
    u32 i, j, best = 0;
    const u32 lim = (u32)offsetof(ms_config_t, vec_a);
    const ms_config_t *cc[4];
    ms_config_copy(&vec_cfg, &ms_cfg);
    for (j = 0; j < 4u; j++) {
        cc[j] = vec_corner(j);
        if (vec_w[j] > vec_w[best]) {
            best = j;
        }
    }
    eng = cc[best]->osc2_engine;
    for (i = 0; i < MS_PARAM_COUNT; i++) {
        u32 off = ms_param_offsets[i];
        u8 v;
        if (off >= lim) {
            continue;
        }
        if (synth_stepped_for((int)i, eng)) {
            v = *((const u8 *)cc[best] + off);
        } else {
            u32 acc = 0, den = 0;
            for (j = 0; j < 4u; j++) {
                if (vec_osc2_byte(i) && cc[j]->osc2_engine != eng) {
                    continue; /* an FM index is not a CHIP crush */
                }
                den += vec_w[j];
                acc += vec_w[j] * (u32)*((const u8 *)cc[j] + off);
            }
            v = (u8)((u32)((float)acc * (den == 16129u ? 1.0f / 16129.0f : enaga_reciprocal((float)den)) + 0.5f));
        }
        *((u8 *)&vec_cfg + off) = v;
    }
}

static u32 vec_slot_of(u32 j)
{
    return vec_set != 0u ? 4u + (vec_set - 1u) * 4u + j : j;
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
    vec_xf = ms_cfg.vec_mode != 0u;
    if (vec_xf && live) {
        q = 2u;
    }
    ms_set_decim(q);
    vec_up_prev[vec_set] = 0.0f;
    vec_phx = 0.0f;
    vec_phy = 0.0f;
    ms_note_seq++;
    vec_weights();
    if (!vec_xf) {
        vec_blend();
        ms_voice_wv_bind(vec_voice(0), vec_slot_of(0));
        ms_voice_init(vec_voice(0), &vec_cfg, note, vel);
    } else {
        for (j = 0; j < 4u; j++) {
            ms_voice_wv_bind(vec_voice(j), vec_slot_of(j));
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

/* Edit buffer <-> the edit corner's own slot. The vector fields stay in ms_cfg. */
static void vec_keep_swap(const ms_config_t *src)
{
    ms_config_t k;
    ms_config_copy(&k, &ms_cfg);
    ms_config_copy(&ms_cfg, src);
    ms_cfg.vec_a = k.vec_a; ms_cfg.vec_b = k.vec_b;
    ms_cfg.vec_c = k.vec_c; ms_cfg.vec_d = k.vec_d;
    ms_cfg.vec_x = k.vec_x; ms_cfg.vec_y = k.vec_y;
    ms_cfg.vec_mode = k.vec_mode;
    ms_cfg.rnd_pitch = k.rnd_pitch; ms_cfg.rnd_secs = k.rnd_secs;
    ms_cfg.rnd_name = k.rnd_name; ms_cfg.rnd_ms = k.rnd_ms;
    ms_cfg.vec_xdepth = k.vec_xdepth; ms_cfg.vec_xrate = k.vec_xrate;
    ms_cfg.vec_ydepth = k.vec_ydepth; ms_cfg.vec_yrate = k.vec_yrate;
    ms_cfg.vec_xwave = k.vec_xwave; ms_cfg.vec_ywave = k.vec_ywave;
}

void ms_vec_commit(void)
{
    ms_config_copy(&ms_slots[ms_vec_edit & 3u], &ms_cfg);
}

void ms_vec_load_edit(void)
{
    vec_keep_swap(&ms_slots[ms_vec_edit & 3u]);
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
void kit_voices_begin(u32 p)
{
    u32 k, seq = ms_note_seq;
    for (k = kit_nv; k-- > 0u;) {
        vec_set = k;
        ms_note_seq = seq; /* one pad: one RND motion for the whole chord */
        ms_vec_begin(k ? kit_up[(k - 1u) * 15u + p] : ms_render.kit_notes[p], 127,
                     ms_cfg.rnd_name, 0);
    }
}

/* n <= 1024 frames of the pad (one note, or a triad) -> sub_work. */
void kit_voices_render(u32 n)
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
            ch_mix[i] += sub_work[i] * (1.0f / 3.0f);
        }
    }
    vec_set = 0;
    for (i = 0; i < n; i++) {
        sub_work[i] = ch_mix[i];
    }
}
