/* File browser, see file_browse.h. No libc. */
#include "file_browse.h"
#include "core/stock.h"
#include "core/str.h"

/* FILINFO: fattrib u8 @8, long name @22 */
static unsigned char dir_obj[128] SEC_SMF __attribute__((aligned(8)));
static unsigned char info[320] SEC_SMF __attribute__((aligned(8)));

static u8 up(u8 c) { return (c >= 'a' && c <= 'z') ? (u8)(c - 32) : c; }

static int is_dir_name(const char *s) { u32 n = str_len(s); return n && s[n - 1u] == '/'; }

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

static void add(FileBrowse *b, const char *name, int dir)
{
    char e[FB_NAME];
    u32 n = str_len(name), i, j;

    if (b->count >= FB_MAX) {
        b->status = "LIST FULL";
        return;
    }
    if (n + 2u > FB_NAME) {
        b->status = "LONG NAMES HIDDEN";
        return;
    }
    ui_str_copy(e, name);
    if (dir) {
        e[n] = '/';
        e[n + 1u] = 0;
    }
    for (i = 0; i < b->count && before(b->ent[i], e); i++) {
    }
    for (j = b->count; j > i; j--) {
        ui_str_copy(b->ent[j], b->ent[j - 1u]);
    }
    ui_str_copy(b->ent[i], e);
    b->count++;
}

static int has_ext(const char *s, const char *ext)
{
    u32 n = str_len(s), m = str_len(ext), k;

    if (n <= m) {
        return 0;
    }
    for (k = 0; k < m; k++) {
        if (up((u8)s[n - m + k]) != (u8)ext[k]) {
            return 0;
        }
    }
    return 1;
}

static void list(FileBrowse *b)
{
    u32 k;

    b->count = 0;
    b->cursor = 0;
    b->status = "";
    if (F_OPENDIR(dir_obj, b->cwd) != 0u) {
        b->status = "NO FOLDER";
        ui_str_copy(b->cwd, b->top);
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
        if (name[0] == '.' || (info[FI_ATTR] & AM_HID_SYS) || (!dir && !has_ext(name, b->ext))) {
            continue;
        }
        add(b, name, dir);
    }
    (void)F_CLOSEDIR(dir_obj);
}

void fb_open(FileBrowse *b, const char *top, const char *start, const char *ext)
{
    b->top = top;
    b->ext = ext;
    if (b->magic != 0x46425257u) { /* .smfdata is junk until first use */
        b->magic = 0x46425257u;
        ui_str_copy(b->cwd, start);
        b->path[0] = 0;
    }
    list(b);
}

void fb_move(FileBrowse *b, int d)
{
    if (!b->count) {
        return;
    }
    b->status = "";
    if (d < 0) {
        b->cursor = b->cursor ? b->cursor - 1u : b->count - 1u;
    } else {
        b->cursor = b->cursor + 1u < b->count ? b->cursor + 1u : 0u;
    }
}

int fb_back(FileBrowse *b)
{
    u32 n = str_len(b->cwd);

    if (n <= str_len(b->top)) {
        return 0;
    }
    while (n && b->cwd[n - 1u] != '/') {
        n--;
    }
    b->cwd[n ? n - 1u : 0u] = 0;
    list(b);
    return 1;
}

int fb_enter(FileBrowse *b)
{
    const char *name;
    u32 n, m;

    if (!b->count) {
        return 0;
    }
    name = b->ent[b->cursor];
    n = str_len(b->cwd);
    m = str_len(name);
    if (n + 1u + m >= FB_PATH) {
        b->status = "PATH TOO LONG";
        return 0;
    }
    ui_str_copy(b->path, b->cwd);
    b->path[n] = '/';
    ui_str_copy(b->path + n + 1u, name);
    if (is_dir_name(name)) {
        ui_str_copy(b->cwd, b->path);
        b->cwd[n + m] = 0; /* drop the trailing '/' */
        list(b);
        return 0;
    }
    return 1;
}
