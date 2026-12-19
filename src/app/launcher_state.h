/* Shared launcher screen state and key constants. */
#ifndef LAUNCHER_STATE_H
#define LAUNCHER_STATE_H

#include "core/stock.h"
#include "preset_file.h"
#include "synth_factory_presets.h"

#define KEY_UP 17u
#define KEY_RIGHT 18u
#define KEY_OK 23u
#define KEY_LEFT 24u
#define KEY_DOWN 25u
#define KEY_CLR 30u
#define KEY_SELR 9u
#define KEY_EDIT 28u
#define KEY_FUNC 19u
#define KEY_VPRESS 4u
#define KEY_HOME 27u
#define KEY_STOP 29u
#define KEY_ENC_A 1u
#define KEY_ENC_C 2u
#define KEY_DELETE 32u
#define KEY_CANCEL 33u
#define ENC_VALUE 4

#define CHICKEN_BUILD "R37"

enum {
    S_MENU = 0, S_INFO, S_SYNTH, S_SMF, S_NAME, S_ASK, S_DIAG, S_KIT, S_KITCFG,
    S_RES9, S_WAV, S_CORNER, S_SKIP, S_SLICE, S_BOUNCE, S_UTIL, S_GEN
};
enum { ROW_SYNTH = 0, ROW_SMF, ROW_UTIL, ROW_GEN, ROW_KIT, ROW_SKIP, ROW_BOUNCE, ROW_INFO, ROW_LAST, MENU_N };

enum { CONFIRM_NONE = 0, CONFIRM_SAVE, CONFIRM_DELETE };
#define EP_ROWS (UI_PRESET_COUNT + PF_SLOTS)

extern u32 magic;
extern u32 consumed;
extern u8 state;
extern u8 menu_row;
extern u8 tab;
extern u8 sub;
extern u8 name_owner;
extern u8 pr_name[9];
extern u8 pr_ncur;
extern u8 kit_scale, kit_root, kit_oct, kit_row, kit_dirty, kit_chord, kit_src, kit_slice;
extern u8 ct_row, ct_amt, ct_dst, ct_undo;
extern ms_config_t ct_prev;
extern uint32_t ct_seed;
extern u8 pr_row, pr_confirm;
extern u8 ep_row;
extern u8 rst_state;
extern u8 func_held;
extern char line[32];
extern Point pt;

extern u32 pad_hits, pad_b4, pad_a6, pad_note, pad_msg[8];
extern u32 aud_peak;
extern u32 key_hits, key_kind, key_lo, key_hi;
extern u32 body_n, draw_n, enter_n, leave_n;
extern u32 self_seen, vt_seen, child_seen;

void launcher_text(void *canvas, const char *s, int x, int y, int grey);
void clear_oled(void);
#define LINE_END (line + sizeof line - 1u)

void do_action(u8 act);
void menu_key(u32 bit);

int on_engine_presets(void);
void draw_preset(void *canvas);
void draw_engine_presets(void *canvas);
void preset_key(u32 bit, u8 rst);
void ep_key(u32 bit);
void pr_enter(void);
void ep_enter(void);
void reset_synth(void);

void draw_kit(void *canvas);
void draw_kitcfg(void *canvas);
void draw_wav(void *canvas);
void kitcfg_enter(void);
void kitcfg_key(u32 bit);
void wav_key(u32 bit);
void slice_key(u32 bit);
void start_kit(void);

void draw_util(void *canvas);
void util_key(u32 bit);
void util_enter(void);
void draw_gen(void *canvas);
void gen_key(u32 bit);
void gen_enter(void);
void gen_value(int delta);

void draw_smf(void *canvas);
void smf_key(u32 bit);

void draw_corner(void *canvas);
void ct_enter(void);
void ct_key(u32 bit);

void draw_skip(void *canvas);
void skip_key(u32 bit);

void draw_bounce(void *canvas);
void bounce_key(u32 bit);

#ifdef DIAGNOSTIC_DEBUG
void draw_diag(void *canvas);
extern int enc_last, enc_d;
#endif

void draw_ask(void *canvas);
void ask_key(u32 bit);

void ui_synth_screen_key(u32 bit);
void ui_synth_value_turn(int delta);

#endif