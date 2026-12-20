#include "wv_dsp.h"
#include "core/stock.h" /* SEC_WV */

#include <enaga/dsp.h> /* enaga_sin_turns, enaga_sqrt, enaga_abs: the payload has no libm */

typedef int i32_t;

static float wv_wrap01(float p)
{
    p = p - (float)(i32_t)p;
    if (p < 0.f) {
        p += 1.f;
    }
    if (p < 0.f) {
        p += 1.f;
    }
    return p;
}

static float wv_fold_tri(float x)
{
    int neg = x < 0.f;
    float u = enaga_abs(x);

    while (u > 1.f) {
        u -= 2.f;
        if (u < 0.f) {
            u = -u;
        }
    }
    return neg ? -u : u;
}

static int wv_clamp_harm(int max_harm)
{
    if (max_harm < 1) {
        max_harm = 1;
    }
    if (max_harm > WV_CYC / 2 - 1) {
        max_harm = WV_CYC / 2 - 1;
    }
    return max_harm;
}

void wv_band_limit(float *cycle, const int16_t *wave, int max_harm)
{
    const int n = WV_CYC;
    int k, i;
    float scale = 1.f / 32768.f;

    max_harm = wv_clamp_harm(max_harm);
    for (i = 0; i < n; i++) {
        cycle[i] = 0.f;
    }
    /* One harmonic at a time: analyse, then add it back. The twiddle rotates by a
     * fixed step (no trig per sample), so a note start costs ~2 flops x n x max_harm. */
    for (k = 1; k <= max_harm; k++) {
        float step = (float)k * (1.f / (float)WV_CYC);
        float cs = enaga_sin_turns(step + 0.25f);
        float sn = enaga_sin_turns(step);
        float c = 1.f, s = 0.f, sa = 0.f, sb = 0.f, a, b;

        for (i = 0; i < n; i++) {
            float w = (float)wave[i];
            float nc = c * cs - s * sn;

            sa += w * c;
            sb += w * s;
            s = s * cs + c * sn;
            c = nc;
        }
        a = 2.f * sa / (float)n * scale;
        b = 2.f * sb / (float)n * scale;
        c = 1.f;
        s = 0.f;
        for (i = 0; i < n; i++) {
            float nc = c * cs - s * sn;

            cycle[i] += a * c + b * s;
            s = s * cs + c * sn;
            c = nc;
        }
    }
}

float wv_read(const float *cycle, float phase)
{
    float idx;
    int i0;
    int i1;
    float frac;

    phase = wv_wrap01(phase);
    idx = phase * (float)WV_CYC;
    i0 = (int)idx;
    if (i0 >= WV_CYC) {
        i0 = WV_CYC - 1;
    }
    frac = idx - (float)i0;
    i1 = i0 + 1;
    if (i1 >= WV_CYC) {
        i1 = 0;
    }
    return (1.f - frac) * cycle[i0] + frac * cycle[i1];
}

/* u^e for e in [1,3] without libm: blend u, u^2, u^3. */
static float wv_pow13(float u, float e)
{
    float u2 = u * u;

    if (e < 2.f) {
        return u + (u2 - u) * (e - 1.f);
    }
    return u2 + (u2 * u - u2) * (e - 2.f);
}

float wv_warp_phase(float phase, float warp)
{
    float p = wv_wrap01(phase);
    float exp;
    float u;
    float q;

    if (warp <= 0.f) {
        return p;
    }
    if (warp > 1.f) {
        warp = 1.f;
    }
    exp = 1.f + 2.f * warp;
    if (p < 0.5f) {
        u = p * 2.f;
        q = wv_pow13(u, exp) * 0.5f;
    } else {
        u = (1.f - p) * 2.f;
        q = 1.f - wv_pow13(u, exp) * 0.5f;
    }
    if (q >= 1.f) {
        q = 0.f;
    }
    if (q < 0.f) {
        q = 0.f;
    }
    return q;
}

static float wv_read_warped(const float *cycle, float phase, float warp)
{
    return wv_read(cycle, wv_warp_phase(phase, warp));
}

static int wv_quant8(float s)
{
    int q;

    if (s < -1.f) {
        s = -1.f;
    }
    if (s > 1.f) {
        s = 1.f;
    }
    q = (int)(s * 127.f + 128.5f);
    if (q < 0) {
        q = 0;
    }
    if (q > 255) {
        q = 255;
    }
    return q;
}

static float wv_from_quant8(int q)
{
    return ((float)q - 128.f) / 127.f;
}

float wv_sample(const float *cycA, const float *cycB, int mode, float morph, float warp,
                float *phA, float dA, float *phB, float dB)
{
    float a_ph = *phA;
    float b_ph = *phB;
    float a;
    float b;
    float out;
    int m = mode % WV_N_MODES;

    if (m < 0) {
        m += WV_N_MODES;
    }
    if (morph < 0.f) {
        morph = 0.f;
    }
    if (morph > 1.f) {
        morph = 1.f;
    }

    b = wv_read_warped(cycB, b_ph, warp);

    if (m == WV_PM) {
        float pm_ph = a_ph + morph * 0.5f * b;

        a = wv_read_warped(cycA, pm_ph, warp);
    } else if (m == WV_FM) {
        a = wv_read_warped(cycA, a_ph, warp);
    } else if (m == WV_SYNC) {
        if (a_ph + dA >= 1.f) {
            b_ph = 0.f;
            *phB = 0.f;
        }
        a = wv_read_warped(cycA, a_ph, warp);
        b = wv_read_warped(cycB, b_ph, warp);
        out = b;
        goto advance;
    } else {
        a = wv_read_warped(cycA, a_ph, warp);
    }

    switch (m) {
    case WV_XFADE:
        out = (1.f - morph) * a + morph * b;
        break;
    case WV_SPEC:
        out = a; /* cycA is the spectrally morphed cycle (wv_spec_morph); B is not read */
        break;
    case WV_PM:
        out = a;
        break;
    case WV_FM:
        out = a;
        break;
    case WV_RING:
        out = a + morph * (a * b - a);
        break;
    case WV_FOLD: {
        float gain = 1.f + morph * 4.f * (0.5f + 0.5f * enaga_abs(b));

        out = wv_fold_tri(a * gain);
        break;
    }
    case WV_XOR: {
        int qa = wv_quant8(a);
        int qb = wv_quant8(b);
        float xb = wv_from_quant8(qa ^ qb);

        out = (1.f - morph) * a + morph * xb;
        break;
    }
    default:
        out = a;
        break;
    }

advance:
    if (m == WV_FM) {
        *phA = wv_wrap01(a_ph + dA * (1.f + morph * 4.f * b));
    } else {
        *phA = wv_wrap01(a_ph + dA);
    }
    if (m == WV_SYNC) {
        float mult = 1.f + 7.f * morph;

        *phB = wv_wrap01(b_ph + dB * mult);
    } else {
        *phB = wv_wrap01(b_ph + dB);
    }
    return out;
}
/* --- spectral morph --- */

/* enaga_sqrt is only good to about 1e-3; one Newton step makes the morph endpoints exact. */
static float wv_sqrt(float x)
{
    float y = enaga_sqrt(x);

    return y > 1e-12f ? 0.5f * (y + x / y) : 0.f;
}

/* Scratch for wv_spec_morph. Never read before it is written, so no start-up value is needed. */
static float sp_ar[WV_CYC] SEC_WV, sp_ai[WV_CYC] SEC_WV, sp_br[WV_CYC] SEC_WV, sp_bi[WV_CYC] SEC_WV;

/* cos and sin of 2*pi/len for len = 2, 4 ... 512: exact, so the FFT round trip is exact */
static const float WV_FFT_COS[9] = {-1.0f, 0.0f, 0.707106781f, 0.923879533f, 0.98078528f, 0.995184727f, 0.998795456f, 0.999698819f, 0.999924702f};
static const float WV_FFT_SIN[9] = {0.0f, 1.0f, 0.707106781f, 0.382683432f, 0.195090322f, 0.0980171403f, 0.0490676743f, 0.0245412285f, 0.0122715383f};

/* In-place radix-2 FFT of n = WV_CYC points. sign -1: forward, +1: inverse without the 1/n. */
static void wv_fft(float *re, float *im, int sign)
{
    const int n = WV_CYC;
    int i, j = 0, len;

    for (i = 0; i < n; i++) {
        if (i < j) {
            float t = re[i];

            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
        {
            int m = n >> 1;

            while (j >= m && m >= 1) {
                j -= m;
                m >>= 1;
            }
            j += m;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        float wr, wi;
        int stage = 0;

        while ((2 << stage) < len) {
            stage++;
        }
        wr = WV_FFT_COS[stage];
        wi = (float)sign * WV_FFT_SIN[stage];

        for (i = 0; i < n; i += len) {
            float cr = 1.f, ci = 0.f;
            int k;

            for (k = 0; k < len / 2; k++) {
                int a = i + k, b = i + k + len / 2;
                float xr = re[b] * cr - im[b] * ci;
                float xi = re[b] * ci + im[b] * cr;
                float nr = cr * wr - ci * wi;

                re[b] = re[a] - xr;
                im[b] = im[a] - xi;
                re[a] += xr;
                im[a] += xi;
                ci = cr * wi + ci * wr;
                cr = nr;
            }
        }
    }
}

void wv_spec_morph(float *out, const float *cycA, const float *cycB, float morph, int max_harm)
{
    const int n = WV_CYC;
    int i, k;

    if (morph < 0.f) {
        morph = 0.f;
    }
    if (morph > 1.f) {
        morph = 1.f;
    }
    max_harm = wv_clamp_harm(max_harm);
    for (i = 0; i < n; i++) {
        sp_ar[i] = cycA[i];
        sp_ai[i] = 0.f;
        sp_br[i] = cycB[i];
        sp_bi[i] = 0.f;
    }
    wv_fft(sp_ar, sp_ai, -1);
    wv_fft(sp_br, sp_bi, -1);
    /* Each harmonic: level glides from A's to B's, phase turns by the blend of the two phasors.
     * The result goes back into the A arrays, as a spectrum with conjugate mirror bins. */
    for (k = 0; k < n; k++) {
        if (k >= 1 && k <= max_harm) {
            float ma = wv_sqrt(sp_ar[k] * sp_ar[k] + sp_ai[k] * sp_ai[k]);
            float mb = wv_sqrt(sp_br[k] * sp_br[k] + sp_bi[k] * sp_bi[k]);
            float mag = (1.f - morph) * ma + morph * mb;
            float px, py, pm;

            if (ma < 1e-6f) {
                px = mb > 1e-6f ? sp_br[k] / mb : 1.f;
                py = mb > 1e-6f ? sp_bi[k] / mb : 0.f;
            } else if (mb < 1e-6f) {
                px = sp_ar[k] / ma;
                py = sp_ai[k] / ma;
            } else {
                px = (1.f - morph) * sp_ar[k] / ma + morph * sp_br[k] / mb;
                py = (1.f - morph) * sp_ai[k] / ma + morph * sp_bi[k] / mb;
                pm = wv_sqrt(px * px + py * py);
                if (pm < 1e-4f) { /* opposite phases at the midpoint: keep A's */
                    px = sp_ar[k] / ma;
                    py = sp_ai[k] / ma;
                } else {
                    px /= pm;
                    py /= pm;
                }
            }
            sp_ar[k] = mag * px;
            sp_ai[k] = mag * py;
            sp_ar[n - k] = mag * px;
            sp_ai[n - k] = -mag * py;
        } else if (k <= n / 2 || k < n - max_harm) {
            sp_ar[k] = 0.f;
            sp_ai[k] = 0.f;
        }
    }
    wv_fft(sp_ar, sp_ai, 1);
    for (i = 0; i < n; i++) {
        out[i] = sp_ar[i] * (1.f / (float)n);
    }
}
