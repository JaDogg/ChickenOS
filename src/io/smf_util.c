/* SMF UTIL: see smf_util.h. File listing as in wav_kit.c, edits in smf_edit.c. */
#include "smf_util.h"
#include "smf_edit.h"
#include "smf_gen.h"
#include "core/stock.h"
#include "core/str.h"
#include "core/file_replace.h"
#include "file_browse.h"

#define TOP "SmplTrek/Pool"
#define DIR "SmplTrek/Pool/SMF/"

/* loaded RAM (.bigdata is zero-filled on load; .smfdata is junk until first use) */
static SeSong song SEC_BIG = {{{0}}, 0, 0, 0, 0};

static FileBrowse su_fb SEC_SMF;
static unsigned char filebuf[512] SEC_SMF;
static char path_tmp[40] SEC_SMF;
static char path_dst[40] SEC_SMF;
static u8 mode SEC_SMF, picked SEC_SMF, asking SEC_SMF, ready SEC_SMF, edited SEC_SMF;

u8 su_name[9] SEC_SMF;
u8 su_ncur SEC_SMF;
char su_status[24] SEC_SMF;

static void set_status(const char *s)
{
    char *d = su_status;

    while (*s && (d - su_status) < 23) {
        *d++ = *s++;
    }
    *d = 0;
}

unsigned su_count(void) { return su_fb.count; }
unsigned su_cursor(void) { return su_fb.cursor; }
const char *su_name_at(unsigned i) { return i < su_fb.count ? su_fb.ent[i] : ""; }
u8 su_picked(void) { return picked; }

void su_begin(u8 m)
{
    mode = m;
    edited = 0;
    picked = 0;
    ready = 0;
    asking = 0;
    song.n = 0;
    set_status("");
    fb_open(&su_fb, TOP, "SmplTrek/Pool/SMF", ".MID");
    if (!su_fb.count) {
        set_status(su_fb.status[0] ? su_fb.status : "NO MID FILES");
    }
}

void su_move(int d) { fb_move(&su_fb, d); }
int su_up(void) { return fb_back(&su_fb); }

static int from_file(void *fil, unsigned char *dst, unsigned n)
{
    u32 got = n;

    if (FILE_READ(fil, dst, &got) != 0u) {
        return -1;
    }
    return (int)got;
}

static int run_pick(void)
{
    void *fil;
    int rc;

    fil = FILE_OPEN(su_fb.path, FS_MODE_READ);
    if (!fil) {
        return SE_IO;
    }
    rc = (mode == SU_APPEND && picked) ? se_append(&song, from_file, fil)
                                       : se_load(&song, from_file, fil);
    (void)FILE_CLOSE(fil);
    if (rc == SE_OK && mode == SU_TRIM) {
        rc = se_trim(&song);
    }
    return rc;
}

int su_pick(void)
{
    int rc;

    if (!fb_enter(&su_fb)) {
        set_status("");
        return 0;
    }
    rc = run_pick();
    edited = 0;
    if (rc != SE_OK) {
        set_status(se_err_text(rc));
        if (!(mode == SU_APPEND && picked)) {
            picked = 0;
        }
        return 0;
    }
    picked++;
    set_status("");
    if (mode == SU_APPEND && picked < 2u) {
        set_status("NOW PICK THE NEXT");
        return 0;
    }
    ready = 1;
    return 1;
}

u8 su_back;

int su_gen(const void *cfg)
{
    ready = 0;
    if (gen_make((const GenCfg *)cfg, &song) != SE_OK) {
        set_status("TOO BIG");
        return 1;
    }
    ready = 1;
    set_status("");
    return 0;
}

void su_name_gen(const char *part, unsigned seed)
{
    u32 i = 0;

    while (i < 3u && part[i]) {
        su_name[i] = (u8)part[i];
        i++;
    }
    {
        unsigned d = 10000u;

        while (d > 1u && seed / d == 0u) {  /* no leading zeros, at least one digit */
            d /= 10u;
        }
        for (; d; d /= 10u) {
            su_name[i++] = (u8)('0' + (seed / d) % 10u);
        }
    }
    while (i < 8u) {
        su_name[i++] = '_';
    }
    su_name[8] = 0;
    su_ncur = 0;
}

int su_shift(int semis, int ticks)
{
    int rc = se_shift(&song, semis, ticks);

    set_status(rc == SE_OK ? "" : se_err_text(rc));
    return rc != SE_OK;
}

/* FLIP and HUMANISE work on the file as picked. After a cancelled or saved name, OK again must not
 * stack a second edit on the first (two flips undo each other). 0 = song is the picked file. */
static int fresh_song(void)
{
    if (edited) {
        int rc = run_pick();

        if (rc != SE_OK) {
            ready = 0;
            set_status(se_err_text(rc));
            return 1;
        }
        ready = 1;
    }
    edited = 1;
    return 0;
}

int su_flip(int which)
{
    if (fresh_song()) {
        return 1;
    }
    if (which == SU_FL_LR || which == SU_FL_BOTH) {
        se_flip_h(&song);
    }
    if (which == SU_FL_UD || which == SU_FL_BOTH) {
        se_flip_v(&song);
    }
    return 0;
}

int su_humanise(unsigned vel, unsigned time, unsigned gate, unsigned seed)
{
    if (fresh_song()) {
        return 1;
    }
    se_humanise(&song, vel, time, gate, seed);
    return 0;
}

void su_name_default(void)
{
    u32 i;
    const char *src = su_fb.ent[su_fb.cursor];

    /* source stem, last char replaced by T (trim) or A (append) */
    for (i = 0; i < 8u; i++) {
        u8 c = (u8)src[i];

        if (!c || c == '.') {
            break;
        }
        su_name[i] = c;
    }
    while (i > 0u && su_name[i - 1u] == '_') {
        i--;
    }
    if (i > 7u) {
        i = 7u;
    }
    su_name[i++] = (u8)(mode == SU_TRIM ? 'T' : mode == SU_APPEND ? 'A' : mode == SU_SHIFT ? 'S' : mode == SU_FLIP ? 'F' : 'H');
    while (i < 8u) {
        su_name[i++] = '_';
    }
    su_name[8] = 0;
    su_ncur = 0;
}

static int to_file(void *fil, const unsigned char *data, unsigned n)
{
    u32 count_ = n;

    return FILE_WRITE(fil, data, &count_) != 0u || count_ != n;
}

static u32 write_path(const char *path)
{
    void *fil;
    u32 r;

    fil = FILE_OPEN(path, FS_MODE_APPEND);
    if (fil == 0 || FILE_CLOSE(fil) != 0u) {
        return 1u;
    }
    if (FILE_UNLINK(path) != 0u) {
        return 1u; /* old file still there: appending would corrupt it */
    }
    fil = FILE_OPEN(path, FS_MODE_APPEND);
    if (fil == 0) {
        return 1u;
    }
    r = (u32)se_write(&song, filebuf, sizeof filebuf, to_file, fil);
    if (r == 0u) {
        r = (u32)FILE_SYNC(fil);
    }
    if (FILE_CLOSE(fil) != 0u || r != 0u) {
        return 2u;
    }
    return 0u;
}

static int write_result(void)
{
    if (!ready) {
        set_status("NOTHING TO WRITE");
        return 2;
    }
    (void)FILE_MKDIR("SmplTrek");
    (void)FILE_MKDIR("SmplTrek/Pool");
    (void)FILE_MKDIR("SmplTrek/Pool/SMF");
    if (write_path(path_tmp) != 0u) {
        set_status("TMP ERR");
        return 2;
    }
    if (file_replace(path_tmp, path_dst) != 0u) {
        set_status("KEEP TMP");
        return 2;
    }
    set_status("WROTE");
    return 0;
}

static u32 exists(const char *path)
{
    void *fil = FILE_OPEN(path, FS_MODE_READ);

    if (!fil) {
        return 0;
    }
    (void)FILE_CLOSE(fil);
    return 1;
}

int su_commit(void)
{
    str_path_build_trim(path_dst, DIR, (const char *)su_name, 1u, ".mid");
    str_path_join(path_tmp, DIR, "UTIL.TMP");
    if (!exists(path_dst)) {
        return write_result();
    }
    asking = 1;
    set_status("OVERWRITE?");
    return 1;
}

void su_overwrite_yes(void)
{
    if (asking) {
        asking = 0;
        (void)write_result();
    }
}

void su_overwrite_no(void)
{
    asking = 0;
    set_status("");
}
