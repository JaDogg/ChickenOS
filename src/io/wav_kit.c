/* STK KIT from WAV: pick a file under SmplTrek/Pool, accept only what the synth
 * renders: 48 kHz 16-bit PCM, mono or stereo. No libc. */
#include "wav_kit.h"
#include "core/stock.h"
#include "core/str.h"
#include "file_browse.h"


#define TOP "SmplTrek/Pool"

static FileBrowse wk_fb SEC_SMF;
static unsigned char hdr[64] SEC_SMF __attribute__((aligned(8)));
static char picked[FB_NAME] SEC_BIG; /* zero-filled on load */

unsigned wk_count(void) { return wk_fb.count; }
unsigned wk_cursor(void) { return wk_fb.cursor; }
const char *wk_name(unsigned i) { return i < wk_fb.count ? wk_fb.ent[i] : ""; }
const char *wk_status(void) { return wk_fb.status ? wk_fb.status : ""; }
const char *wk_picked(void) { return picked; }

void wk_open(void) { fb_open(&wk_fb, TOP, TOP, ".WAV"); }
void wk_move(int d) { fb_move(&wk_fb, d); }
int wk_back(void) { return fb_back(&wk_fb); }

static u32 le16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 le32(const u8 *p) { return le16(p) | (le16(p + 2) << 16); }
static int tag(const u8 *p, const char *t)
{
    return p[0] == (u8)t[0] && p[1] == (u8)t[1] && p[2] == (u8)t[2] && p[3] == (u8)t[3];
}

static int get(void *f, u32 off, u32 n)
{
    u32 got = n;
    return FILE_LSEEK(f, off) == 0u && FILE_READ(f, hdr, &got) == 0u && got == n;
}

/* 0 = usable (fills data_off/frames/ch), else the reason */
static const char *check_wav(void *f)
{
    u32 size = FILE_SIZE(f);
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
    const char *err;
    void *f;
    ms_wav_src_t saved;
    char path[FB_PATH];

    if (!fb_enter(&wk_fb)) {
        return 0;
    }
    ui_str_copy(path, wk_fb.path);
    f = FILE_OPEN(path, FS_MODE_READ);
    if (!f) {
        wk_fb.status = "CANNOT OPEN";
        return 0;
    }
    saved = ms_wav;
    err = check_wav(f);
    (void)FILE_CLOSE(f);
    if (err) {
        ms_wav = saved;
        wk_fb.status = err;
        return 0;
    }
    wk_fb.status = "";
    ui_str_copy(ms_wav.path, path);
    ui_str_copy(picked, wk_fb.path + str_len(wk_fb.cwd) + 1u);
    ms_wav.on = 1;
    return 1;
}
