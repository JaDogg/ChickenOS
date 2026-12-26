/* SMF GEN screen: pick the settings of one part, make it, name it, write it to Pool/SMF. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/str.h"
#include "smf_gen.h"
#include "smf_util.h"
#include "ui_gfx.h"
#include "ui_list.h"
#include "ui_style.h"
#include "ui_synth.h"

enum { F_PART, F_STYLE, F_ROOT, F_SCALE, F_PROG, F_BARS, F_DENS, F_BPM, F_VEL, F_TIME, F_GATE, F_SEED, F_N };
#define G_ROWS 6u

static GenCfg cfg;
static u8 field, inited;

void gen_enter(void)
{
    if (!inited) {
        gen_defaults(&cfg);
        inited = 1;
    }
    su_status[0] = 0;
    state = S_GEN;
}

static void num(char *dst, unsigned v)
{
    unsigned d = 1;

    while (v / d >= 10u) {
        d *= 10u;
    }
    for (; d; d /= 10u) {
        *dst++ = (char)('0' + (v / d) % 10u);
    }
    *dst = 0;
}

static void field_text(u32 f, char *out)
{
    static const char *const LAB[F_N] = {"PART", "STYLE", "ROOT", "SCALE", "PROG", "BARS",
                                         "DENS", "BPM", "VEL", "TIME", "GATE", "SEED"};
    char v[12];
    u32 n;
    const char *s = v;

    switch (f) {
    case F_PART: s = gen_part_name(cfg.part); break;
    case F_STYLE: s = gen_style_name(cfg.part, cfg.style); break;
    case F_ROOT: s = gen_root_name(cfg.root); break;
    case F_SCALE: s = gen_scale_name(cfg.scale); break;
    case F_PROG: s = gen_prog_name(cfg.prog); break;
    case F_BARS: num(v, cfg.bars); break;
    case F_DENS: num(v, cfg.density); break;
    case F_BPM: num(v, cfg.tempo_x10 / 10u); break;
    case F_VEL: num(v, cfg.hum_vel); break;
    case F_TIME: num(v, cfg.hum_time); break;
    case F_GATE: num(v, cfg.hum_gate); break;
    default: num(v, cfg.seed); break;
    }
    out[0] = 0;
    str_append_n(out, LAB[f], 6u);
    for (n = 0; out[n]; n++) {
    }
    while (n < 7u) {
        out[n++] = ' ';
    }
    out[n] = 0;
    str_append_n(out, s, 12u);
}

void draw_gen(void *canvas)
{
    u32 i, first = field >= G_ROWS ? field - (G_ROWS - 1u) : 0u;

    ui_chrome(canvas, launcher_text, "SMF GEN", "OK:MAKE");
    for (i = 0; i < G_ROWS && first + i < F_N; i++) {
        field_text(first + i, line);
        ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                         first + i == field, 5, line);
    }
    ui_text(launcher_text, canvas, su_status, 4, 90, G_HI);
    ui_text(launcher_text, canvas, "L/R:CHANGE  CLR:BACK", 4, 101, G_DIM);
}

static unsigned wrap(unsigned v, int d, unsigned n)
{
    return (v + (unsigned)(d > 0 ? 1 : (int)n - 1)) % n;
}

static unsigned stepn(unsigned v, int d, unsigned lo, unsigned hi, unsigned by)
{
    if (d > 0) {
        return hi - v > by ? v + by : hi;
    }
    return v - lo > by ? v - by : lo;
}

static unsigned step(unsigned v, int d, unsigned lo, unsigned hi)
{
    return stepn(v, d, lo, hi, 1u);
}

static void change_by(int d, unsigned by)
{
    switch (field) {
    case F_PART: cfg.part = (u8)wrap(cfg.part, d, GP_N); cfg.style = 0; break;
    case F_STYLE:
        if (cfg.part == GP_CHORDS) {
            cfg.style = (u8)wrap(cfg.style, d, GS_CHORD_N);
        } else if (cfg.part == GP_BASS) {
            cfg.style = (u8)wrap(cfg.style, d, GB_N);
        } else if (cfg.part == GP_SUPPORT) {
            cfg.style = (u8)wrap(cfg.style, d, GU_N);
        }
        break;
    case F_ROOT: cfg.root = (u8)wrap(cfg.root, d, 12u); break;
    case F_SCALE: cfg.scale = (u8)wrap(cfg.scale, d, GEN_SCALES); break;
    case F_PROG: cfg.prog = (u8)wrap(cfg.prog, d, GEN_PROGS); break;
    case F_BARS: cfg.bars = (u8)(d > 0 ? (cfg.bars >= 4u ? 8u : 4u) : (cfg.bars > 4u ? 4u : 2u)); break;
    case F_DENS: cfg.density = (u8)step(cfg.density, d, 1u, 4u); break;
    case F_BPM: cfg.tempo_x10 = step(cfg.tempo_x10 / 10u, d, 40u, 240u) * 10u; break;
    case F_VEL: cfg.hum_vel = (u8)step(cfg.hum_vel, d, 0u, 10u); break;
    case F_TIME: cfg.hum_time = (u8)step(cfg.hum_time, d, 0u, 10u); break;
    case F_GATE: cfg.hum_gate = (u8)step(cfg.hum_gate, d, 0u, 10u); break;
    default: cfg.seed = (u16)stepn(cfg.seed, d, 1u, 65535u, by); break;
    }
}

static void change(int d)
{
    change_by(d, 1u);
}

/* VALUE knob changes the selected field, same as LEFT / RIGHT. */
void gen_value(int delta)
{
    int n = delta < 0 ? -delta : delta;

    if (n > 8) {
        n = 8;
    }
    while (n-- > 0) {
        change_by(delta < 0 ? -1 : 1, 10u);
    }
}

void gen_key(u32 bit)
{
    if (bit == KEY_UP) {
        field = (u8)(field ? field - 1u : F_N - 1u);
    } else if (bit == KEY_DOWN) {
        field = (u8)((field + 1u) % F_N);
    } else if (bit == KEY_LEFT) {
        change(-1);
    } else if (bit == KEY_RIGHT) {
        change(1);
    } else if (bit == KEY_OK) {
        if (su_gen(&cfg) == 0) {
            su_back = S_GEN;
            name_owner = NAME_OWNER_SMF_PART;
            su_name_gen(gen_part_name(cfg.part), cfg.seed);
            name_edit_bind(su_name, &su_ncur, 1);
            state = S_NAME;
        }
    } else if (bit == KEY_CLR) {
        state = S_MENU;
    }
}
