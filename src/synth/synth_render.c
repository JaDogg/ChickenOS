// File render, WAV, STK kit export, paths, and status text.
#include <stdint.h>
#include <stddef.h>

#include <enaga/dsp.h>

#include "macro_synth.h"
#include "synth_internal.h"
#include "stk_layout.h"
#include "core/file_replace.h"
#include "core/str.h"
#include "core/stock.h"
#include "name_edit.h"
#include "normalise.h"
#include "settings.h"

extern u8 synth_is_stepped(int pi);
extern u8 synth_pmax(int pi);

void put_u32_le(u8 *dst, u32 v)
{
    dst[0] = (u8)(v & 0xFFu);
    dst[1] = (u8)((v >> 8) & 0xFFu);
    dst[2] = (u8)((v >> 16) & 0xFFu);
    dst[3] = (u8)((v >> 24) & 0xFFu);
}
/* 44-byte RIFF header with placeholder lengths (patched at close), as V1. */
const u8 wav_header[44] = {
    'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
    'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
    0x80, 0xBB, 0x00, 0x00, /* 48000 sample rate */
    0x00, 0xEE, 0x02, 0x00, /* 192000 byte rate */
    4, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0
};

const char *const pool_dirs[3] = {
    "SmplTrek", "SmplTrek/Pool", "SmplTrek/Pool/Audio"
};
const char kit_dirs_k[3][20] = {"SmplTrek", "SmplTrek/Pool", "SmplTrek/Pool/Kit"};
/* LFO rates: cycles per beat (BPM fractions). */
/* File-exists check, plugged in by the launcher once D-exp-1 is answered.
 * NULL = unknown, so assume the file exists and always ask. */
ms_file_exists_fn file_exists_fn = 0;

/* Release frame for the file render (the AEG release knob's time before
 * the file end); audition uses 0xFFFFFFFF (no scheduled release —
 * note-off releases). */
u32 release_frame = 0xFFFFFFFFu;

void set_text_status(const char *text)
{
    char *s = ms_render.status;
    u32 i = 0;
    while (text[i] != 0 && i < 18u) {
        s[i] = text[i];
        i++;
    }
    s[i] = 0;
}

void set_progress_status(void)
{
    char *s = ms_render.status;
    s[0] = 'R'; s[1] = 'E'; s[2] = 'N'; s[3] = 'D'; s[4] = 'E'; s[5] = 'R';
    s[6] = ' ';
    str_put_u3(s + 7, ms_render.block_idx + 1u);
    s[10] = '/';
    str_put_u3(s + 11, ms_render.blocks_total);
    s[14] = 0;
}
/* --- render to WAV (chunked, V1's state machine generalised) --- */

static void *wav_fil = 0;

/* Shared with skipback.c so only one copy is linked. */
u32 ms_file_write(void *fil, const void *buf, u32 nbytes)
{
    u32 r;

    ms_render.wr_count = nbytes;
    r = FILE_WRITE(fil, buf, &ms_render.wr_count);
    if (r != 0u) {
        return r;
    }
    return ms_render.wr_count != nbytes ? 0xFFFFu : 0u; /* short write */
}

static u32 write_all(const void *buf, u32 nbytes)
{
    return ms_file_write(ms_render.fil, buf, nbytes);
}

static void wav_close(void)
{
    if (wav_fil != 0) {
        (void)FILE_CLOSE(wav_fil);
        wav_fil = 0;
    }
}

/* A kit is written under a temporary name and renamed when complete. */
static char kit_tmp[40];
static u32 kit_tmp_live;

static void kit_drop_tmp(void)
{
    if (kit_tmp_live) {
        (void)FILE_UNLINK(kit_tmp);
        kit_tmp_live = 0;
    }
}

/* NORMALISE ON: the finished temp file is scaled before it gets its name; the
 * render stays MS_R_RENDERING until that is done. */
static nz_job_t nz_job SEC_DATA = {0};
static u8 nz_live SEC_DATA = 0;

static void nz_drop(void)
{
    if (nz_live) {
        nz_abort(&nz_job);
        nz_live = 0;
    }
}

static void render_fail(u32 err)
{
    nz_drop();
    ms_render.err = err;
    wav_close();
    if (ms_render.fil != 0) {
        (void)FILE_SYNC(ms_render.fil);
        (void)FILE_CLOSE(ms_render.fil);
        ms_render.fil = 0;
    }
    kit_drop_tmp();
    release_frame = 0xFFFFFFFFu; /* else the next pad notes can release themselves */
    ms_render.kit = 0;
    ms_render.state = MS_R_ERROR;
    set_text_status("RENDER ERR");
}

void ms_render_init(void)
{
    u32 i;
    ms_render.magic = MS_MAGIC;
    ms_render.state = MS_R_IDLE;
    ms_render.frames_total = 0;
    ms_render.frame_in_file = 0;
    ms_render.block_idx = 0;
    ms_render.blocks_total = 0;
    ms_render.fil = 0;
    ms_render.err = 0;
    ms_render.wr_count = 0;
    ms_render.overwrite_ask = 0;
    ms_render.name_cursor = 0;
    for (i = 0; i < 8u; i++) {
        ms_render.name_base[i] = 0;
        ms_render.synth_name[i] = 0;
    }
    ms_render.filename[0] = 0;
    ms_render.path[0] = 0;
    ms_render.status[0] = 0;
    ms_render.kit = 0;
    ms_render.kit_pad = 0;
    release_frame = 0xFFFFFFFFu;
}

void ms_render_apply_name(void)
{
    str_path_build_trim(ms_render.path, "SmplTrek/Pool/Audio/",
                        (const char *)ms_render.synth_name, 0u, ".wav");
    str_path_build_trim(ms_render.filename, "", (const char *)ms_render.synth_name, 0u, ".wav");
}

/* 4 letters A-Z from an FNV-1a hash of the whole patch. */
void ms_param_hash4(char *out4)
{
    const u8 *b = (const u8 *)&ms_cfg;
    u32 h = 2166136261u;
    u32 i;
    /* rnd_ms is the last byte: left out at 0 so auto names stay as before */
    u32 n = sizeof(ms_cfg) - (ms_cfg.rnd_ms == 0u ? 1u : 0u);

    for (i = 0; i < n; i++) {
        h = (h ^ b[i]) * 16777619u;
    }
    for (i = 0; i < 4u; i++) {
        out4[i] = (char)('A' + (h % 26u));
        h /= 26u;
    }
}

void ms_name_set(const char *s)
{
    ne_set_cstr(s, ms_render.synth_name, &ms_render.name_cursor);
}

static void set_name_base_from_default(u8 note)
{
    char n[9];
    (void)note;
    n[0] = 'C'; n[1] = 'H'; n[2] = 'S'; n[3] = '-';
    ms_param_hash4(n + 4);
    n[8] = 0;
    ms_name_set(n);
}

static u32 render_frames(void)
{
    u32 n = ms_cfg.rnd_secs * MS_RATE + ms_cfg.rnd_ms * (MS_RATE / 1000u * MS_LEN_MS_STEP);

    /* 0 s 0 ms still renders one step */
    return n ? n : MS_RATE / 1000u * MS_LEN_MS_STEP;
}

/* Replace a file. Opening it first means a card that will not open files
 * keeps the old one (there is no rename to do better with). */
static void *open_fresh(const char *path)
{
    void *f = FILE_OPEN(path, FS_MODE_APPEND);

    if (f == 0 || FILE_CLOSE(f) != 0u) {
        return 0;
    }
    if (FILE_UNLINK(path) != 0u) {
        return 0; /* old file survives: never append to it */
    }
    return FILE_OPEN(path, FS_MODE_APPEND);
}

static u32 open_render_file(void)
{
    u32 r;
    float rel_ms;
    u32 rel_frames;
    ms_ring.active = 0; /* a ringing pad note shares the voices */
    ms_vec_begin(ms_cfg.rnd_pitch, 127, ms_cfg.rnd_name, 0);
    rel_ms = knob_ms(ms_cfg.aeg_r, 4000.0f);
    rel_frames = (u32)(rel_ms * 48.0f);
    /* Keep the attack. A release longer than the file used to start at
     * frame 0, so the envelope never opened and the WAV was silence.
     * The release now starts no earlier than a quarter of the way in
     * (at least 10 ms), and runs to the end. */
    {
        u32 hold = ms_render.frames_total / 4u;
        if (hold < 480u) {
            hold = 480u;
        }
        if (hold > ms_render.frames_total) {
            hold = 0u;
        }
        if (rel_frames > ms_render.frames_total - hold) {
            rel_frames = ms_render.frames_total - hold;
        }
    }
    release_frame = ms_render.frames_total - rel_frames;
    /* written under a temporary name, renamed when complete (the old file survives a failed render) */
    file_tmp_path(kit_tmp, ms_render.path);
    ms_render.fil = open_fresh(kit_tmp);
    if (ms_render.fil == 0) {
        return 0xFFFEu;
    }
    kit_tmp_live = 1;
    ms_render.block_idx = 0;
    ms_render.frame_in_file = 0;
    r = write_all(wav_header, 44u);
    if (r != 0u) {
        return r;
    }
    return 0u;
}

static u32 patch_render_header(void)
{
    u32 r;
    u32 data_bytes = ms_render.frames_total * 4u;
    put_u32_le(ms_render.size_buf, data_bytes);
    r = FILE_LSEEK(ms_render.fil, 40u);
    if (r != 0u) {
        return r;
    }
    r = write_all(ms_render.size_buf, 4u);
    if (r != 0u) {
        return r;
    }
    put_u32_le(ms_render.size_buf, 36u + data_bytes);
    r = FILE_LSEEK(ms_render.fil, 4u);
    if (r != 0u) {
        return r;
    }
    r = write_all(ms_render.size_buf, 4u);
    if (r != 0u) {
        return r;
    }
    return FILE_SYNC(ms_render.fil);
}

/* Closes the file whether or not the header could be finished. */
static u32 finish_render_file(void)
{
    u32 r = patch_render_header();
    u32 c = FILE_CLOSE(ms_render.fil);

    return r != 0u ? r : c;
}

int ms_kit_shift; /* WAV kits: semitones from the sample's note to ROOT */

/* --- STK kit job: 15 pads, each the synth voice at kit_notes[p] --- */

/* --- WAV source: pad p = the file repitched by (note[p] - note[0]) semitones --- */

#define WAV_PAD_MAX (2u * MS_RATE) /* same 2 s cap as the synth pads */
#define WAV_FADE 240u              /* 5 ms fade when the cap cuts the sample */
#define WAV_WIN_BYTES (MS_SUB_FRAMES * 4u) /* input window lives in sub_va */
#define WAV_SILENT 48u
#define WAV_SLICE_IN 48u           /* 1 ms fade in on a slice */

static u32 wav_win_at, wav_win_n;  /* frames held in the window */
static u32 wav_pos[3], wav_frac[3]; /* read position, frames 16.16; one per chord voice */
static u32 wav_step[3];             /* 16.16 */
static u32 wav_len;                /* output frames of the current pad */
static u32 wav_cut;                /* 1 = pad was truncated */

static float wav_semis(u32 p)
{
    if (ms_wav.on && ms_wav.slices) {
        return 0.0f; /* slices are never repitched */
    }
    return (float)((int)ms_render.kit_notes[p] - (int)ms_render.kit_notes[0] + ms_kit_shift);
}

static u32 kit_channels(void)
{
    return ms_wav.on && ms_wav.ch == 2u ? 2u : 1u;
}

static u32 kit_pad_frames(u32 p)
{
    u32 len;
    if (ms_wav.on && ms_wav.slices) {
        u32 n;
        if (p >= ms_wav.slices) {
            return WAV_SILENT; /* a pad with no slice */
        }
        n = ms_wav.cut[p + 1u] - ms_wav.cut[p];
        if (n == 0u) {
            return WAV_SILENT;
        }
        return n > WAV_PAD_MAX ? WAV_PAD_MAX : n;
    }
    if (ms_wav.on) {
        float st = wav_semis(p);
        float inv = st == 0.0f ? 1.0f : enaga_semitones(-st);
        u32 n = (u32)((float)(ms_wav.frames - 1u) * inv) + 1u;
        return n > WAV_PAD_MAX ? WAV_PAD_MAX : n;
    }
    len = render_frames();
    /* 2 s mono = 192 KB a pad, like the factory kits */
    return len > 2u * MS_RATE ? 2u * MS_RATE : len;
}

static void wav_start_pad(u32 p)
{
    float st = wav_semis(p);
    float inv = st == 0.0f ? 1.0f : enaga_semitones(-st);
    u32 v;
    for (v = 0; v < kit_nv; v++) {
        float up = v ? (float)((int)kit_up[(v - 1u) * 15u + p] - (int)ms_render.kit_notes[0] + ms_kit_shift) : st;
        float ratio = up == 0.0f ? 1.0f : enaga_semitones(up);
        wav_step[v] = (u32)(ratio * 65536.0f + 0.5f);
        wav_pos[v] = 0;
        wav_frac[v] = 0;
    }
    wav_len = kit_pad_frames(p);
    wav_cut = (u32)((float)(ms_wav.frames - 1u) * inv) + 1u > WAV_PAD_MAX;
    if (ms_wav.slices) {
        wav_pos[0] = p < ms_wav.slices ? ms_wav.cut[p] : 0u;
        wav_cut = 0;
    }
}

/* Make frames [lo, hi] (clamped to the file) available in the window. */
static u32 wav_need(u32 lo, u32 hi)
{
    u32 ch = ms_wav.ch;
    u32 cap = WAV_WIN_BYTES >> ch; /* 2048 mono, 1024 stereo frames */
    u32 n, bytes, got, r;
    if (hi >= ms_wav.frames) {
        hi = ms_wav.frames - 1u;
    }
    if (lo >= wav_win_at && hi < wav_win_at + wav_win_n) {
        return 0u;
    }
    n = ms_wav.frames - lo;
    if (n > cap) {
        n = cap;
    }
    bytes = n * 2u * ch;
    r = FILE_LSEEK(wav_fil, ms_wav.data_off + lo * 2u * ch);
    if (r != 0u) {
        return r;
    }
    got = bytes;
    CACHE_WBINV((u32)sub_va, WAV_WIN_BYTES, 0x7fffu, 1);
    r = FILE_READ(wav_fil, sub_va, &got);
    CACHE_WBINV((u32)sub_va, WAV_WIN_BYTES, 0x7fffu, 1);
    if (r != 0u) {
        return r;
    }
    if (got != bytes) {
        return 0xFFFDu;
    }
    wav_win_at = lo;
    wav_win_n = n;
    return 0u;
}

/* n output frames (interleaved) into obuf. Catmull-Rom; exact copy at ratio 1. */
static u32 wav_render(u32 n)
{
    u32 ch = ms_wav.ch;
    const short *in = (const short *)(const void *)sub_va;
    u32 k, c, q;
    for (q = 0; q < kit_nv; q++) { /* chord voices are summed at half level */
    for (k = 0; k < n; k++) {
        u32 i = wav_pos[q];
        u32 lo = i ? i - 1u : 0u;
        u32 frame = ms_render.frame_in_file + k;
        float t = (float)wav_frac[q] * (1.0f / 65536.0f);
        float gain = 1.0f;
        /* upper voices run out of file before the pad ends */
        int live = i < ms_wav.frames;
        u32 need = i + 2u < ms_wav.frames ? i + 2u : ms_wav.frames - 1u;
        u32 off[4], j;
        /* refill only when the taps leave the window */
        if (live && (lo < wav_win_at || need >= wav_win_at + wav_win_n)) {
            u32 r = wav_need(lo, i + 2u);
            if (r != 0u) {
                return r;
            }
        }
        if (wav_cut && frame + WAV_FADE >= wav_len) {
            gain = (float)(wav_len - 1u - frame) * (1.0f / (float)WAV_FADE);
        }
        if (ms_wav.slices) { /* fade both ends so cuts do not click */
            u32 left = wav_len - 1u - frame;
            if (ms_render.kit_pad >= ms_wav.slices) {
                gain = 0.0f;
            } else if (left < WAV_FADE) {
                gain = (float)left * (1.0f / (float)WAV_FADE);
            }
            if (frame < WAV_SLICE_IN) {
                gain *= (float)frame * (1.0f / (float)WAV_SLICE_IN);
            }
        }
        for (j = 0; j < 4u; j++) { /* sample offsets of the taps; ~0 = past the end */
            u32 at = j == 0u ? lo : i + j - 1u;
            off[j] = live && at < ms_wav.frames ? (at - wav_win_at) * ch : 0xFFFFFFFFu;
        }
        if (kit_nv > 1u) {
            gain *= 1.0f / (float)kit_nv;
        }
        for (c = 0; c < ch; c++) {
            float x[4], v;
            i32 s;
            for (j = 0; j < 4u; j++) {
                x[j] = off[j] != 0xFFFFFFFFu ? (float)in[off[j] + c] : 0.0f;
            }
            v = x[1] + 0.5f * t * (x[2] - x[0] +
                    t * (2.0f * x[0] - 5.0f * x[1] + 4.0f * x[2] - x[3] +
                    t * (3.0f * (x[1] - x[2]) + x[3] - x[0])));
            v *= gain;
            s = (i32)(v + (v >= 0.0f ? 0.5f : -0.5f));
            if (q) {
                s += (short)obuf[k * ch + c];
            }
            if (s < -32768) {
                s = -32768;
            } else if (s > 32767) {
                s = 32767;
            }
            obuf[k * ch + c] = (u16)(s & 0xFFFF);
        }
        wav_frac[q] += wav_step[q];
        wav_pos[q] += wav_frac[q] >> 16;
        wav_frac[q] &= 0xFFFFu;
    }
    }
    return 0u;
}

static void kit_set_release(u32 frames)
{
    float rel_ms = knob_ms(ms_cfg.aeg_r, 4000.0f);
    u32 rel = (u32)(rel_ms * 48.0f);
    u32 hold = frames / 4u;
    if (hold < 480u) {
        hold = 480u;
    }
    if (rel > frames - hold) {
        rel = frames - hold;
    }
    release_frame = frames - rel;
}


/* Record layout:
 * ISDT(16) + plain 44-byte WAV header + PCM + 0 or 2 zeros to a 4-byte
 * boundary. The ISDT size counts all four. */
/* Start of pad p: the headers go out as one write (pad 0's ISDT is part of
 * the prelude), then the voice restarts at the pad's note. */
static u32 kit_start_pad(u32 p)
{
    u8 *b = (u8 *)obuf;
    u32 frames = kit_pad_frames(p);
    u32 ch = kit_channels();
    u32 n = kit_write_pad_headers(b, p, frames, ch);
    CACHE_WB(b, n, 0x7fffu, 1);
    if (ms_wav.on) {
        wav_start_pad(p);
    } else {
        kit_voices_begin(p);
        kit_set_release(frames);
    }
    ms_render.frame_in_file = 0;
    return write_all(b, n);
}

static u32 ms_kit_write_prelude(void)
{
    u8 *b = (u8 *)obuf;
    u32 rec[15];
    u32 p;

    for (p = 0; p < 15u; p++) {
        rec[p] = kit_record_bytes(kit_pad_frames(p), kit_channels());
    }
    kit_write_prelude(b, ms_render.name_base, rec, ms_render.kit_notes, ms_kit_choke,
                      (u8)(ms_wav.on && ms_wav.slices));
    CACHE_WB(b, STK_PRELUDE_BYTES, 0x7fffu, 1);
    return write_all(b, STK_PRELUDE_BYTES);
}

/* Reject corrupt WAV-kit metadata before render touches cuts or frame math. */
static u32 kit_wav_validate(void)
{
    u32 i;

    if (!ms_wav.on) {
        return 0u;
    }
    if (ms_wav.frames == 0u) {
        return 0xFFF0u;
    }
    if (ms_wav.ch != 1u && ms_wav.ch != 2u) {
        return 0xFFF1u;
    }
    if (ms_kit_shift < -31 || ms_kit_shift > 31) {
        return 0xFFF2u;
    }
    if (!ms_wav.slices) {
        return 0u;
    }
    if (ms_wav.slices > 15u) {
        return 0xFFF3u;
    }
    for (i = 0; i < ms_wav.slices; i++) {
        u32 n;

        if (ms_wav.cut[i] >= ms_wav.cut[i + 1u]) {
            return 0xFFF4u;
        }
        n = ms_wav.cut[i + 1u] - ms_wav.cut[i];
        if (n < WAV_SLICE_IN) { /* the slicer goes down to SL_MIN_LEN (64) */
            return 0xFFF5u;
        }
    }
    if (ms_wav.cut[ms_wav.slices] > ms_wav.frames) {
        return 0xFFF6u;
    }
    return 0u;
}

static u32 kit_open(void)
{
    u32 r;
    ms_ring.active = 0; /* a ringing pad note shares the voices */
    if (ms_wav.on) { /* open the source before touching the old kit */
        r = kit_wav_validate();
        if (r != 0u) {
            return r;
        }
        wav_close();
        wav_fil = FILE_OPEN(ms_wav.path, FS_MODE_READ);
        if (wav_fil == 0) {
            return 0xFFFDu;
        }
    }
    file_tmp_path(kit_tmp, ms_render.path);
    ms_render.fil = open_fresh(kit_tmp);
    if (ms_render.fil == 0) {
        return 0xFFFEu;
    }
    kit_tmp_live = 1;
    r = ms_kit_write_prelude();
    if (r != 0u) {
        return r;
    }
    ms_render.kit_pad = 0;
    ms_render.block_idx = 0;
    ms_render.blocks_total = 15u;
    return kit_start_pad(0);
}

void ms_kit_begin(const u8 *notes, u32 nv)
{
    u32 i;
    if (notes == 0 || ms_render.state == MS_R_RENDERING) {
        return;
    }
    kit_nv = (u8)(nv == 3u && !(ms_wav.on && ms_wav.slices) ? 3u : 1u);
    for (i = 0; i < 30u; i++) {
        kit_up[i] = kit_nv == 3u ? notes[15u + i] : 0;
    }
    for (i = 0; i < 15u; i++) {
        ms_render.kit_notes[i] = notes[i];
    }
    for (i = 0; i < 3u; i++) {
        (void)FILE_MKDIR(kit_dirs_k[i]);
    }
    ms_render.kit = 1;
    kit_set_path(ms_render.path, ms_render.name_base);
    ms_render.state = MS_R_OVERWRITE_ASK;
    if (file_exists_fn && !file_exists_fn(ms_render.path)) {
        u32 r = kit_open();
        if (r != 0u) {
            render_fail(r);
            return;
        }
        ms_render.state = MS_R_RENDERING;
        set_text_status("KIT 01/15");
        return;
    }
    ms_render.overwrite_ask = 1;
    set_text_status("OVERWRITE?");
}

static void kit_status(void)
{
    char *s = ms_render.status;
    u32 p = (u32)ms_render.kit_pad + 1u;
    s[0] = 'K'; s[1] = 'I'; s[2] = 'T'; s[3] = ' ';
    s[4] = (char)('0' + (p >= 10u ? 1u : 0u));
    s[5] = (char)('0' + (p >= 10u ? p - 10u : p));
    s[6] = '/'; s[7] = '1'; s[8] = '5'; s[9] = 0;
}

/* One draw visit: up to 8192 mono frames, 2048 a file_write. */
static void nz_begin(const nz_span_t *spans, u32 n)
{
    kit_tmp_live = 0; /* the job owns the temp file now */
    if (nz_start(&nz_job, kit_tmp, ms_render.path, spans, n) == NZ_ERR) {
        render_fail(0xFFFCu);
        return;
    }
    nz_live = 1;
    set_text_status("NORMALISING");
}

/* PCM of each pad in the finished kit, laid out as written above. */
static void kit_normalise(void)
{
    nz_span_t spans[15];
    u32 off = STK_PRELUDE_BYTES; /* ends with pad 0's ISDT */
    u32 ch = kit_channels();
    u32 p;

    for (p = 0; p < 15u; p++) {
        u32 frames = kit_pad_frames(p);

        off += p ? 60u : 44u;
        spans[p].off = off;
        spans[p].bytes = frames * 2u * ch;
        off += spans[p].bytes + kit_pad_tail(frames, ch);
    }
    nz_begin(spans, 15u);
}

static u32 nz_render_step(void)
{
    u32 st = nz_step(&nz_job);

    if (st == NZ_RUN) {
        return ms_render.state;
    }
    if (st != NZ_DONE) {
        render_fail(0xFFFCu);
        return ms_render.state;
    }
    nz_live = 0;
    set_text_status(ms_render.kit ? "KIT DONE" : "RENDER DONE");
    ms_render.kit = 0;
    ms_render.state = MS_R_DONE;
    return ms_render.state;
}

static u32 kit_step(void)
{
    u32 budget = ms_wav.on ? MS_BLOCK_FRAMES : MS_BLOCK_FRAMES * MS_BLOCKS_PER_VISIT;
    wav_win_n = 0; /* sub_va may have been used since the last visit */
    while (budget > 0u && ms_render.state == MS_R_RENDERING) {
        u32 frames = kit_pad_frames(ms_render.kit_pad);
        u32 ch = kit_channels();
        u32 left = frames - ms_render.frame_in_file;
        u32 n = left < 2048u ? left : 2048u;
        u32 done = 0;
        u32 r;
        if (ms_wav.on) {
            r = wav_render(n);
            if (r != 0u) {
                render_fail(r);
                return ms_render.state;
            }
            done = n;
            ms_render.frame_in_file += n;
        }
        while (done < n) {
            u32 m = n - done;
            u32 i;
            if (m > MS_SUB_FRAMES) {
                m = MS_SUB_FRAMES;
            }
            kit_voices_render(m);
            for (i = 0; i < m; i++) {
                i32 s;
                float v = sub_work[i];
                if (v < -1.0f) {
                    v = -1.0f;
                } else if (v > 1.0f) {
                    v = 1.0f;
                }
                s = (i32)(v * 32767.0f + (v >= 0.0f ? 0.5f : -0.5f));
                obuf[done + i] = (u16)(s & 0xFFFF);
            }
            done += m;
            ms_render.frame_in_file += m;
        }
        CACHE_WB(obuf, n * 2u * ch, 0x7fffu, 1);
        r = write_all(obuf, n * 2u * ch);
        if (r != 0u) {
            render_fail(r);
            return ms_render.state;
        }
        budget = budget > n ? budget - n : 0u;
        if (ms_render.frame_in_file >= frames) {
            if (kit_pad_tail(kit_pad_frames(ms_render.kit_pad), kit_channels()) != 0u) {
                static const u8 zeros[2] = {0, 0};
                r = write_all(zeros, 2u);
                if (r != 0u) {
                    render_fail(r);
                    return ms_render.state;
                }
            }
            ms_render.kit_pad++;
            ms_render.block_idx = ms_render.kit_pad;
            if (ms_render.kit_pad >= 15u) {
                r = FILE_SYNC(ms_render.fil);
                {
                    u32 cl = FILE_CLOSE(ms_render.fil);

                    r = r != 0u ? r : cl;
                }
                ms_render.fil = 0;
                wav_close();
                release_frame = 0xFFFFFFFFu;
                if (r == 0u && st_normalise) {
                    kit_normalise();
                    return ms_render.state;
                }
                if (r == 0u) {
                    r = file_replace(kit_tmp, ms_render.path);
                    /* from here the temp file is the only copy: keep it */
                    kit_tmp_live = 0;
                }
                if (r != 0u) {
                    render_fail(r);
                    return ms_render.state;
                }
                ms_render.kit = 0;
                ms_render.state = MS_R_DONE;
                set_text_status("KIT DONE");
                return ms_render.state;
            }
            r = kit_start_pad(ms_render.kit_pad);
            if (r != 0u) {
                render_fail(r);
                return ms_render.state;
            }
        }
    }
    kit_status();
    return ms_render.state;
}

void ms_render_begin(const ms_config_t *c)
{
    u32 i;
    u32 exists;
    (void)c;
    if (ms_render.state == MS_R_RENDERING) {
        return; /* one render at a time */
    }
    ms_render.kit = 0;
    kit_tmp_live = 0;
    for (i = 0; i < 3u; i++) {
        (void)FILE_MKDIR(pool_dirs[i]); /* ignore: may already exist */
    }
    ms_render_apply_name();
    /* Never silently overwrite: check first, ask if it exists. The
     * default (no check plugged in) assumes it exists, so the popup
     * always shows until D-exp-1 pins the real primitive. */
    exists = file_exists_fn ? file_exists_fn(ms_render.path) : 1u;
    if (exists) {
        ms_render.state = MS_R_OVERWRITE_ASK;
        ms_render.overwrite_ask = 1;
        set_text_status("OVERWRITE?");
        return;
    }
    ms_render.frames_total = render_frames();
    ms_render.blocks_total = (ms_render.frames_total + MS_BLOCK_FRAMES - 1u) / MS_BLOCK_FRAMES;
    if (open_render_file() != 0u) {
        render_fail(0xFFFEu);
        return;
    }
    ms_render.state = MS_R_RENDERING;
    set_progress_status();
}

void ms_overwrite_confirm(void)
{
    u32 r;
    if (ms_render.state != MS_R_OVERWRITE_ASK) {
        return;
    }
    ms_render.overwrite_ask = 0;
    if (ms_render.kit) {
        r = kit_open();
        if (r != 0u) {
            render_fail(r);
            return;
        }
        ms_render.state = MS_R_RENDERING;
        kit_status();
        return;
    }
    ms_render.frames_total = render_frames();
    ms_render.blocks_total = (ms_render.frames_total + MS_BLOCK_FRAMES - 1u) / MS_BLOCK_FRAMES;
    r = open_render_file(); /* unlinks first, then opens */
    if (r != 0u) {
        render_fail(r);
        return;
    }
    ms_render.state = MS_R_RENDERING;
    set_progress_status();
}

void ms_overwrite_cancel(void)
{
    if (ms_render.state != MS_R_OVERWRITE_ASK) {
        return;
    }
    if (ms_render.fil != 0) {
        (void)FILE_CLOSE(ms_render.fil);
        ms_render.fil = 0;
    }
    wav_close();
    ms_render.overwrite_ask = 0;
    ms_render.kit = 0;
    ms_render.state = MS_R_IDLE; /* back to the filename pane */
    set_text_status("RENDER ARMED");
}

void ms_render_abort(void)
{
    if (ms_render.fil != 0) {
        (void)FILE_SYNC(ms_render.fil);
        (void)FILE_CLOSE(ms_render.fil);
        ms_render.fil = 0;
    }
    wav_close();
    kit_drop_tmp();
    nz_drop();
    ms_render.kit = 0;
    ms_render.state = MS_R_IDLE;
    release_frame = 0xFFFFFFFFu;
    set_text_status("RENDER ARMED");
}

/* One draw visit's work: up to MS_BLOCKS_PER_VISIT blocks of 4096 frames.
 * The voice renders in 1024-frame sub-blocks; every 2048 frames
 * (two sub-blocks, 16 KiB) is one file_write — four writes per visit,
 * the same 32 KiB per visit V1 wrote. */
u32 ms_render_step(void)
{
    u32 b;
    if (ms_render.state != MS_R_RENDERING) {
        return ms_render.state;
    }
    if (nz_live) {
        return nz_render_step();
    }
    if (ms_render.kit) {
        return kit_step();
    }
    /* Do not Cache_wbInv the staging buffer before the write. That
     * dropped the samples and the file came back all zeros. file_write
     * copies from the CPU's view of the buffer, which already has them. */
    ms_dbg_phase = 2;
    for (b = 0; b < MS_BLOCKS_PER_VISIT; b++) {
        u32 remaining = ms_render.frames_total - ms_render.frame_in_file;
        u32 n = remaining < MS_BLOCK_FRAMES ? remaining : MS_BLOCK_FRAMES;
        u32 sub = 0;
        u32 chunk_frames = 0; /* frames staged in obuf since the last write */
        u32 r;
        if (n == 0u) {
            break;
        }
        while (sub < n) {
            u32 m = n - sub;
            u32 i;
            if (m > MS_SUB_FRAMES) {
                m = MS_SUB_FRAMES;
            }
            ms_dbg_phase = 3;
            ms_vec_render(m);
            ms_dbg_phase = 4;
            /* sub_work (float mono) -> obuf (stereo int16) at the
             * current chunk offset (chunk_frames * 2 u16 per frame). */
            for (i = 0; i < m; i++) {
                i32 s;
                float v = sub_work[i];
                if (v < -1.0f) {
                    v = -1.0f;
                } else if (v > 1.0f) {
                    v = 1.0f;
                }
                s = (i32)(v * 32767.0f + (v >= 0.0f ? 0.5f : -0.5f));
                obuf[chunk_frames * 2u + i * 2u] = (u16)(s & 0xFFFF);
                obuf[chunk_frames * 2u + i * 2u + 1u] = (u16)(s & 0xFFFF);
            }
            sub += m;
            ms_render.frame_in_file += m;
            chunk_frames += m;
            if (chunk_frames == OBUF_STEREO_FRAMES || sub >= n) {
                if (ms_obuf_probe == 0u) {
                    ms_obuf_probe = (u32)obuf[0] | ((u32)obuf[1] << 16);
                    if (ms_obuf_probe == 0u) {
                        ms_obuf_probe = 0x80000000u;
                    }
                }
                /* file_write DMAs from RAM. Write the staging buffer back
                 * first (0xC16ACA20, the writeback the SD driver uses
                 * before a write). wbInv here discarded the samples. */
                ms_dbg_phase = 5;
                CACHE_WB(obuf, chunk_frames * 4u, 0x7fffu, 1);
                ms_dbg_phase = 6;
                r = write_all(obuf, chunk_frames * 4u);
                ms_dbg_phase = 7;
                if (r != 0u) {
                    render_fail(r);
                    return ms_render.state;
                }
                chunk_frames = 0;
            }
            if (ms_render.frame_in_file >= ms_render.frames_total) {
                break;
            }
        }
        ms_render.block_idx++;
        if (ms_render.frame_in_file >= ms_render.frames_total) {
            r = finish_render_file();
            ms_render.fil = 0;
            release_frame = 0xFFFFFFFFu;
            if (r == 0u && st_normalise) {
                nz_span_t span = {44u, ms_render.frames_total * 4u};

                nz_begin(&span, 1u);
                return ms_render.state;
            }
            if (r == 0u) {
                r = file_replace(kit_tmp, ms_render.path);
                kit_tmp_live = 0; /* on failure the tmp is the only copy: keep it */
            }
            if (r != 0u) {
                render_fail(r);
                return ms_render.state;
            }
            ms_render.state = MS_R_DONE;
            set_text_status("RENDER DONE");
            return ms_render.state;
        }
    }
    set_progress_status();
    return ms_render.state;
}

void ms_set_file_exists_fn(ms_file_exists_fn fn)
{
    file_exists_fn = fn;
}

/* The launcher calls this once on entry to the synth window: defaults
 * for a fresh boot, filename from the current pitch. */
void ms_render_arm_defaults(void)
{
    set_name_base_from_default(ms_cfg.rnd_pitch);
    ms_render_apply_name();
    set_text_status("RENDER ARMED");
}
