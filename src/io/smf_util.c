/* SMF UTIL: see smf_util.h. File listing as in wav_kit.c, edits in smf_edit.c. */
#include "smf_util.h"
#include "smf_edit.h"
#include "smf_gen.h"
#include "core/stock.h"
#include "core/str.h"

#define MODE_APPEND 0x32u
#define FI_ATTR 8u
#define FI_NAME 22u
#define AM_HID_SYS 0x06u
#define AM_DIR 0x10u
#define MAX_ENT 24u
#define NAME_CAP 16u
#define DIR "SmplTrek/Pool/SMF/"
#define SMF_RAM __attribute__((section(".smfdata")))

/* loaded RAM (.bigdata is zero-filled on load; .smfdata is junk until first use) */
static SeSong song __attribute__((section(".bigdata"))) = {{{0}}, 0, 0, 0, 0};

static char ent[MAX_ENT][NAME_CAP] SMF_RAM;
static unsigned char dir_obj[128] SMF_RAM __attribute__((aligned(8)));
static unsigned char info[320] SMF_RAM __attribute__((aligned(8)));
static unsigned char filebuf[512] SMF_RAM;
static char path_tmp[40] SMF_RAM;
static char path_dst[40] SMF_RAM;
static u32 count SMF_RAM, cursor SMF_RAM;
static u8 mode SMF_RAM, picked SMF_RAM, asking SMF_RAM, ready SMF_RAM;

u8 su_name[9] SMF_RAM;
u8 su_ncur SMF_RAM;
char su_status[24] SMF_RAM;

static void set_status(const char *s)
{
    char *d = su_status;

    while (*s && (d - su_status) < 23) {
        *d++ = *s++;
    }
    *d = 0;
}

unsigned su_count(void) { return count; }
unsigned su_cursor(void) { return cursor; }
const char *su_name_at(unsigned i) { return i < count ? ent[i] : ""; }
u8 su_picked(void) { return picked; }

static u8 up(u8 c) { return (c >= 'a' && c <= 'z') ? (u8)(c - 32) : c; }

static int is_mid(const char *s)
{
    u32 n = str_len(s);

    return n > 4u && s[n - 4u] == '.' && up((u8)s[n - 3u]) == 'M' &&
           up((u8)s[n - 2u]) == 'I' && up((u8)s[n - 1u]) == 'D';
}

static int before(const char *a, const char *b)
{
    while (*a && up((u8)*a) == up((u8)*b)) {
        a++;
        b++;
    }
    return up((u8)*a) < up((u8)*b);
}

static void add(const char *name)
{
    u32 i, j;

    if (count >= MAX_ENT) {
        set_status("LIST FULL");
        return;
    }
    if (str_len(name) >= NAME_CAP) {
        return;
    }
    for (i = 0; i < count && before(ent[i], name); i++) {
    }
    for (j = count; j > i; j--) {
        ui_str_copy(ent[j], ent[j - 1u]);
    }
    ui_str_copy(ent[i], name);
    count++;
}

void su_begin(u8 m)
{
    u32 k;

    mode = m;
    picked = 0;
    ready = 0;
    asking = 0;
    count = 0;
    cursor = 0;
    song.n = 0;
    set_status("");
    if (F_OPENDIR(dir_obj, "SmplTrek/Pool/SMF") != 0u) {
        set_status("NO SMF FOLDER");
        return;
    }
    for (k = 0; k < 256u; k++) {
        const char *name = (const char *)info + FI_NAME;

        info[FI_NAME] = 0;
        if (F_READDIR(dir_obj, info) != 0u || !name[0]) {
            break;
        }
        if (name[0] != '.' && !(info[FI_ATTR] & (AM_HID_SYS | AM_DIR)) && is_mid(name)) {
            add(name);
        }
    }
    (void)F_CLOSEDIR(dir_obj);
    if (!count && !su_status[0]) {
        set_status("NO MID FILES");
    }
}

void su_move(int d)
{
    if (!count) {
        return;
    }
    if (d < 0) {
        cursor = cursor ? cursor - 1u : count - 1u;
    } else {
        cursor = cursor + 1u < count ? cursor + 1u : 0u;
    }
}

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
    char path[40];
    void *fil;
    int rc;

    path[0] = 0;
    str_path_join(path, DIR, ent[cursor]);
    fil = FILE_OPEN(path, 1u);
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

    if (!count) {
        return 0;
    }
    rc = run_pick();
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

    while (i < 6u && part[i]) {
        su_name[i] = (u8)part[i];
        i++;
    }
    su_name[i++] = (u8)('0' + (seed / 10u) % 10u);
    su_name[i++] = (u8)('0' + seed % 10u);
    while (i < 8u) {
        su_name[i++] = '_';
    }
    su_name[8] = 0;
    su_ncur = 0;
}

void su_name_default(void)
{
    u32 i;
    const char *src = ent[cursor];

    /* source stem, last char replaced by T (trim) or A (append) */
    for (i = 0; i < 8u; i++) {
        u8 c = (u8)src[i];

        if (!c || c == '.') {
            break;
        }
        su_name[i] = c;
    }
    while (i < 8u) {
        su_name[i++] = '_';
    }
    su_name[7] = (u8)(mode == SU_TRIM ? 'T' : 'A');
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

    fil = FILE_OPEN(path, MODE_APPEND);
    if (fil == 0 || FILE_CLOSE(fil) != 0u) {
        return 1u;
    }
    (void)FILE_UNLINK(path);
    fil = FILE_OPEN(path, MODE_APPEND);
    if (fil == 0) {
        return 1u;
    }
    r = (u32)se_write(&song, filebuf, sizeof filebuf, to_file, fil);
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
    if (write_path(path_tmp) != 0u) {
        set_status("TMP ERR");
        return 2;
    }
    if (write_path(path_dst) != 0u) {
        set_status("KEEP TMP");
        return 2;
    }
    (void)FILE_UNLINK(path_tmp);
    set_status("WROTE");
    return 0;
}

static u32 exists(const char *path)
{
    void *fil = FILE_OPEN(path, 1u);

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
