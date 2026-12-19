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

static u8 ut_page, ut_mode;

void util_enter(void)
{
    ut_page = 0;
    su_status[0] = 0;
    state = S_UTIL;
}

void draw_util(void *canvas)
{
    u32 n, cur, i, first;

    if (ut_page == 0u) {
        static const char *const NAME[2] = {"TRIM", "APPEND"};
        static const char *const INFO[2] = {"CUT LEADING/TRAILING RESTS", "JOIN TWO FILES END TO END"};

        ui_chrome(canvas, launcher_text, "SMF UTIL", "OK:OPEN");
        for (i = 0; i < 2u; i++) {
            ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                             i == ut_mode, 5, NAME[i]);
        }
        ui_text(launcher_text, canvas, INFO[ut_mode], 4, 60, G_DIM);
        ui_text(launcher_text, canvas, "OUR OWN .MID FILES ONLY", 4, 72, G_DIM);
        ui_text(launcher_text, canvas, su_status, 4, 90, G_HI);
        ui_text(launcher_text, canvas, "CLR:BACK", 4, 101, G_DIM);
        return;
    }
    n = su_count();
    cur = su_cursor();
    first = cur >= UT_ROWS ? cur - (UT_ROWS - 1u) : 0u;
    ui_chrome(canvas, launcher_text,
              ut_mode == SU_TRIM ? "TRIM: PICK" : (su_picked() ? "APPEND: NEXT" : "APPEND: FIRST"),
              "OK:PICK");
    for (i = 0; i < UT_ROWS && first + i < n; i++) {
        line[0] = 0;
        str_append_n(line, su_name_at(first + i), 20u);
        ui_list_pick_row(launcher_text, canvas, UI_PICK_FIRST_Y + (int)i * UI_LIST_ROW_STEP12,
                         first + i == cur, 5, line);
    }
    ui_text(launcher_text, canvas, su_status, 4, 90, G_HI);
    ui_text(launcher_text, canvas, "CLR:BACK", 4, 101, G_DIM);
}

void util_key(u32 bit)
{
    if (ut_page == 0u) {
        if (bit == KEY_UP || bit == KEY_DOWN) {
            ut_mode ^= 1u;
        } else if (bit == KEY_OK) {
            su_begin(ut_mode);
            ut_page = 1;
        } else if (bit == KEY_CLR) {
            state = S_MENU;
        }
        return;
    }
    if (bit == KEY_UP) {
        su_move(-1);
    } else if (bit == KEY_DOWN) {
        su_move(1);
    } else if (bit == KEY_OK) {
        if (su_pick()) {
            su_back = S_UTIL;
            name_owner = 8;
            su_name_default();
            name_edit_bind(su_name, &su_ncur, 1);
            ut_page = 0;
            state = S_NAME;
        }
    } else if (bit == KEY_CLR) {
        ut_page = 0;
        su_status[0] = 0;
    }
}
