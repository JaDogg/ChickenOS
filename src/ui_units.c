#include "ui_units.h"

char *ui_u2a(char *s, unsigned n)
{
    char rev[10];
    unsigned i = 0;

    if (n == 0) {
        s[0] = '0';
        s[1] = '\0';
        return s + 1;
    }
    while (n) {
        rev[i++] = (char)('0' + (n % 10));
        n /= 10;
    }
    while (i) {
        *s++ = rev[--i];
    }
    *s = '\0';
    return s;
}

char *ui_d1(char *s, unsigned tenths)
{
    s = ui_u2a(s, tenths / 10);
    *s++ = '.';
    *s++ = (char)('0' + (tenths % 10));
    *s = '\0';
    return s;
}

void fmt_hz(char *s, unsigned hz)
{
    if (hz < 1000) {
        ui_u2a(s, hz);
    } else if (hz < 10000) {
        s = ui_d1(s, hz / 100);
        *s++ = 'k';
        *s = '\0';
    } else {
        s = ui_u2a(s, (hz + 500) / 1000);
        *s++ = 'k';
        *s = '\0';
    }
}

void fmt_ms(char *s, unsigned ms)
{
    if (ms < 100) {
        s = ui_u2a(s, ms);
        *s++ = 'm';
        *s++ = 's';
        *s = '\0';
    } else if (ms < 1000) {
        s = ui_u2a(s, ms);
        *s++ = 'm';
        *s = '\0';
    } else if (ms < 10000) {
        s = ui_d1(s, ms / 100);
        *s++ = 's';
        *s = '\0';
    } else {
        s = ui_u2a(s, ms / 1000);
        *s++ = 's';
        *s = '\0';
    }
}

void fmt_pct(char *s, unsigned v127)
{
    s = ui_u2a(s, (v127 * 100 + 63) / 127);
    *s++ = '%';
    *s = '\0';
}

void fmt_signed(char *s, int v, char unit)
{
    unsigned u;

    if (v > 0) {
        *s++ = '+';
        u = (unsigned)v;
    } else if (v < 0) {
        *s++ = '-';
        u = (unsigned)(-v);
    } else {
        s[0] = '0';
        s[1] = '\0';
        return;
    }
    s = ui_u2a(s, u);
    if (unit != 0) {
        *s++ = unit;
    }
    *s = '\0';
}

void fmt_note(char *s, unsigned n)
{
    static const char *const names[] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
    };
    int octave = (int)(n / 12) - 1;
    const char *name = names[n % 12];
    char c;

    while ((c = *name++) != '\0') {
        *s++ = c;
    }
    if (octave < 0) {
        *s++ = '-';
        s = ui_u2a(s, (unsigned)(-octave));
    } else {
        s = ui_u2a(s, (unsigned)octave);
    }
    *s = '\0';
}