/* Stock SmplTrek 3.2.174 RAM addresses and firmware call pointers. */
#ifndef CHICKEN_STOCK_H
#define CHICKEN_STOCK_H

#include "core/types.h"

typedef struct { int x; int y; } Point;

typedef void (*cache_wbinv_fn)(u32 addr, u32 size, u32 type, int wait);
typedef void (*cache_wb_fn)(const void *addr, u32 size, u32 type, int wait);
typedef void (*cache_fn)(u32 addr, u32 size, u32 type, int wait);
typedef void (*draw_text_fn)(void *canvas, const char *text, const Point *pos,
                              int grey, int mode);
typedef void (*text_fn)(void *canvas, const char *text, const Point *pos,
                        int grey, int mode);
typedef void (*draw_fn)(void *self, void *canvas);
typedef int (*key_fn)(void *self, void *ev);
typedef void *(*file_open_fn)(const char *path, u32 mode);
typedef u32 (*file_read_fn)(void *fil, void *buf, u32 *count);
typedef u32 (*file_write_fn)(void *fil, const void *buf, u32 *count);
typedef u32 (*file_close_fn)(void *fil);
typedef u32 (*file_lseek_fn)(void *fil, u32 offset);
typedef u32 (*file_sync_fn)(void *fil);
typedef u32 (*file_unlink_fn)(const char *path);
typedef u32 (*file_mkdir_fn)(const char *path);
typedef u32 (*file_rename_fn)(const char *from, const char *to);
typedef u32 (*file_rw_fn)(void *fil, void *buf, u32 *count);
typedef u32 (*fil_fn)(void *fil);
typedef u32 (*path_fn)(const char *path);
typedef u32 (*file_size_fn)(void *fil);
typedef void (*pad_rgb_fn)(int pad, int r, int g, int b);
typedef void (*render_fn)(void *out);
typedef void *(*malloc_fn)(u32 n);
typedef u32 (*opendir_fn)(void *dir, const char *path);
typedef u32 (*readdir_fn)(void *dir, void *info);
typedef u32 (*closedir_fn)(void *dir);
typedef void (*fx_process_fn)(void *self, void *in, void *out, void *key);

#define SCALE_ADDR      0xC13CF69Cu
#define STOCK_SCALES    ((const u8 (*)[12])0xC16BC9B0u)
#define KEY_ADDR        0xC13CF6A0u
#define STOCK_OCT_ADDR  0xC13CF6A4u

#define FILE_OPEN_ADDR  0xC1602B88u
#define FILE_WRITE_ADDR 0xC1602AE0u
#define FILE_CLOSE_ADDR 0xC1602B0Cu
#define FILE_UNLINK_ADDR 0xC1602A7Cu
#define FILE_MKDIR_ADDR 0xC1602B04u

#define SMF_SLOT43_STOCK 0xC15D6B18u
#define SMF_SLOT44_STOCK 0xC15D6A00u
#define SMF_TICK_ADDR    0xC1500CE4u

#define CACHE_WBINV ((cache_wbinv_fn)0xC16ACA00u)
#define CACHE_WB    ((cache_wb_fn)0xC16ACA20u)
#define DRAW_TEXT   ((draw_text_fn)0xC166F4E0u)
#define PAD_RGB_SET ((pad_rgb_fn)0xC15F3068u)

#define FILE_OPEN   ((file_open_fn)FILE_OPEN_ADDR)
#define FILE_READ   ((file_read_fn)0xC1602B80u)
#define FILE_WRITE  ((file_write_fn)FILE_WRITE_ADDR)
#define FILE_CLOSE  ((file_close_fn)FILE_CLOSE_ADDR)
#define FILE_LSEEK  ((file_lseek_fn)0xC1602B74u)
#define FILE_SYNC   ((file_sync_fn)0xC1602B64u)
#define FILE_UNLINK ((file_unlink_fn)FILE_UNLINK_ADDR)
#define FILE_MKDIR  ((file_mkdir_fn)FILE_MKDIR_ADDR)
#define FILE_RENAME ((file_rename_fn)0xC1602A84u)
#define FILE_SIZE   ((file_size_fn)0xC1602B6Cu)

#define ORIG_TITLE  ((draw_fn)0xC1666DA0u)
#define ORIG_BODY   ((draw_fn)0xC1666DB4u)
#define ORIG_KEY    ((key_fn)0xC1667100u)

#define GET_TEMPO_X10 ((int (*)(void))0xC1611428u)

#define RENDER_CB        (*(volatile render_fn *)0xC16F36A8u)
#define BIOS_MALLOC      ((malloc_fn)0xC169C6C0u)
#define SEQ_STATE        (*(volatile u32 *)0xC1500C88u)

#define F_OPENDIR  ((opendir_fn)0xC150A5E0u)
#define F_READDIR  ((readdir_fn)0xC1509EA8u)
#define F_CLOSEDIR ((closedir_fn)0xC150CD60u)

#define SEND_RACK 0xC14C421Cu

/* Payload placement (see payload.ld) and its linker sections */
#define PAYLOAD_BASE        0xC3F00000u
/* flushed range = CODE 0x80000 + loaded RAM 0x20000 of payload.ld (keep in sync) */
#define PAYLOAD_CACHE_BYTES 0xA0000u
#define CACHE_TYPE_ALL      0x7fffu
#define SEC_DATA __attribute__((section(".data")))
#define SEC_SMF  __attribute__((section(".smfdata")))
#define SEC_BIG  __attribute__((section(".bigdata")))
#define SEC_WV   __attribute__((section(".wvdata"))) /* RAM, not loaded: rebuilt at note start */
#define SEC_FAR  __attribute__((section(".far")))

/* Valid OS pointer range (DDR): anything below OS_RAM_BASE is not an OS object */
#define OS_RAM_BASE    0xC0000000u
#define OS_RAM_END     0xC8000000u

/* Sequencer / mixer / scene state and calls (stock OS). */
#define REG32(a)       (*(volatile u32 *)(a))
#define SCENE_PLAY     ((void (*)(int, int))0xC15728E8u)
#define STOP_ALL       ((void (*)(int))0xC15713A0u)
#define SET_MUTE       ((void (*)(int, int))0xC154D4A0u)
#define SCENE_TICKS    REG32(0xC1500CD0u)
#define CURSOR_TRACK   REG32(0xC1503808u)
#define CURSOR_SCENE   REG32(0xC150380Cu)
#define METRONOME      REG32(0xC14FACB0u)
#define CLOCK_MS       REG32(0xC16F3EE4u)
#define NOISE_SRC2     REG32(0xC1500CF4u)
#define SEQ_PTR        (*(const unsigned char *const volatile *)0xC14ECC94u)
#define TRACK_TYPE     ((const volatile u32 *)0xC16ED768u)
#define DRUM_NAMES     ((const volatile unsigned char *)0xC1501750u)
#define INST_NAMES     ((const volatile unsigned char *)0xC15017A0u)
#define CLIP_REC_ADDR  0xC143A6E8u
#define CLIP_REC       ((const volatile unsigned char *)CLIP_REC_ADDR)
#define LOOP_CLIP      0xC13DAF08u /* [START][END] frames per track and scene */
/* mute-byte blocks per track type, 52 bytes a track */
#define MUTE_LOOP      0xC14F7BA8u
#define MUTE_SHOT      0xC14F7FB8u
#define MUTE_INST      0xC14F79A0u
#define MUTE_DRUM      0xC14F7798u
#define MUTE_MIDI      0xC14F7DB0u
#define GFX_FB_ADDR    0xC14B8400u
/* OLED frame buffer: 128x128, 4 bits a pixel */
#define GFX_FB_WIDTH   128u
#define GFX_FB_HEIGHT  128u
#define GFX_FB_BYTES   (GFX_FB_WIDTH * GFX_FB_HEIGHT / 2u)

/* Performance pads and their LED levels for PAD_RGB_SET(pad, r, g, b) */
#define SMPLTREK_PAD_COUNT   15u
#define PAD_RGB_TURN_OFF     0
#define PAD_RGB_TURN_ON      2 /* idle: dim blue */
#define PAD_RGB_HIT          6 /* held: green */

/* "our state is initialised" marker; RAM is junk until the first entry */
#define CHICKEN_INIT_MAGIC   0x4D53524Fu

/* Front-panel key codes (ev->key) and the VALUE encoder index */
#define KEY_UP 17u
#define KEY_RIGHT 18u
#define KEY_OK 23u
#define KEY_LEFT 24u
#define KEY_DOWN 25u
#define KEY_CLR 30u
#define KEY_SELL 8u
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

/* FILE_OPEN modes */
#define FS_MODE_READ   1u    /* existing file only; NULL when missing */
#define FS_MODE_APPEND 0x32u /* create/append write */

/* FatFs FILINFO field offsets and attribute bits */
#define FI_ATTR    8u
#define FI_NAME    22u
#define AM_HID_SYS 0x06u
#define AM_DIR     0x10u


#endif