/* SMF UTIL screen: TRIM and APPEND on .mid files from Pool/SMF. */
#include "launcher_state.h"
#include "name_edit.h"

#include "core/str.h"
#include "smf_util.h"
#include "ui_gfx.h"
#include "ui_list.h"
#include "ui_style.h"
#include "ui_synth.h"

#define UT_ROWS 6u
/* ut_page: the screen's three steps. */
enum { UT_PAGE_MODE, UT_PAGE_PICK, UT_PAGE_EDIT };

static u8 ut_page, ut_mode;
/* UT_PAGE_EDIT: edit the picked file. SHIFT acts at once on each key; FLIP picks one of three, OK applies; HUM edits knobs, OK applies. */
static int sh_semis, sh_ticks;
static u8 fl_pick;
static u8 hm_vel = 4, hm_time = 3, hm_gate = 3, hm_field;
static u16 hm_seed = 1;
#define HM_N 4u
#define SIXTEENTH 18

void util_enter(void)
{
    ut_page = UT_PAGE_MODE;
    su_status[0] = 0;
    state = S_UTIL;
}

static void num_text(char *dst, unsigned v)
{
    unsigned d = 1;

    while (dst[0]) {
        dst++;
    }
    while (v / d >= 10u) {
        d *= 10u;
    }
    for (; d; d /= 10u) {
        *dst++ = (char)('0' + (v / d) % 10u);
    }
    *dst = 0;
}

static void start_name(void)
{
    su_back = S_UTIL;
    name_owner = NAME_OWNER_SMF_PART;
    su_name_default();
    name_edit_bind(su_name, &su_ncur, 1);
    state = S_NAME;
}

static void hm_change(int d)
{
    int v;

    if (hm_field == 3u) {
        v = (int)hm_seed + d;
        hm_seed = (u16)(v < 1 ? 1 : (v > 65535 ? 65535 : v));
        return;
    }
    {
        u8 *p = hm_field == 0u ? &hm_vel : hm_field == 1u ? &hm_time : &hm_gate;

        v = (int)*p + d;
        *p = (u8)(v < 0 ? 0 : (v > 10 ? 10 : v));
    }
}

static void edit_key(u32 bit)
{
    if (bit == KEY_CLR) {
        ut_page = UT_PAGE_PICK;
        su_status[0] = 0;
        su_begin(ut_mode);
        return;
    }
    if (ut_mode == SU_SHIFT) {
        int ds = bit == KEY_UP ? 1 : bit == KEY_DOWN ? -1 : 0;
        int dt = bit == KEY_RIGHT ? SIXTEENTH : bit == KEY_LEFT ? -SIXTEENTH : 0;

        if (ds || dt) {
            if (su_shift(ds, dt) == 0) {
                sh_semis += ds;
                sh_ticks += dt;
            }
        } else if (bit == KEY_OK) {
            start_name();
        }
    } else if (ut_mode == SU_FLIP) {
        if (bit == KEY_UP || bit == KEY_LEFT) {
            fl_pick = (u8)(fl_pick ? fl_pick - 1u : SU_FL_N - 1u);
        } else if (bit == KEY_DOWN || bit == KEY_RIGHT) {
            fl_pick = (u8)((fl_pick + 1u) % SU_FL_N);
        } else if (bit == KEY_OK) {
            if (su_flip(fl_pick) == 0) {
                start_name();
            }
        }
    } else {
        if (bit == KEY_UP) {
            hm_field = (u8)(hm_field ? hm_field - 1u : HM_N - 1u);
        } else if (bit == KEY_DOWN) {
            hm_field = (u8)((hm_field + 1u) % HM_N);
        } else if (bit == KEY_LEFT) {
            hm_change(-1);
        } else if (bit == KEY_RIGHT) {
            hm_change(1);
        } else if (bit == KEY_OK) {
            if (su_humanise(hm_vel, hm_time, hm_gate, hm_seed) == 0) {
                start_name();
            }
        }
    }
}

void draw_util(void *canvas)
{
    u32 n, cur, i, first;

    if (ut_page == UT_PAGE_MODE) {
        static const char *const NAME[SU_MODES] = {"TRIM", "APPEND", "SHIFT", "FLIP", "HUMANISE"};
        static const char *const INFO[SU_MODES] = {"TRIM EDGE RESTS", "JOIN TWO FILES",
                                                   "PITCH UP/DN TIME L/R", "REVERSE TIME / PITCH",
                                                   "VEL + MICRO TIMING"};

        ui_chrome(canvas, launcher_text, "SMF UTIL", "OK:OPEN");
        for (i = 0; i < SU_MODES; i++) {
            ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                             i == ut_mode, 5, NAME[i]);
        }
        ui_text(launcher_text, canvas, INFO[ut_mode], 4, 82, G_DIM);
        ui_text(launcher_text, canvas, su_status, 4, 90, G_HI);
        ui_text(launcher_text, canvas, "CLR:BACK", 4, 101, G_DIM);
        return;
    }
    if (ut_page == UT_PAGE_EDIT) {
        static const char *const HL[HM_N] = {"VEL", "TIME", "GATE", "SEED"};

        if (ut_mode == SU_HUM) {
            ui_chrome(canvas, launcher_text, "HUMANISE", "OK:HUM");
            for (i = 0; i < HM_N; i++) {
                unsigned v = i == 0 ? hm_vel : i == 1 ? hm_time : i == 2 ? hm_gate : hm_seed;

                line[0] = 0;
                str_append_n(line, HL[i], 6u);
                str_append_n(line, "  ", 2u);
                num_text(line, v);
                ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                                 i == hm_field, 5, line);
            }
            ui_text(launcher_text, canvas, "L/R:CHANGE", 4, 90, G_DIM);
        } else if (ut_mode == SU_SHIFT) {
            ui_chrome(canvas, launcher_text, "SHIFT", "OK:NAME");
            line[0] = 0;
            str_append_n(line, "PITCH ", 6u);
            if (sh_semis < 0) {
                str_append_n(line, "-", 1u);
            }
            num_text(line, (unsigned)(sh_semis < 0 ? -sh_semis : sh_semis));
            ui_text(launcher_text, canvas, line, 4, 30, G_HI);
            line[0] = 0;
            str_append_n(line, "TIME  ", 6u);
            if (sh_ticks < 0) {
                str_append_n(line, "-", 1u);
            }
            num_text(line, (unsigned)((sh_ticks < 0 ? -sh_ticks : sh_ticks) / SIXTEENTH));
            str_append_n(line, "/16", 3u);
            ui_text(launcher_text, canvas, line, 4, 44, G_HI);
            ui_text(launcher_text, canvas, "UP/DN:SEMI L/R:1/16", 4, 66, G_DIM);
        } else {
            static const char *const FL[SU_FL_N] = {"TIME (L/R)", "PITCH (UP/DN)", "BOTH"};

            ui_chrome(canvas, launcher_text, "FLIP", "OK:FLIP");
            for (i = 0; i < SU_FL_N; i++) {
                ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                                 i == fl_pick, 5, FL[i]);
            }
        }
        ui_text(launcher_text, canvas, su_status, 4, 78, G_HI);
        ui_text(launcher_text, canvas, "CLR:BACK", 4, 101, G_DIM);
        return;
    }
    n = su_count();
    cur = su_cursor();
    first = cur >= UT_ROWS ? cur - (UT_ROWS - 1u) : 0u;
    ui_chrome(canvas, launcher_text,
              ut_mode == SU_TRIM ? "TRIM: PICK"
              : ut_mode == SU_APPEND ? (su_picked() ? "APPEND: NEXT" : "APPEND: FIRST")
              : ut_mode == SU_SHIFT ? "SHIFT: PICK"
              : ut_mode == SU_FLIP ? "FLIP: PICK" : "HUMANISE: PICK",
              ut_mode == SU_TRIM ? "OK:TRIM"
              : ut_mode == SU_APPEND ? "OK:APPEND" : "OK:PICK");
    for (i = 0; i < UT_ROWS && first + i < n; i++) {
        line[0] = 0;
        str_append_n(line, su_name_at(first + i), 20u);
        ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                         first + i == cur, 5, line);
    }
    ui_text(launcher_text, canvas, su_status, 4, 90, G_HI);
    ui_text(launcher_text, canvas, "CLR:UP/BACK", 4, 101, G_DIM);
}

void util_key(u32 bit)
{
    if (ut_page == UT_PAGE_MODE) {
        if (bit == KEY_UP || bit == KEY_DOWN) {
            ut_mode = (u8)(bit == KEY_UP ? (ut_mode ? ut_mode - 1u : SU_MODES - 1u) : (ut_mode + 1u) % SU_MODES);
        } else if (bit == KEY_OK) {
            su_begin(ut_mode);
            ut_page = UT_PAGE_PICK;
        } else if (bit == KEY_CLR) {
            state = S_MENU;
        }
        return;
    }
    if (ut_page == UT_PAGE_EDIT) {
        edit_key(bit);
        return;
    }
    if (bit == KEY_UP) {
        su_move(-1);
    } else if (bit == KEY_DOWN) {
        su_move(1);
    } else if (bit == KEY_OK) {
        if (su_pick()) {
            if (ut_mode >= SU_SHIFT) {
                sh_semis = sh_ticks = 0;
                ut_page = UT_PAGE_EDIT;
            } else {
                start_name();
            }
        }
    } else if (bit == KEY_CLR) {
        if (!su_up()) { /* at the top folder: back to the modes */
            ut_page = UT_PAGE_MODE;
            su_status[0] = 0;
        }
    }
}
