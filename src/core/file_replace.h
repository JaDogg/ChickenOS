/* Replace dst with a finished tmp file without a window where neither exists.
 * FAT rename will not overwrite, so the old file is moved aside to <dst>.bak
 * first and put back if the rename of tmp fails. Needs FILE_UNLINK/FILE_RENAME
 * (stock.h or the host shim) defined before this header.
 * Returns 0 on success; on failure dst is the old file again (if there was one)
 * and tmp is left in place. */
#ifndef FILE_REPLACE_H
#define FILE_REPLACE_H

#include "core/types.h"
#include "core/stock.h"

/* tmp name for dst: same path with the 3-letter extension replaced by "tmp" */
static inline void file_tmp_path(char *tmp, const char *dst)
{
    u32 n = 0;

    while (dst[n] != 0 && n < 44u) {
        tmp[n] = dst[n];
        n++;
    }
    tmp[n] = 0;
    if (n >= 4u) {
        tmp[n - 3u] = 't';
        tmp[n - 2u] = 'm';
        tmp[n - 1u] = 'p';
    }
}

static inline u32 file_replace(const char *tmp, const char *dst)
{
    char bak[48];
    u32 n = 0, had_old, r;

    while (dst[n] != 0 && n < 44u) {
        bak[n] = dst[n];
        n++;
    }
    bak[n++] = '.';
    bak[n++] = 'B';
    bak[n++] = 'K';
    bak[n] = 0;
    (void)FILE_UNLINK(bak); /* stale from an earlier failure; may not exist */
    had_old = FILE_RENAME(dst, bak) == 0u; /* fails when dst does not exist: fine */
    r = FILE_RENAME(tmp, dst);
    if (r != 0u) {
        if (had_old) {
            (void)FILE_RENAME(bak, dst);
        }
        return r;
    }
    if (had_old) {
        (void)FILE_UNLINK(bak);
    }
    return 0u;
}

#endif
