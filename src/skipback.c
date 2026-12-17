/* Skipback. Taps g_audio_render_callback (no code patch): call the stock
 * render, then copy its output block into a ring. The ring comes from the
 * firmware heap on first start and is kept until power off. Stock rewrites
 * the pointer (e.g. after its audio export); sb_step() puts the tap back.
 * Statics are .data: the tap must never see unzeroed .far. */
#include "skipback.h"
#include "shared.h"
#include "smf.h"

typedef void (*render_fn)(void *out);
typedef void *(*malloc_fn)(u32 n);
typedef void (*cache_fn)(u32 addr, u32 size, u32 type, int wait);
typedef void *(*open_fn)(const char *path, u32 mode);
typedef u32 (*write_fn)(void *fil, const void *buf, u32 *count);
typedef u32 (*fil_fn)(void *fil);
typedef u32 (*path_fn)(const char *path);

#define RENDER_CB (*(volatile render_fn *)0xC16F36A8u)
#define BIOS_MALLOC ((malloc_fn)0xC169C6C0u)
#define CACHE_WB ((cache_fn)0xC16ACA20u)
#define F_OPEN ((open_fn)FILE_OPEN_ADDR)
#define F_WRITE ((write_fn)0xC1602AE0u)
#define F_CLOSE ((fil_fn)0xC1602B0Cu)
#define F_UNLINK ((path_fn)0xC1602A7Cu)
#define F_MKDIR ((path_fn)0xC1602B04u)
#define MODE_APPEND 0x32u

/* written like the synth render: 8 KiB from payload RAM, never straight
 * from the heap ring (a 64 KiB write from the ring is the suspect for a
 * hardware freeze) */
#define CHUNK_BYTES 0x2000u
#define CHUNKS_PER_DRAW 4u
#define DATA __attribute__((section(".data")))

/* the synth's staging buffer: every user fills and writes it in one call */
extern unsigned short obuf[4096];
static short *ring DATA;
static render_fn orig DATA;
static volatile u32 sbk_state DATA;
static volatile u32 wpos DATA, filled DATA, blocks DATA;
static Bs *volatile feed DATA; /* BOUNCE stream, in SB_STREAM */
#define SEQ_STATE (*(volatile u32 *)0xC1500C88u) /* 4 = playing */
static void *fil DATA;
static u32 save_at DATA, save_left DATA, save_total DATA; /* bytes */
static const char *sbk_status DATA;
#define DIR "SmplTrek/Pool/Audio/"
static char path[sizeof(DIR) + 12] DATA = DIR; /* + 8 + ".wav" */
static char err[] DATA = "OPEN ERR 00";
static u8 header[44] DATA = {
    'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0,
    1,0, 2,0, 0x80,0xBB,0,0, 0,0xEE,2,0, 4,0, 16,0, 'd','a','t','a', 0,0,0,0};

unsigned sb_state(void) { return sbk_state; }
unsigned sb_filled(void) { return filled; }
unsigned sb_blocks(void) { return blocks; }
const char *sb_status(void) { return sbk_status ? sbk_status : ""; }

unsigned sb_percent(void)
{
    return save_total ? (save_total - save_left) / (save_total / 100u + 1u) : 0u;
}

static short to_s16(float f)
{
    f *= 32767.0f;
    if (f > 32767.0f) {
        f = 32767.0f;
    }
    if (f < -32767.0f) {
        f = -32767.0f;
    }
    return (short)(int)f;
}

/* audio Swi, every 128 frames */
static void tap(void *out)
{
    const u8 *blk = (const u8 *)out;
    const float *l, *r;
    u32 n, i, w;

    orig(out);
    blocks++;
    if (sbk_state != SB_REC && (sbk_state != SB_STREAM || SEQ_STATE != 4u)) {
        return;
    }
    n = *(const volatile u32 *)(blk + 4);
    if (n == 0u || n > 128u) {
        n = 128u;
    }
    l = (const float *)(blk + 16);
    r = (const float *)(blk + 528);
    if (sbk_state == SB_STREAM) {
        bs_push(feed, l, r, n);
        return;
    }
    w = wpos * 2u;
    for (i = 0; i < n; i++) {
        ring[w] = to_s16(l[i]);
        ring[w + 1u] = to_s16(r[i]);
        w += 2u;
        if (w == SB_FRAMES * 2u) {
            w = 0;
        }
    }
    wpos = w >> 1;
    filled = filled + n > SB_FRAMES ? SB_FRAMES : filled + n;
}

static void hook(void)
{
    render_fn cur = RENDER_CB;

    if (cur != 0 && cur != tap) { /* 0 = stock has audio off: leave it */
        orig = cur;
        RENDER_CB = tap;
    }
}

static void restart_ring(void)
{
    wpos = 0;
    filled = 0;
    sbk_state = SB_REC;
}

void sb_start(void)
{
    if (sbk_state != SB_OFF) {
        return;
    }
    if (ring == 0) {
        ring = (short *)BIOS_MALLOC(SB_BYTES);
    }
    if (ring == 0) {
        sbk_status = "NO MEMORY";
        return;
    }
    sbk_status = "";
    restart_ring();
    hook();
}

unsigned *sb_lend(void)
{
    if (sbk_state == SB_SAVING || sbk_state == SB_HELD) {
        return 0;
    }
    sb_stop();
    if (ring == 0) {
        ring = (short *)BIOS_MALLOC(SB_BYTES);
    }
    return (unsigned *)(void *)ring;
}

void sb_feed(Bs *stream)
{
    feed = stream;
    sbk_state = SB_STREAM;
    hook();
}

static void unhook(void)
{
    if (RENDER_CB == tap) {
        RENDER_CB = orig;
    }
}

void sb_hold(void)
{
    if (sbk_state != SB_REC) {
        return;
    }
    sbk_state = SB_HELD; /* the Swi preempts us, never the reverse: ring is still */
    unhook();
    sbk_status = "";
}

void sb_stop(void)
{
    sb_abort();
    sbk_state = SB_OFF;
    unhook();
    sbk_status = "";
}

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static u32 write_all(const void *buf, u32 n)
{
    static u32 count DATA;

    count = n;
    return F_WRITE(fil, buf, &count) != 0u || count != n;
}

static void fail(const char *why)
{
    if (fil != 0) {
        (void)F_CLOSE(fil);
        fil = 0;
        (void)F_UNLINK(path);
    }
    sbk_status = why;
    sbk_state = SB_HELD; /* the ring is intact: OK retries */
}

static void set_path(const unsigned char *name)
{
    char *d = path + sizeof(DIR) - 1u;
    const char *x = ".wav";
    u32 i, n = 8u;

    while (n > 0u && (name[n - 1u] == '_' || name[n - 1u] == 0)) {
        n--;
    }
    for (i = 0; i < n; i++) {
        *d++ = (char)name[i];
    }
    while (*x) {
        *d++ = *x++;
    }
    *d = 0;
}

int sb_name_taken(const unsigned char *name)
{
    set_path(name);
    return smf_file_exists(path);
}

static void make_dirs(void)
{
    (void)F_MKDIR("SmplTrek");
    (void)F_MKDIR("SmplTrek/Pool");
    (void)F_MKDIR("SmplTrek/Pool/Audio");
}

static int io_open(void *ctx)
{
    (void)ctx;
    make_dirs();
    fil = F_OPEN(path, MODE_APPEND);
    return fil == 0;
}

static int io_write(void *ctx, const void *p, unsigned n)
{
    (void)ctx;
    CACHE_WB((u32)p, n, 0x7fffu, 1);
    return write_all(p, n) != 0u;
}

static int io_close(void *ctx)
{
    u32 r = F_CLOSE(fil);

    (void)ctx;
    fil = 0;
    return r != 0u;
}

static void io_remove(void *ctx)
{
    (void)ctx;
    (void)F_UNLINK(path);
}

const BsIo *sb_file_io(const unsigned char *name)
{
    static const BsIo IO = {io_open, io_write, io_close, io_remove, 0};

    set_path(name);
    return &IO;
}

void sb_save(const unsigned char *name)
{
    u32 n;

    if (sbk_state != SB_HELD) {
        return;
    }
    sbk_state = SB_SAVING;
    n = filled;
    if (n == 0u) {
        fail("NOTHING YET");
        return;
    }
    set_path(name);
    if (path[sizeof(DIR) - 1u] == '.') {
        fail("NO NAME");
        return;
    }
    make_dirs();
    if (smf_file_exists(path)) {
        fail("NAME EXISTS");
        return;
    }
    fil = F_OPEN(path, MODE_APPEND);
    if (fil == 0) {
        /* open hides its error code; mkdir of an existing folder shows
         * the file system's state: 8 = fine, 17 = out of memory */
        u32 r = F_MKDIR("SmplTrek/Pool/Audio");

        err[9] = (char)('0' + r / 10u % 10u);
        err[10] = (char)('0' + r % 10u);
        fail(err);
        return;
    }
    save_total = save_left = n * 4u;
    save_at = (n < SB_FRAMES ? 0u : wpos) * 4u; /* oldest frame */
    put32(header + 4, 36u + save_total);
    put32(header + 40, save_total);
    CACHE_WB((u32)header, sizeof(header), 0x7fffu, 1);
    if (write_all(header, sizeof(header))) {
        fail("WRITE ERR");
        return;
    }
    sbk_status = "";
}

void sb_step(void)
{
    u32 n, i, k;
    const u32 *p;

    if (sbk_state == SB_REC || sbk_state == SB_STREAM) {
        hook();
    }
    if (sbk_state != SB_SAVING) {
        return;
    }
    for (k = 0; k < CHUNKS_PER_DRAW && save_left != 0u; k++) {
        n = save_left < CHUNK_BYTES ? save_left : CHUNK_BYTES;
        if (n > SB_BYTES - save_at) {
            n = SB_BYTES - save_at;
        }
        p = (const u32 *)(const void *)((const u8 *)ring + save_at);
        for (i = 0; i < n / 4u; i++) {
            ((u32 *)(void *)obuf)[i] = p[i];
        }
        CACHE_WB((u32)obuf, n, 0x7fffu, 1);
        if (write_all(obuf, n)) {
            fail("WRITE ERR");
            return;
        }
        save_at = (save_at + n) % SB_BYTES;
        save_left -= n;
    }
    if (save_left == 0u) {
        u32 r = F_CLOSE(fil);

        fil = 0;
        sbk_status = r ? "CLOSE ERR" : path + sizeof("SmplTrek/Pool/") - 1u;
        sbk_state = r ? SB_HELD : SB_OFF;
    }
}

void sb_abort(void)
{
    if (sbk_state == SB_SAVING) {
        fail("SAVE STOPPED");
    }
}
