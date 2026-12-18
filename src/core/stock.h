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
#define G_CLOCK_TICKS    (*(volatile u32 *)0xC16F3EE4u)

#define F_OPENDIR  ((opendir_fn)0xC150A5E0u)
#define F_READDIR  ((readdir_fn)0xC1509EA8u)
#define F_CLOSEDIR ((closedir_fn)0xC150CD60u)

#define SEND_RACK 0xC14C421Cu

#endif