/* Peak normalise for rendered 16-bit audio. */
#ifndef CHICKEN_NORMALISE_H
#define CHICKEN_NORMALISE_H

#include "core/types.h"

#define NZ_UNITY 65536u  /* gain is Q16 */
#define NZ_MAX_SPANS 15u /* one per STK pad */
#define NZ_PATH 48u

u32 nz_target(u8 level); /* peak sample for st_level: 32767, 29204, 23198, 16423 */
/* largest |sample| of s[0..n) and `peak` (-32768 counts as 32768) */
u32 nz_peak(const short *s, u32 n, u32 peak);
u32 nz_gain(u32 peak, u32 target); /* Q16; NZ_UNITY for silence (peak 0) */
void nz_apply(short *s, u32 n, u32 gain); /* round to nearest, clamp to int16 */

/* PCM inside a file: byte offset and byte length (both even). */
typedef struct { u32 off, bytes; } nz_span_t;

enum { NZ_IDLE = 0, NZ_RUN, NZ_DONE, NZ_ERR };

typedef struct {
    u8 state, phase;
    u32 nspans, span, pos;  /* progress */
    u32 peak, gain, size;
    void *in, *out;
    nz_span_t spans[NZ_MAX_SPANS];
    char tmp[NZ_PATH];      /* finished, not yet normalised file */
    char scaled[NZ_PATH];   /* tmp with extension "nrm" */
    char dst[NZ_PATH];
} nz_job_t;

/* Takes over the finished, closed file `tmp`: scales the spans by one gain so their
 * common peak reaches nz_target(st_level), copies every other byte unchanged, and
 * renames the result to `dst` with file_replace(). Silence or a gain of NZ_UNITY just
 * renames tmp. Spans are in ascending order and do not overlap.
 * Returns the state (NZ_RUN, or NZ_ERR if it could not start). */
unsigned nz_start(nz_job_t *j, const char *tmp, const char *dst, const nz_span_t *spans, u32 n);
/* One draw visit of work through obuf. NZ_DONE / NZ_ERR are final. */
unsigned nz_step(nz_job_t *j);
/* Running: drop it. Safe in any state. */
void nz_abort(nz_job_t *j);
/* On NZ_ERR and on abort: tmp and scaled are deleted and an existing dst is untouched. */
unsigned nz_percent(const nz_job_t *j);

#endif
