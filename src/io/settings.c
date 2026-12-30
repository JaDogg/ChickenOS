#include "settings.h"
#include "core/stock.h"
#include "core/file_replace.h"

#define ST_PATH "SmplTrek/ChickenOS.cfg"
#define ST_VERSION 1u
#define ST_SIZE   7u

u8 st_normalise SEC_DATA = 0;
u8 st_level SEC_DATA = ST_LEVEL_DEFAULT;

static void st_defaults(void)
{
    st_normalise = 0;
    st_level = ST_LEVEL_DEFAULT;
}

static int st_valid(const u8 *b)
{
    if (b[0] != 'C' || b[1] != 'H' || b[2] != 'K' || b[3] != 'S') {
        return 0;
    }
    if (b[4] != ST_VERSION || b[5] > 1u || b[6] >= ST_LEVELS) {
        return 0;
    }
    return 1;
}

void st_load(void)
{
    void *f;
    u8 buf[ST_SIZE];
    u32 cnt = ST_SIZE;
    u32 r;

    st_defaults();
    f = FILE_OPEN(ST_PATH, FS_MODE_READ);
    if (!f) {
        return;
    }
    r = FILE_READ(f, buf, &cnt);
    (void)FILE_CLOSE(f);
    if (r != 0u || cnt != ST_SIZE || !st_valid(buf)) {
        st_defaults();
        return;
    }
    st_normalise = buf[5];
    st_level = buf[6];
}

int st_save(void)
{
    u8 buf[ST_SIZE] = {'C', 'H', 'K', 'S', ST_VERSION, 0, ST_LEVEL_DEFAULT};
    char tmp[48];
    void *f;
    u32 cnt, r;

    buf[5] = st_normalise;
    buf[6] = st_level;
    (void)FILE_MKDIR("SmplTrek");
    file_tmp_path(tmp, ST_PATH);
    f = FILE_OPEN(tmp, FS_MODE_APPEND);
    if (f && FILE_CLOSE(f) == 0u) {
        f = FILE_UNLINK(tmp) != 0u ? 0 : FILE_OPEN(tmp, FS_MODE_APPEND);
    } else {
        f = 0;
    }
    if (!f) {
        (void)FILE_UNLINK(tmp);
        return 1;
    }
    cnt = ST_SIZE;
    r = FILE_WRITE(f, buf, &cnt);
    if (r == 0u) {
        r = FILE_SYNC(f);
    }
    if (FILE_CLOSE(f) != 0u || r != 0u || cnt != ST_SIZE) {
        (void)FILE_UNLINK(tmp);
        return 1;
    }
    if (file_replace(tmp, ST_PATH) != 0u) {
        (void)FILE_UNLINK(tmp);
        return 1;
    }
    return 0;
}