#include "normalise.h"
#include "settings.h"
#include "core/stock.h"
#include "core/obuf.h"
#include "core/file_replace.h"

#define CHUNK_BYTES OBUF_BYTES
#define CHUNKS_PER_DRAW 4u

/* 16-bit PCM sample range. */
#define PCM_MAX 32767
#define PCM_MIN (-32768)
#define PCM_MIN_MAG 32768u /* |PCM_MIN|: one more than PCM_MAX */

/* Normalise peak targets, one per settings level (0, -1, -3, -6 dBFS):
 * full scale x 10^(dB / 20), to within 1 LSB. */
#define NZ_PEAK_0DB 32767u
#define NZ_PEAK_M1DB 29204u /* x 0.891251 */
#define NZ_PEAK_M3DB 23198u /* x 0.707946 */
#define NZ_PEAK_M6DB 16423u /* x 0.501187 */

/* Gain is 16.16 fixed point (NZ_UNITY is 1.0). */
#define NZ_GAIN_SHIFT 16
#define NZ_GAIN_HALF (1 << (NZ_GAIN_SHIFT - 1)) /* added before the shift to round */

#define SCAN_PERCENT 50u /* the peak scan fills the first half of the progress bar, the copy the rest */

extern unsigned short obuf[OBUF_SAMPLES];

static const u32 nz_targets[ST_LEVELS] = {
    NZ_PEAK_0DB, NZ_PEAK_M1DB, NZ_PEAK_M3DB, NZ_PEAK_M6DB
};

static void path_copy(char *dst, const char *src, u32 max)
{
    u32 i = 0;

    while (src[i] != 0 && i < max - 1u) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static void nrm_path(char *nrm, const char *src)
{
    u32 n = 0;

    while (src[n] != 0 && n < NZ_PATH - 1u) {
        nrm[n] = src[n];
        n++;
    }
    nrm[n] = 0;
    if (n >= 4u) {
        nrm[n - 3u] = 'n';
        nrm[n - 2u] = 'r';
        nrm[n - 1u] = 'm';
    }
}

static u32 span_bytes_total(const nz_job_t *j)
{
    u32 i, t = 0;

    for (i = 0; i < j->nspans; i++) {
        t += j->spans[i].bytes;
    }
    return t;
}

static void nz_fail(nz_job_t *j)
{
    if (j->in) {
        (void)FILE_CLOSE(j->in);
        j->in = 0;
    }
    if (j->out) {
        (void)FILE_CLOSE(j->out);
        j->out = 0;
    }
    (void)FILE_UNLINK(j->tmp);
    (void)FILE_UNLINK(j->scaled);
    j->state = NZ_ERR;
}

static int spans_ok(const nz_span_t *sp, u32 n, u32 fsize)
{
    u32 i, end = 0;

    if (n == 0u || n > NZ_MAX_SPANS || sp == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if ((sp[i].bytes & 1u) != 0u || sp[i].off + sp[i].bytes < sp[i].off) {
            return 0;
        }
        if (sp[i].off < end) {
            return 0;
        }
        if (sp[i].off + sp[i].bytes > fsize) {
            return 0;
        }
        end = sp[i].off + sp[i].bytes;
    }
    return 1;
}

static void scale_chunk(u8 *p, u32 pos, u32 n, const nz_job_t *j)
{
    u32 k = 0;
    u32 si = 0;

    while (k < n) {
        u32 fpos = pos + k;

        while (si < j->nspans && j->spans[si].off + j->spans[si].bytes <= fpos) {
            si++;
        }
        if (si < j->nspans && fpos >= j->spans[si].off &&
            fpos < j->spans[si].off + j->spans[si].bytes) {
            u32 span_end = j->spans[si].off + j->spans[si].bytes;
            u32 run_end = span_end < pos + n ? span_end : pos + n;
            u32 nbytes = run_end - fpos;

            nbytes &= ~1u;
            if (nbytes) {
                nz_apply((short *)(void *)(p + k), nbytes / 2u, j->gain);
                k += nbytes;
            } else {
                k += 2u;
            }
        } else {
            u32 next = si < j->nspans && j->spans[si].off > fpos
                     ? j->spans[si].off - fpos : n - k;

            k += next;
        }
    }
}

static int io_read(void *fil, u8 *dst, u32 want)
{
    u32 got = want;
    u32 r;

    CACHE_WBINV((u32)(__UINTPTR_TYPE__)dst, CHUNK_BYTES, CACHE_TYPE_ALL, 1);
    r = FILE_READ(fil, dst, &got);
    CACHE_WBINV((u32)(__UINTPTR_TYPE__)dst, CHUNK_BYTES, CACHE_TYPE_ALL, 1);
    if (r != 0u) {
        return 1;
    }
    if (got != want) {
        return 1;
    }
    return 0;
}

static int io_write(void *fil, const u8 *src, u32 want)
{
    u32 cnt = want;
    u32 r;

    CACHE_WB((const void *)src, want, CACHE_TYPE_ALL, 1);
    r = FILE_WRITE(fil, (void *)src, &cnt);
    if (r != 0u || cnt != want) {
        return 1;
    }
    return 0;
}

u32 nz_target(u8 level)
{
    return level < ST_LEVELS ? nz_targets[level] : nz_targets[0];
}

u32 nz_peak(const short *s, u32 n, u32 peak)
{
    u32 i;

    for (i = 0; i < n; i++) {
        i32 v = s[i];
        u32 a = v == (i32)PCM_MIN ? PCM_MIN_MAG : (u32)(v < 0 ? -v : v);

        if (a > peak) {
            peak = a;
        }
    }
    return peak;
}

u32 nz_gain(u32 peak, u32 target)
{
    if (peak == 0u) {
        return NZ_UNITY;
    }
    return (target << NZ_GAIN_SHIFT) / peak; /* target <= PCM_MAX: fits */
}

void nz_apply(short *s, u32 n, u32 gain)
{
    u32 i;

    for (i = 0; i < n; i++) {
        long long p = (long long)s[i] * (long long)gain;
        long long q;

        q = (p + NZ_GAIN_HALF) >> NZ_GAIN_SHIFT; /* the shift floors, so +half rounds both signs */
        if (q > PCM_MAX) {
            q = PCM_MAX;
        } else if (q < PCM_MIN) {
            q = PCM_MIN;
        }
        s[i] = (short)q;
    }
}

unsigned nz_percent(const nz_job_t *j)
{
    u32 done, tot, i;

    if (j->state == NZ_DONE) {
        return 100u;
    }
    if (j->state != NZ_RUN) {
        return 0u;
    }
    if (j->phase == 0u) {
        tot = span_bytes_total(j);
        if (tot == 0u) {
            return 0u;
        }
        done = 0;
        for (i = 0; i < j->span; i++) {
            done += j->spans[i].bytes;
        }
        done += j->pos;
        return (unsigned)(done * SCAN_PERCENT / tot);
    }
    if (j->size == 0u) {
        return SCAN_PERCENT;
    }
    return (unsigned)(SCAN_PERCENT + j->pos * (100u - SCAN_PERCENT) / j->size);
}

unsigned nz_start(nz_job_t *j, const char *tmp, const char *dst, const nz_span_t *spans, u32 n)
{
    u32 i, fsize;

    j->state = NZ_IDLE;
    j->phase = 0;
    j->in = 0;
    j->out = 0;
    j->nspans = n;
    j->span = 0;
    j->pos = 0;
    j->peak = 0;
    j->gain = NZ_UNITY;
    j->size = 0;
    path_copy(j->tmp, tmp, NZ_PATH);
    path_copy(j->dst, dst, NZ_PATH);
    nrm_path(j->scaled, tmp);
    (void)FILE_UNLINK(j->scaled);
    for (i = 0; i < n && i < NZ_MAX_SPANS; i++) {
        j->spans[i] = spans[i];
    }
    j->in = FILE_OPEN(j->tmp, FS_MODE_READ);
    if (!j->in) {
        nz_fail(j);
        return NZ_ERR;
    }
    fsize = FILE_SIZE(j->in);
    j->size = fsize;
    if (!spans_ok(spans, n, fsize)) {
        nz_fail(j);
        return NZ_ERR;
    }
    j->state = NZ_RUN;
    return NZ_RUN;
}

static int scan_step(nz_job_t *j, u32 kmax)
{
    u32 k;
    u8 *buf = (u8 *)(void *)obuf;

    for (k = 0; k < kmax && j->span < j->nspans; k++) {
        const nz_span_t *sp = &j->spans[j->span];
        u32 left = sp->bytes - j->pos;
        u32 want = left < CHUNK_BYTES ? left : CHUNK_BYTES;
        u32 r;

        if (want == 0u) {
            j->span++;
            j->pos = 0;
            continue;
        }
        r = FILE_LSEEK(j->in, sp->off + j->pos);
        if (r != 0u) {
            return 1;
        }
        if (io_read(j->in, buf, want)) {
            return 1;
        }
        j->peak = nz_peak((const short *)(const void *)buf, want / 2u, j->peak);
        j->pos += want;
    }
    if (j->span >= j->nspans) {
        u32 tgt = nz_target(st_level);

        j->gain = nz_gain(j->peak, tgt);
        j->phase = 1u;
        j->pos = 0;
        j->span = 0;
        if (j->gain == NZ_UNITY) {
            u32 c = FILE_CLOSE(j->in);

            j->in = 0;
            if (c != 0u || file_replace(j->tmp, j->dst) != 0u) {
                return 1;
            }
            j->state = NZ_DONE;
            return 2;
        }
        j->out = FILE_OPEN(j->scaled, FS_MODE_APPEND);
        if (!j->out) {
            return 1;
        }
        if (FILE_LSEEK(j->in, 0u) != 0u) {
            return 1;
        }
    }
    return 0;
}

static int copy_step(nz_job_t *j, u32 kmax)
{
    u32 k;
    u8 *buf = (u8 *)(void *)obuf;

    for (k = 0; k < kmax && j->pos < j->size; k++) {
        u32 want = j->size - j->pos;

        if (want > CHUNK_BYTES) {
            want = CHUNK_BYTES;
        }
        if (io_read(j->in, buf, want)) {
            return 1;
        }
        scale_chunk(buf, j->pos, want, j);
        if (io_write(j->out, buf, want)) {
            return 1;
        }
        j->pos += want;
    }
    if (j->pos >= j->size) {
        u32 s, c;

        s = FILE_SYNC(j->out);
        c = FILE_CLOSE(j->out);
        j->out = 0;
        if (s != 0u || c != 0u) {
            return 1;
        }
        c = FILE_CLOSE(j->in);
        j->in = 0;
        if (c != 0u) {
            return 1;
        }
        (void)FILE_UNLINK(j->tmp);
        if (file_replace(j->scaled, j->dst) != 0u) {
            return 1;
        }
        j->state = NZ_DONE;
        return 2;
    }
    return 0;
}

unsigned nz_step(nz_job_t *j)
{
    int r;

    if (j->state != NZ_RUN) {
        return j->state;
    }
    if (j->phase == 0u) {
        r = scan_step(j, CHUNKS_PER_DRAW);
    } else {
        r = copy_step(j, CHUNKS_PER_DRAW);
    }
    if (r == 1) {
        nz_fail(j);
    }
    return j->state;
}

void nz_abort(nz_job_t *j)
{
    if (j->state == NZ_RUN) {
        nz_fail(j);
    }
    j->state = NZ_IDLE;
}