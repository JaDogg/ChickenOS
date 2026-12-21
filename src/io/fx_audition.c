/* Wrap active send FX process (+8) then ms_audition_mix into the out block. */
#include <stddef.h>

#include "fx_audition.h"
#include "core/stock.h"
#include "macro_synth.h"
#define FX_VT_WORDS     16u
#define SIDECHAIN_INDEX 10u
#define FALLBACK_INDEX  6u

typedef void (*fx_process_fn)(void *self, void *in, void *out, void *key);

static u32 fx_vt_copy[FX_VT_WORDS] SEC_DATA;
static fx_process_fn fx_orig_process SEC_DATA;

u32 fx_audition_installed SEC_DATA;
static u32 fx_orig_vt SEC_DATA;
u32 fx_audition_obj SEC_DATA;
u32 fx_audition_slot SEC_DATA;
u32 fx_audition_hits SEC_DATA;
u32 fx_audition_why SEC_DATA; /* last install result: 0 ok, 1 rack off, 2 bad idx, 3 bad obj, 4 bad vt, 5 bad fn */
u32 fx_audition_active SEC_DATA;
u32 fx_audition_try SEC_DATA;

u32 fx_audition_saved_on SEC_DATA;
u32 fx_audition_saved SEC_DATA; /* 0 = untouched, else prior rack index + 1 */

static u32 read_w(const volatile u32 *p)
{
    return *p;
}

static void unwrap_current(void)
{
    typedef void (*cache_wbinv_fn)(u32 addr, u32 size, u32 type, int wait);
    cache_wbinv_fn flush = CACHE_WBINV;

    if (fx_audition_installed != 0u && fx_audition_obj >= OS_RAM_BASE &&
        read_w((const volatile u32 *)fx_audition_obj) == (u32)(uintptr_t)fx_vt_copy) {
        *(volatile u32 *)fx_audition_obj = fx_orig_vt;
        flush(fx_audition_obj, 4u, 0x7fffu, 1);
    }
    fx_audition_installed = 0u;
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
        /* rack changed: unwrap the OLD object before fx_vt_copy is reused,
         * else it keeps dispatching through the new effect's vtable (C1). */
        unwrap_current();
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
    if (obj < OS_RAM_BASE) {
        fx_audition_why = 3u;
        return;
    }
    orig_vt = read_w((const volatile u32 *)obj);
    if (orig_vt < OS_RAM_BASE) {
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
    if ((u32)(uintptr_t)fx_orig_process < OS_RAM_BASE) {
        fx_audition_why = 5u;
        return;
    }
    fx_audition_why = 0u;
    for (i = 0; i < FX_VT_WORDS; i++) {
        fx_vt_copy[i] = read_w((const volatile u32 *)(orig_vt + 4u * i));
    }
    fx_vt_copy[2] = (u32)(uintptr_t)fx_audition_wrapped_process;
    obj_vt = (volatile u32 *)obj;
    {
        typedef void (*cache_wbinv_fn)(u32 addr, u32 size, u32 type, int wait);
        cache_wbinv_fn flush = CACHE_WBINV;
        /* flush the copy BEFORE publishing the pointer to it */
        flush((u32)(uintptr_t)fx_vt_copy, FX_VT_WORDS * 4u, 0x7fffu, 1);
        *obj_vt = (u32)(uintptr_t)fx_vt_copy;
        flush(obj, 4u, 0x7fffu, 1);
    }
    fx_audition_obj = obj;
    fx_audition_slot = active;
    fx_audition_installed = 1u;
}
/* Leaving SYNTH: give the user's send-FX selection back. */
void fx_audition_restore(void)
{
    /* unwrap: the stock vtable goes back, EXTRA/etc run untouched */
    unwrap_current();
    if (fx_audition_saved != 0u) {
        *(volatile u32 *)SEND_RACK = fx_audition_saved - 1u;
        *(volatile u32 *)(SEND_RACK + 4u) = fx_audition_saved_on;
        fx_audition_saved = 0u;
    }
}
