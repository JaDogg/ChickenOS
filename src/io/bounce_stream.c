/* WAV bounce: ring-buffered stereo capture and streaming file write. */
#include "bounce_stream.h"

#define BARRIER() __asm__ __volatile__("" ::: "memory")

static void put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

void bs_header(unsigned char *h, unsigned frames)
{
    put32(h, 0x46464952u);      /* RIFF */
    put32(h + 4, 36u + frames * 4u);
    put32(h + 8, 0x45564157u);  /* WAVE */
    put32(h + 12, 0x20746D66u); /* fmt  */
    put32(h + 16, 16u);
    put32(h + 20, 0x00020001u); /* PCM, stereo */
    put32(h + 24, 48000u);
    put32(h + 28, 192000u);
    put32(h + 32, 0x00100004u); /* block 4, 16 bit */
    put32(h + 36, 0x61746164u); /* data */
    put32(h + 40, frames * 4u);
}

static unsigned s16(float f)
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
    return (unsigned)(int)f & 0xFFFFu;
}

static void fail(Bs *b, unsigned why)
{
    b->state = why; /* first: stops the producer */
    (void)b->io->close(b->io->ctx);
    b->io->remove(b->io->ctx);
}

int bs_begin(Bs *b, unsigned *ring, unsigned cap, unsigned total,
             unsigned *buf, const BsIo *io)
{
    b->state = BS_IDLE;
    b->ring = ring;
    b->cap = cap;
    b->total = total;
    b->lead = b->skipped = 0;
    b->in = b->out = 0;
    b->wr = b->rd = 0;
    b->overrun = 0;
    b->any = 0;
    b->io = io;
    if (io->open(io->ctx)) {
        b->state = BS_OPEN_ERR;
        return 0;
    }
    bs_header((unsigned char *)buf, total);
    if (io->write(io->ctx, buf, BS_HEADER_BYTES)) {
        fail(b, BS_WRITE_ERR);
        return 0;
    }
    b->state = BS_RUN;
    return 1;
}

void bs_lead(Bs *b, unsigned frames) { b->lead = frames; }

int bs_heard(const Bs *b) { return b->wr != 0u || b->skipped != 0u; }

void bs_push(Bs *b, const float *l, const float *r, unsigned n)
{
    unsigned i, w, left;

    if (b->state != BS_RUN || b->overrun) {
        return;
    }
    w = b->lead - b->skipped;
    if (w != 0u) {
        if (w > n) {
            w = n;
        }
        b->skipped += w;
        l += w;
        r += w;
        n -= w;
    }
    left = b->total - b->wr;
    if (n > left) {
        n = left;
    }
    if (n > b->cap - (b->wr - b->rd)) {
        b->overrun = 1u;
        return;
    }
    w = b->in;
    for (i = 0; i < n; i++) {
        b->ring[w] = s16(l[i]) | (s16(r[i]) << 16);
        if (++w == b->cap) {
            w = 0;
        }
    }
    b->in = w;
    BARRIER(); /* frames are in the ring before they are announced */
    b->wr += n;
}

unsigned bs_step(Bs *b, unsigned *buf, unsigned chunk, unsigned max_chunks)
{
    unsigned k, i, n, avail;

    if (b->state != BS_RUN) {
        return b->state;
    }
    for (k = 0; k < max_chunks && b->rd != b->total; k++) {
        if (b->overrun) {
            break;
        }
        avail = b->wr - b->rd;
        n = b->total - b->rd;
        if (n > chunk) {
            n = chunk;
        }
        if (avail < n) {
            break; /* wait for a whole chunk */
        }
        if (n > b->cap - b->out) {
            n = b->cap - b->out; /* up to the end of the ring */
        }
        BARRIER();
        for (i = 0; i < n; i++) {
            buf[i] = b->ring[b->out + i];
            b->any |= buf[i];
        }
        b->out += n;
        if (b->out == b->cap) {
            b->out = 0;
        }
        BARRIER(); /* copied out before the space is handed back */
        b->rd += n;
        if (b->io->write(b->io->ctx, buf, n * 4u)) {
            fail(b, BS_WRITE_ERR);
            return b->state;
        }
    }
    if (b->overrun) {
        fail(b, BS_OVERRUN);
    } else if (b->rd == b->total) {
        if (b->io->close(b->io->ctx)) {
            b->io->remove(b->io->ctx);
            b->state = BS_CLOSE_ERR;
        } else if (b->any == 0u) {
            b->io->remove(b->io->ctx);
            b->state = BS_SILENT;
        } else {
            b->state = BS_DONE;
        }
    }
    return b->state;
}

void bs_abort(Bs *b)
{
    if (b->state == BS_RUN) {
        fail(b, BS_IDLE);
    }
}

int bs_full(const Bs *b) { return b->wr >= b->total; }

unsigned bs_percent(const Bs *b)
{
    return b->rd / (b->total / 100u + 1u);
}
