/* Definitions for launcher_state.h globals. */
#include "launcher_state.h"
#include "core/str.h"
#include "core/stock.h"
#include "macro_synth.h"
#include "synth_factory_presets.h"
#include "preset_file.h"

u32 magic;
u32 consumed;
u8 state;
u8 menu_row;
u8 tab;
u8 sub;
u8 name_owner;
u8 pr_name[9], pr_ncur;
u8 kit_scale, kit_root, kit_oct, kit_row, kit_dirty, kit_chord, kit_src, kit_slice;
u8 ct_row, ct_amt, ct_dst, ct_undo;
ms_config_t ct_prev;
uint32_t ct_seed;
u8 pr_row, pr_confirm;
u8 ep_row;
u8 rst_state;
u8 func_held;
char line[32];
Point pt;

u32 pad_hits, pad_b4, pad_a6, pad_note, pad_msg[8];
u32 aud_peak;
u32 key_hits, key_kind, key_lo, key_hi;
u32 body_n, draw_n, enter_n, leave_n;
u32 self_seen, vt_seen, child_seen;

#ifdef DIAGNOSTIC_DEBUG
int enc_last = -1, enc_d;
#endif

void launcher_text(void *canvas, const char *s, int x, int y, int grey)
{
    pt.x = x;
    pt.y = y;
    DRAW_TEXT(canvas, s, &pt, grey, 1);
}

void clear_oled(void)
{
    u32 *p = (u32 *)GFX_FB_ADDR;
    u32 i;

    for (i = 0; i < GFX_FB_BYTES / sizeof *p; i++) {
        p[i] = 0;
    }
}

void do_action(u8 act)
{
    if (act == ACT_NONE || ms_render.state == MS_R_RENDERING) {
        return;
    } else if (act == ACT_RENDER) {
        name_owner = NAME_OWNER_SYNTH;
        ms_render_begin(&ms_cfg);
        if (ms_render.state == MS_R_OVERWRITE_ASK) {
            state = S_ASK;
        }
    }
}