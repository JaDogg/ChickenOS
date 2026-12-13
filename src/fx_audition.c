/* Wrap active send FX process (+8) then ms_audition_mix into the out block. */
#include <stddef.h>

#include "fx_audition.h"
#include "macro_synth.h"

#define SEND_RACK       0xC14C421Cu
#define FX_VT_WORDS     16u
#define SIDECHAIN_INDEX 10u
#define FALLBACK_INDEX  6u

typedef void (*fx_process_fn)(void *self, void *in, void *out, void *key);

static u32 fx_vt_copy[FX_VT_WORDS] __attribute__((section(".data")));
static fx_process_fn fx_orig_process __attribute__((section(".data")));

u32 fx_audition_installed __attribute__((section(".data")));
static u32 fx_orig_vt __attribute__((section(".data")));
u32 fx_audition_obj __attribute__((section(".data")));
u32 fx_audition_slot __attribute__((section(".data")));
u32 fx_audition_hits __attribute__((section(".data")));
u32 fx_audition_why __attribute__((section(".data"))); /* last install result: 0 ok, 1 rack off, 2 bad idx, 3 bad obj, 4 bad vt, 5 bad fn */
u32 fx_audition_active __attribute__((section(".data")));
u32 fx_audition_try __attribute__((section(".data")));

u32 fx_audition_saved_on __attribute__((section(".data")));
u32 fx_audition_saved __attribute__((section(".data"))); /* 0 = untouched, else prior rack index + 1 */

static u32 read_w(const volatile u32 *p)
{
    return *p;
}

void fx_audition_wrapped_process(void *self, void *in, void *out, void *key)
{
    u8 *blk;
    u32 frames;

    fx_orig_process(self, in, out, key);
    fx_audition_hits++;
    if (out == 0) {
        return;
    }
    blk = (u8 *)out;
    frames = read_w((const volatile u32 *)(blk + 4));
    if (frames == 0u || frames > 128u) {
        frames = 128u;
    }
    ms_audition_mix((float *)(blk + 16), (float *)(blk + 528), frames);
}

void fx_audition_install(void)
{
    u32 active;
    u32 on;
    u32 obj;
    u32 orig_vt;
    u32 i;
    volatile u32 *obj_vt;

    fx_audition_try++;
    active = read_w((const volatile u32 *)SEND_RACK);
    on = read_w((const volatile u32 *)(SEND_RACK + 4u));
    fx_audition_active = active;
    if (fx_audition_installed != 0u) {
        /* still wrapped on the current active effect? */
        if (active <= 10u && read_w((const volatile u32 *)(SEND_RACK + 8u + 4u * active)) == fx_audition_obj &&
            read_w((const volatile u32 *)fx_audition_obj) == (u32)(uintptr_t)fx_vt_copy) {
            return;
        }
        fx_audition_installed = 0u; /* rack changed: wrap the new active effect */
    }
    if (on == 0u || active == SIDECHAIN_INDEX) {
        /* Send off / no send FX selected (hardware: no process fires, so
         * pads were silent). Borrow slot 6 + force send on while SYNTH is
         * open; fx_audition_restore() gives the user's setting back. */
        if (fx_audition_saved == 0u) {
            fx_audition_saved = active + 1u;
            fx_audition_saved_on = on;
        }
        *(volatile u32 *)SEND_RACK = FALLBACK_INDEX;
        *(volatile u32 *)(SEND_RACK + 4u) = 1u;
        active = FALLBACK_INDEX;
        fx_audition_active = active;
    }
    if (active > 10u) {
        fx_audition_why = 2u;
        return;
    }
    obj = read_w((const volatile u32 *)(SEND_RACK + 8u + 4u * active));
    if (obj < 0xC0000000u) {
        fx_audition_why = 3u;
        return;
    }
    orig_vt = read_w((const volatile u32 *)obj);
    if (orig_vt < 0xC0000000u) {
        fx_audition_why = 4u;
        return;
    }
    if (orig_vt == (u32)(uintptr_t)fx_vt_copy) {
        /* already wrapped (we re-entered after the rack index moved) */
        fx_audition_why = 0u;
        fx_audition_obj = obj;
        fx_audition_slot = active;
        fx_audition_installed = 1u;
        return;
    }
    fx_orig_vt = orig_vt;
    fx_orig_process = (fx_process_fn)read_w((const volatile u32 *)(orig_vt + 8u));
    if ((u32)(uintptr_t)fx_orig_process < 0xC0000000u) {
        fx_audition_why = 5u;
        return;
    }
    fx_audition_why = 0u;
    for (i = 0; i < FX_VT_WORDS; i++) {
        fx_vt_copy[i] = read_w((const volatile u32 *)(orig_vt + 4u * i));
    }
    fx_vt_copy[2] = (u32)(uintptr_t)fx_audition_wrapped_process;
    obj_vt = (volatile u32 *)obj;
    *obj_vt = (u32)(uintptr_t)fx_vt_copy;
    {
        typedef void (*cache_wbinv_fn)(u32 addr, u32 size, u32 type, int wait);
        cache_wbinv_fn flush = (cache_wbinv_fn)0xC16ACA00u;
        flush((u32)(uintptr_t)fx_vt_copy, FX_VT_WORDS * 4u, 0x7fffu, 1);
        flush(obj, 4u, 0x7fffu, 1);
    }
    fx_audition_obj = obj;
    fx_audition_slot = active;
    fx_audition_installed = 1u;
}
/* Leaving SYNTH: give the user's send-FX selection back. */
void fx_audition_restore(void)
{
    if (fx_audition_installed != 0u) {
        /* unwrap: the stock vtable goes back, EXTRA/etc run untouched */
        typedef void (*cache_wbinv_fn)(u32 addr, u32 size, u32 type, int wait);
        cache_wbinv_fn flush = (cache_wbinv_fn)0xC16ACA00u;
        if (read_w((const volatile u32 *)fx_audition_obj) == (u32)(uintptr_t)fx_vt_copy) {
            *(volatile u32 *)fx_audition_obj = fx_orig_vt;
            flush(fx_audition_obj, 4u, 0x7fffu, 1);
        }
        fx_audition_installed = 0u;
    }
    if (fx_audition_saved != 0u) {
        *(volatile u32 *)SEND_RACK = fx_audition_saved - 1u;
        *(volatile u32 *)(SEND_RACK + 4u) = fx_audition_saved_on;
        fx_audition_saved = 0u;
    }
}
