#ifndef UI_UNITS_H
#define UI_UNITS_H

void fmt_hz(char *s, unsigned hz);
void fmt_ms(char *s, unsigned ms);
void fmt_pct(char *s, unsigned v127);
void fmt_signed(char *s, int v, char unit);
void fmt_note(char *s, unsigned n);

#endif