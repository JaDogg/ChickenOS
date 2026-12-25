/* CHIP oscillator: Game Boy / SCC / POKEY flavoured sources. See chip_dsp.h. */
#include "chip_dsp.h"

#include "chip_wave_data.inc"

const int8_t *chip_wave_steps(unsigned i)
{
    return CHIP_STEPS[i < CHIP_N_WAVES ? i : CHIP_N_WAVES - 1u];
}

const char *chip_wave_name(unsigned i)
{
    return CHIP_NAMES[i < CHIP_N_WAVES ? i : CHIP_N_WAVES - 1u];
}

int chip_mode_of(u32 byte)
{
    return (int)(byte < (u32)CHIP_N_MODES ? byte : (u32)CHIP_N_MODES - 1u);
}

void chip_reset(chip_state_t *s)
{
    s->lfsr = 0x7FFFu;
    s->nacc = 0.0f;
    s->tog = 0;
}

float chip_duty(float knob)
{
    int q = (int)(knob * 3.999f);

    q = q < 0 ? 0 : q > 3 ? 3 : q;
    return q == 0 ? 0.125f : q == 1 ? 0.25f : q == 2 ? 0.5f : 0.75f;
}

u32 chip_poly_len(u32 sel)
{
    static const u8 len[4] = { 4, 5, 9, 17 };

    return len[sel & 3u];
}

u32 chip_poly_tap(u32 sel)
{
    static const u8 tap[4] = { 1, 2, 4, 3 };

    return tap[sel & 3u];
}

u32 chip_lfsr_step(u32 reg, u32 len, u32 tap)
{
    u32 fb = (reg ^ (reg >> tap)) & 1u;

    return (reg >> 1) | (fb << (len - 1u));
}

/* Keep the register inside `len` bits and never all-zero (it would lock up). */
static u32 reg_fit(u32 reg, u32 len)
{
    u32 mask = (1u << len) - 1u;

    reg &= mask;
    return reg ? reg : mask;
}

/* PolyBLEP correction around a step at t = 0 (t in turns, dt turns per sample). */
static float blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static float crush(float y, float k)
{
    int shift = (int)(k * 6.0f + 0.5f);
    float half;

    if (shift <= 0) {
        return y;
    }
    half = (float)(256 >> shift) * 0.5f;
    y *= half;
    y = (float)(int)(y + (y < 0.0f ? -0.5f : 0.5f)) / half;
    return y > 1.0f ? 1.0f : y < -1.0f ? -1.0f : y;
}

void chip_render(chip_state_t *s, int mode, float duty_k, float aux_k, float crush_k,
                 const int8_t *wave, uint32_t *phase, u32 dp, float dt, float *out, u32 n)
{
    float duty = chip_duty(duty_k);
    u32 len = 15u, tap = 1u, i;

    if (mode == CHIP_NOISE) {
        len = aux_k >= 0.5f ? 7u : 15u;
    } else if (mode == CHIP_POKEY) {
        u32 sel = (u32)(aux_k * 3.999f);

        len = chip_poly_len(sel);
        tap = chip_poly_tap(sel);
    }
    s->lfsr = reg_fit(s->lfsr, len);

    for (i = 0; i < n; i++) {
        float ph = (float)(*phase >> 8) * (1.0f / 16777216.0f);
        float y;

        if (mode == CHIP_PULSE) {
            float t = ph - duty;

            t += t < 0.0f ? 1.0f : 0.0f;
            y = (ph < duty ? 1.0f : -1.0f) + blep(ph, dt) - blep(t, dt);
        } else if (mode == CHIP_WAVE && wave) {
            int v = wave[*phase >> 27]; /* 4 bits: -8..7 */

            y = ((float)v + 0.5f) * (1.0f / 8.0f);
        } else if (mode == CHIP_NOISE) {
            /* The register's mean over the sample: fast clocks no longer alias as harshly. */
            float step = dt * CHIP_NOISE_MUL, left = step, sum = 0.0f;

            while (s->nacc + left >= 1.0f) {
                float t = 1.0f - s->nacc;

                sum += (s->lfsr & 1u) ? t : -t;
                left -= t;
                s->nacc = 0.0f;
                s->lfsr = chip_lfsr_step(s->lfsr, len, tap);
            }
            s->nacc += left;
            sum += (s->lfsr & 1u) ? left : -left;
            y = step > 0.0f ? sum / step : ((s->lfsr & 1u) ? 1.0f : -1.0f);
        } else if (mode == CHIP_POKEY) {
            s->nacc += dt * 2.0f; /* divider ticks twice per cycle */
            while (s->nacc >= 1.0f) {
                s->nacc -= 1.0f;
                s->lfsr = chip_lfsr_step(s->lfsr, len, tap);
                if (s->lfsr & 1u) {
                    s->tog ^= 1u;
                }
            }
            y = s->tog ? 1.0f : -1.0f;
        } else {
            y = 0.0f;
        }
        out[i] = crush(y, crush_k);
        *phase += dp;
    }
}
