/* STK KIT from WAV: pick a file under SmplTrek/Pool, accept only what the synth
 * renders: 48 kHz 16-bit PCM, mono or stereo. No libc. */
#include "wav_kit.h"

typedef void *(*open_fn)(const char *path, u32 mode);
typedef u32 (*read_fn)(void *fil, void *buf, u32 *count);
typedef u32 (*fil_fn)(void *fil);
typedef u32 (*seek_fn)(void *fil, u32 off);
typedef u32 (*opendir_fn)(void *dir, const char *path);
typedef u32 (*readdir_fn)(void *dir, void *info);
typedef u32 (*closedir_fn)(void *dir);

#define F_OPEN     ((open_fn)0xC1602B88u)
#define F_READ     ((read_fn)0xC1602B80u)
#define F_CLOSE    ((fil_fn)0xC1602B0Cu)
#define F_LSEEK    ((seek_fn)0xC1602B74u)
#define F_SIZE     ((fil_fn)0xC1602B6Cu)
#define F_OPENDIR  ((opendir_fn)0xC150A5E0u)
#define F_READDIR  ((readdir_fn)0xC1509EA8u)
#define F_CLOSEDIR ((closedir_fn)0xC150CD60u)

/* FILINFO: fattrib u8 @8, long name @22 */
#define FI_ATTR 8u
#define FI_NAME 22u
#define AM_HID_SYS 0x06u
#define AM_DIR 0x10u

#define MAX_ENT 40u
#define NAME_CAP 48u      /* longer names are not listed */
#define TOP "SmplTrek/Pool"
#define SMF_RAM __attribute__((section(".smfdata")))

static char ent[MAX_ENT][NAME_CAP] SMF_RAM;
static char cwd[128] SMF_RAM;
static char picked[NAME_CAP] SMF_RAM;
static unsigned char dir_obj[128] SMF_RAM __attribute__((aligned(8)));
static unsigned char info[320] SMF_RAM __attribute__((aligned(8)));
static unsigned char hdr[64] SMF_RAM __attribute__((aligned(8)));
static u32 count, cursor, inited;
static const char *status = "";

unsigned wk_count(void) { return count; }
unsigned wk_cursor(void) { return cursor; }
const char *wk_name(unsigned i) { return i < count ? ent[i] : ""; }
const char *wk_status(void) { return status; }
const char *wk_picked(void) { return picked; }

static u32 len(const char *s)
{
    u32 n = 0;
    while (s[n]) {
        n++;
    }
    return n;
}

static void copy(char *d, const char *s)
{
    while ((*d++ = *s++) != 0) {
    }
}

static u8 up(u8 c) { return (c >= 'a' && c <= 'z') ? (u8)(c - 32) : c; }

static int is_dir_name(const char *s) { u32 n = len(s); return n && s[n - 1u] == '/'; }

/* folders first, then case-blind by name */
static int before(const char *a, const char *b)
{
    int da = is_dir_name(a), db = is_dir_name(b);
    if (da != db) {
        return da;
    }
    while (*a && up((u8)*a) == up((u8)*b)) {
        a++;
        b++;
    }
    return up((u8)*a) < up((u8)*b);
}

static void add(const char *name, int dir)
{
    char e[NAME_CAP];
    u32 n = len(name), i, j;

    if (count >= MAX_ENT) {
        status = "LIST FULL";
        return;
    }
    if (n + 2u > NAME_CAP) {
        status = "LONG NAMES HIDDEN";
        return;
    }
    copy(e, name);
    if (dir) {
        e[n] = '/';
        e[n + 1u] = 0;
    }
    for (i = 0; i < count && before(ent[i], e); i++) {
    }
    for (j = count; j > i; j--) {
        copy(ent[j], ent[j - 1u]);
    }
    copy(ent[i], e);
    count++;
}

static int wav_ext(const char *s)
{
    u32 n = len(s);
    return n > 4u && s[n - 4u] == '.' && up((u8)s[n - 3u]) == 'W' &&
           up((u8)s[n - 2u]) == 'A' && up((u8)s[n - 1u]) == 'V';
}

void wk_open(void)
{
    u32 k;

    if (inited != 0x57415646u) {
        inited = 0x57415646u;
        copy(cwd, TOP);
        picked[0] = 0;
    }
    count = 0;
    cursor = 0;
    status = "";
    if (F_OPENDIR(dir_obj, cwd) != 0u) {
        status = "NO FOLDER";
        copy(cwd, TOP);
        return;
    }
    for (k = 0; k < 512u; k++) {
        const char *name = (const char *)info + FI_NAME;
        int dir;

        info[FI_NAME] = 0;
        if (F_READDIR(dir_obj, info) != 0u || !name[0]) {
            break;
        }
        dir = (info[FI_ATTR] & AM_DIR) != 0;
        if (name[0] == '.' || (info[FI_ATTR] & AM_HID_SYS) || (!dir && !wav_ext(name))) {
            continue;
        }
        add(name, dir);
    }
    (void)F_CLOSEDIR(dir_obj);
}

void wk_move(int d)
{
    if (!count) {
        return;
    }
    status = "";
    if (d < 0) {
        cursor = cursor ? cursor - 1u : count - 1u;
    } else {
        cursor = cursor + 1u < count ? cursor + 1u : 0u;
    }
}

int wk_back(void)
{
    u32 n = len(cwd);

    if (n <= len(TOP)) {
        return 0;
    }
    while (n && cwd[n - 1u] != '/') {
        n--;
    }
    cwd[n ? n - 1u : 0u] = 0;
    wk_open();
    return 1;
}

static u32 le16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 le32(const u8 *p) { return le16(p) | (le16(p + 2) << 16); }
static int tag(const u8 *p, const char *t)
{
    return p[0] == (u8)t[0] && p[1] == (u8)t[1] && p[2] == (u8)t[2] && p[3] == (u8)t[3];
}

static int get(void *f, u32 off, u32 n)
{
    u32 got = n;
    return F_LSEEK(f, off) == 0u && F_READ(f, hdr, &got) == 0u && got == n;
}

/* 0 = usable (fills data_off/frames/ch), else the reason */
static const char *check_wav(void *f)
{
    u32 size = F_SIZE(f);
    u32 off = 12u, k, ch = 0;

    if (size < 44u || !get(f, 0, 12u) || !tag(hdr, "RIFF") || !tag(hdr + 8, "WAVE")) {
        return "NOT A WAV FILE";
    }
    for (k = 0; k < 32u && off + 8u <= size; k++) {
        u32 n;

        if (!get(f, off, 8u)) {
            return "READ ERROR";
        }
        n = le32(hdr + 4);
        if (tag(hdr, "fmt ")) {
            u32 want = n >= 26u ? 26u : 16u, fmt;

            if (n < 16u || !get(f, off + 8u, want)) {
                return "BAD WAV HEADER";
            }
            fmt = le16(hdr);
            if (fmt == 0xFFFEu && want == 26u) {
                fmt = le16(hdr + 24); /* WAVE_FORMAT_EXTENSIBLE sub format */
            }
            ch = le16(hdr + 2);
            if (fmt != 1u || le16(hdr + 14) != 16u) {
                return "NEED 16BIT PCM";
            }
            if (le32(hdr + 4) != MS_RATE) {
                return "NEED 48000 HZ";
            }
            if (ch != 1u && ch != 2u) {
                return "MONO/STEREO ONLY";
            }
        } else if (tag(hdr, "data")) {
            if (!ch) {
                return "BAD WAV HEADER";
            }
            if (n > size - off - 8u) {
                n = size - off - 8u;
            }
            ms_wav.data_off = off + 8u;
            ms_wav.frames = n >> ch; /* 2 or 4 bytes a frame */
            ms_wav.ch = (u8)ch;
            return ms_wav.frames ? 0 : "EMPTY WAV";
        }
        if (n >= size) {
            break;
        }
        off += 8u + n + (n & 1u);
    }
    return "BAD WAV HEADER";
}

int wk_select(void)
{
    const char *name;
    const char *err;
    u32 n, m;
    void *f;

    if (!count) {
        return 0;
    }
    name = ent[cursor];
    n = len(cwd);
    m = len(name);
    if (n + 1u + m >= sizeof cwd) {
        status = "PATH TOO LONG";
        return 0;
    }
    if (is_dir_name(name)) {
        cwd[n] = '/';
        copy(cwd + n + 1u, name);
        cwd[n + m] = 0; /* drop the trailing '/' */
        wk_open();
        return 0;
    }
    ms_wav.on = 0;
    copy(ms_wav.path, cwd);
    ms_wav.path[n] = '/';
    copy(ms_wav.path + n + 1u, name);
    f = F_OPEN(ms_wav.path, 1u);
    if (!f) {
        status = "CANNOT OPEN";
        return 0;
    }
    err = check_wav(f);
    (void)F_CLOSE(f);
    if (err) {
        status = err;
        return 0;
    }
    status = "";
    copy(picked, name);
    ms_wav.on = 1;
    return 1;
}
