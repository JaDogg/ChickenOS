/* Enaga DSP: the compressor (include/enaga/dsp.h). Built by cl6x when installed,
 * else GCC.
 *
 * The compressor works in chunks on the stack: the level of each sample, its decibels (or the gain it
 * needs), and the gains in loops of their own, around the one loop that has to go sample by sample (the gain's
 * attack and release), so the others pipeline. */
#include <enaga/dsp.h>

/* The one-pole coefficient for a time constant of `seconds` (63 % of the way there), stepped `rate` times a second. */
static float time_constant(float seconds, float rate) {
    const float steps = seconds * rate;
    return steps <= 1.0f ? 1.0f : 1.0f - enaga_exp(-enaga_reciprocal(steps));
}

/* ---- Compressor ---- */

#define COMPRESSOR_CHUNK 32

void enaga_compressor_init(enaga_compressor *c, float rate) {
    c->rate = rate;
    c->reduction = 0.0f;
    enaga_compressor_set(c, -12.0f, 4.0f, 0.005f, 0.1f, 6.0f, 0.0f);
}

void enaga_compressor_set(enaga_compressor *c, float threshold_db, float ratio, float attack_s, float release_s,
                          float knee_db, float makeup_db) {
    c->threshold = threshold_db;
    c->slope = 1.0f - enaga_reciprocal(ratio > 1.0f ? ratio : 1.0f);
    knee_db = knee_db > 0.0f ? knee_db : 0.0f;
    c->half_knee = 0.5f * knee_db;
    c->knee_scale = knee_db > 0.0f ? c->slope * enaga_reciprocal(2.0f * knee_db) : 0.0f;
    c->attack = time_constant(attack_s, c->rate);
    c->release = time_constant(release_s, c->rate);
    c->makeup = makeup_db;
}

void enaga_compressor_process(enaga_compressor *c, float *left, float *right, int n, const float *key_l,
                              const float *key_r) {
    float g[COMPRESSOR_CHUNK];
    const float *kl = key_l ? key_l : left, *kr = key_l ? key_r : right;
    const float threshold = c->threshold, slope = c->slope, half_knee = c->half_knee, knee_scale = c->knee_scale;
    const float attack = c->attack, release = c->release, makeup = c->makeup;
    float reduction = c->reduction;
    int o, i;
    for (o = 0; o < n; o += COMPRESSOR_CHUNK) {
        const int m = n - o < COMPRESSOR_CHUNK ? n - o : COMPRESSOR_CHUNK;
        if (kr) {
            for (i = 0; i < m; i++) {
                const float a = enaga_abs(kl[o + i]), b = enaga_abs(kr[o + i]);
                g[i] = a > b ? a : b;
            }
        } else {
            for (i = 0; i < m; i++) g[i] = enaga_abs(kl[o + i]);
        }
        for (i = 0; i < m; i++) g[i] = enaga_gain_to_db(g[i]);
        /* The reduction the level calls for (the knee a quadratic joining 0 below it to the slope above), and
         * the reduction moving towards it, quickly when it rises, slowly when it falls. */
        for (i = 0; i < m; i++) {
            const float over = g[i] - threshold, x = over + half_knee;
            const float want = over >= half_knee ? slope * over : x > 0.0f ? knee_scale * x * x : 0.0f;
            reduction += (want > reduction ? attack : release) * (want - reduction);
            g[i] = makeup - reduction;
        }
        for (i = 0; i < m; i++) g[i] = enaga_db_to_gain(g[i]);
        for (i = 0; i < m; i++) left[o + i] *= g[i];
        if (right)
            for (i = 0; i < m; i++) right[o + i] *= g[i];
    }
    c->reduction = reduction;
}
