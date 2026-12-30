/* Skipback. Taps g_audio_render_callback (no code patch): call the stock
 * render, then copy its output block into a ring. The ring comes from the
 * firmware heap on first start and is kept until power off. Stock rewrites
 * the pointer (e.g. after its audio export); sb_step() puts the tap back.
 * Statics are .data: the tap must never see unzeroed .far. */
#include "skipback.h"
#include "core/stock.h"
#include "core/obuf.h"
#include "core/str.h"
#include "core/file_replace.h"
#include "smf.h"
#include "macro_synth.h"
#include "settings.h"


/* written like the synth render: 8 KiB from payload RAM, never straight
 * from the heap ring (a 64 KiB write from the ring is the suspect for a
 * hardware freeze) */
#define CHUNK_BYTES 0x2000u
#define CHUNKS_PER_DRAW 4u

/* the synth's staging buffer: every user fills and writes it in one call */
extern unsigned short obuf[OBUF_SAMPLES];
static short *ring SEC_DATA;
static render_fn orig SEC_DATA;
static volatile u32 sbk_state SEC_DATA;
static volatile u32 wpos SEC_DATA, filled SEC_DATA, blocks SEC_DATA;
static Bs *volatile feed SEC_DATA; /* BOUNCE stream, in SB_STREAM */
/* SEQ_STATE: 4 = playing */
static void *fil SEC_DATA;
static u32 save_at SEC_DATA, save_left SEC_DATA, save_total SEC_DATA; /* bytes */
static const char *sbk_status SEC_DATA;
static u32 save_gain SEC_DATA;
static u8 io_norm SEC_DATA, io_held SEC_DATA; /* bounce file: normalise / waiting for it */
#define DIR "SmplTrek/Pool/Audio/"
static char path[sizeof(DIR) + 12] SEC_DATA = DIR; /* + 8 + ".wav" */
static char err[] SEC_DATA = "OPEN ERR 00";
static u8 header[44] SEC_DATA = {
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
    if (f != f) {
        f = 0.0f; /* NaN: float->int would be UB */
    }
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
    return ms_file_write(fil, buf, n);
}

static char tmp_path[48]; /* the file is written here, renamed to path when complete */

static void fail(const char *why)
{
    if (fil != 0) {
        (void)FILE_CLOSE(fil);
        fil = 0;
        (void)FILE_UNLINK(tmp_path);
    }
    sbk_status = why;
    sbk_state = SB_HELD; /* the ring is intact: OK retries */
}

static void set_path(const unsigned char *name)
{
    str_path_build_trim(path, DIR, (const char *)name, 0u, ".wav");
}

int sb_name_taken(const unsigned char *name)
{
    set_path(name);
    return smf_file_exists(path);
}

static void make_dirs(void)
{
    (void)FILE_MKDIR("SmplTrek");
    (void)FILE_MKDIR("SmplTrek/Pool");
    (void)FILE_MKDIR("SmplTrek/Pool/Audio");
}

static int io_open(void *ctx)
{
    (void)ctx;
    io_norm = st_normalise;
    io_held = 0;
    make_dirs();
    file_tmp_path(tmp_path, path);
    (void)FILE_UNLINK(tmp_path); /* a stale one from a stopped bounce */
    fil = FILE_OPEN(tmp_path, FS_MODE_APPEND);
    return fil == 0;
}

static int io_write(void *ctx, const void *p, unsigned n)
{
    (void)ctx;
    CACHE_WB((const void *)p, n, 0x7fffu, 1);
    return write_all(p, n) != 0u;
}

static int io_close(void *ctx)
{
    u32 r = FILE_SYNC(fil);
    u32 c = FILE_CLOSE(fil);

    r = r != 0u ? r : c;

    (void)ctx;
    fil = 0;
    if (r == 0u) {
        if (io_norm) {
            io_held = 1; /* sb_file_normalise() renames it */
        } else {
            r = file_replace(tmp_path, path);
        }
    }
    return r != 0u;
}

/* Drop an unfinished file; it never gets its final name. */
static void io_remove(void *ctx)
{
    (void)ctx;
    if (fil != 0) {
        (void)FILE_CLOSE(fil);
        fil = 0;
    }
    (void)FILE_UNLINK(tmp_path);
}

const BsIo *sb_file_io(const unsigned char *name)
{
    static const BsIo IO = {io_open, io_write, io_close, io_remove, 0};

    set_path(name);
    return &IO;
}

int sb_file_normalise(nz_job_t *job, unsigned frames)
{
    nz_span_t span = {44u, frames * 4u};

    if (!io_held) {
        return 0;
    }
    io_held = 0;
    (void)nz_start(job, tmp_path, path, &span, 1u); /* NZ_ERR shows at nz_step() */
    return 1;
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
    file_tmp_path(tmp_path, path);
    (void)FILE_UNLINK(tmp_path); /* a stale one from a stopped save */
    fil = FILE_OPEN(tmp_path, FS_MODE_APPEND);
    if (fil == 0) {
        /* open hides its error code; mkdir of an existing folder shows
         * the file system's state: 8 = fine, 17 = out of memory */
        u32 r = FILE_MKDIR("SmplTrek/Pool/Audio");

        err[9] = (char)('0' + r / 10u % 10u);
        err[10] = (char)('0' + r % 10u);
        fail(err);
        return;
    }
    /* the ring is still, so its peak is known before the first byte is written */
    save_gain = st_normalise ? nz_gain(nz_peak(ring, n * 2u, 0u), nz_target(st_level)) : NZ_UNITY;
    save_total = save_left = n * 4u;
    save_at = (n < SB_FRAMES ? 0u : wpos) * 4u; /* oldest frame */
    put32(header + 4, 36u + save_total);
    put32(header + 40, save_total);
    CACHE_WB((const void *)header, sizeof(header), 0x7fffu, 1);
    if (write_all(header, sizeof(header))) {
        fail("WRITE ERR");
        return;
    }
    sbk_status = "";
}

void sb_rehook(void)
{
    if (sbk_state == SB_REC || sbk_state == SB_STREAM) {
        hook();
    }
}

void sb_hold_hint(void)
{
    if (sbk_state == SB_REC) {
        sbk_status = "NOTHING YET";
    }
}

void sb_step(void)
{
    u32 n, i, k;
    const u32 *p;

    sb_rehook();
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
        if (save_gain != NZ_UNITY) {
            nz_apply((short *)(void *)obuf, n / 2u, save_gain);
        }
        CACHE_WB((const void *)obuf, n, 0x7fffu, 1);
        if (write_all(obuf, n)) {
            fail("WRITE ERR");
            return;
        }
        save_at = (save_at + n) % SB_BYTES;
        save_left -= n;
    }
    if (save_left == 0u) {
        u32 r = FILE_SYNC(fil);
        u32 c = FILE_CLOSE(fil);

        r = r != 0u ? r : c;
        fil = 0;
        if (r == 0u) {
            r = file_replace(tmp_path, path);
        }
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
