#include "ui_fmt.h"

static const u32 HZ_TAB[64] = {
    20, 22, 24, 27, 30, 34, 38, 42, 47, 52, 58, 64, 72, 80, 89, 99, 111, 123, 137, 153,
    170, 189, 211, 235, 261, 291, 324, 360, 401, 446, 497, 553, 616, 685, 763, 849, 945,
    1052, 1171, 1304, 1452, 1616, 1798, 2002, 2228, 2480, 2761, 3073, 3421, 3807, 4238,
    4717, 5251, 5844, 6505, 7241, 8060, 8971, 9986, 11115, 12372, 13770, 15328, 17061
};

static const char *NOTE_N[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};
static const char *const LFOR_N[] = {"1/16", "1/8", "1/4", "1/2", "1", "2", "4", "8"};

void ui_str_copy(char *d, const char *s)
{
    while (*s) {
        *d++ = *s++;
    }
    *d = 0;
}

void ui_str_append(char *d, const char *s)
{
    while (*d) {
        d++;
    }
    ui_str_copy(d, s);
}

static u32 div10(u32 v)
{
    return (v * 205u) >> 11;
}

static char *put_u(char *s, u32 v)
{
    char tmp[6];
    u32 n = 0;
    u32 q;

    if (v > 99999u) {
        v = 99999u;
    }
    do {
        q = div10(v);
        tmp[n++] = (char)('0' + (v - q * 10u));
        v = q;
    } while (v != 0u && n < 6u);
    while (n != 0u) {
        *s++ = tmp[--n];
    }
    *s = 0;
    return s;
}

static void put_signed(char *s, int v)
{
    if (v < 0) {
        *s++ = '-';
        v = -v;
    } else if (v > 0) {
        *s++ = '+';
    }
    put_u(s, (u32)v);
}

static void put_tenths(char *s, u32 t)
{
    u32 wh = div10(t);
    s = put_u(s, wh);
    *s++ = '.';
    *s++ = (char)('0' + (t - wh * 10u));
    *s = 0;
}

static void put_note(char *s, u8 midi)
{
    u32 oct = 0;
    u32 n = midi;
    char tmp[4];

    while (n >= 12u) {
        n -= 12u;
        oct++;
    }
    ui_str_copy(s, NOTE_N[n]);
    put_u(tmp, oct > 0u ? oct - 1u : 0u);
    ui_str_append(s, tmp);
}

static void put_ms(char *s, u32 ms)
{
    /* Four characters at most, so a value stays inside its 32px column. */
    if (ms >= 100u) {
        put_tenths(s, (ms + 50u) / 100u);
        ui_str_append(s, "s");
    } else {
        put_u(s, ms);
        ui_str_append(s, "ms");
    }
}

u32 fmt_hz_u32(u8 v)
{
    return HZ_TAB[(u32)v >> 1];
}

void fmt_hz_knob(u8 v, char *out)
{
    u32 hz = HZ_TAB[(u32)v >> 1];
    char *s = out;

    out[0] = 0;
    if (hz >= 10000u) {
        put_u(s, (hz + 500u) / 1000u);
        ui_str_append(out, "k");
    } else if (hz >= 1000u) {
        put_tenths(s, (hz + 50u) / 100u);
        ui_str_append(out, "k");
    } else {
        put_u(s, hz);
    }
}

void fmt_value(const Knob *kn, u8 v, char *out)
{
    out[0] = 0;
    if (kn->kind == K_SLOT) {
        put_u(out, (u32)v + 1u);
        return;
    }
    switch (kn->kind) {
    case K_NUM:
        put_u(out, v);
        break;
    case K_PCT:
        put_u(out, ((u32)v * 100u + 63u) / 127u);
        ui_str_append(out, "%");
        break;
    case K_CENTS: {
        int c = ((int)v - 64) * 25;
        c >>= 5;
        put_signed(out, c);
        ui_str_append(out, "c");
        break;
    }
    case K_HZ:
        fmt_hz_knob(v, out);
        break;
    case K_MS: {
        u32 sc = kn->ms_scale ? kn->ms_scale : 124u;
        u32 ms = (u32)v * (u32)v * sc / 1000u;
        put_ms(out, ms);
        break;
    }
    case K_Q:
        put_tenths(out, 7u + (((u32)v * 73u) >> 7));
        break;
    case K_TENTHS:
        put_tenths(out, ((u32)v * 80u) / 127u);
        break;
    case K_SIGNED:
        put_signed(out, (int)v - 64);
        break;
    case K_ENUM:
        if (kn->names && v <= kn->maxv) {
            ui_str_copy(out, kn->names[v]);
        }
        break;
    case K_ONOFF:
        ui_str_copy(out, v ? "ON" : "OFF");
        break;
    case K_NOTE:
        put_note(out, v);
        break;
    case K_SEC:
        put_u(out, v);
        ui_str_append(out, "s");
        break;
    case K_LFORATE:
        ui_str_copy(out, LFOR_N[(v >> 4) & 7u]);
        break;
    default:
        put_u(out, v);
        break;
    }
}