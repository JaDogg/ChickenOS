/* STK kit file layout (pure, host-testable). See m_theory/write_stk.py. */
#ifndef STK_LAYOUT_H
#define STK_LAYOUT_H

#ifndef CHICKEN_HAVE_U8
typedef unsigned int u32;
typedef unsigned char u8;
#endif

#define STK_SAMPLE_RATE 48000u
#define STK_PRELUDE_BYTES 0x10A4u
#define STK_PAD_COUNT 15u

static inline void stk_put_u32_le(u8 *dst, u32 v)
{
    dst[0] = (u8)v;
    dst[1] = (u8)(v >> 8);
    dst[2] = (u8)(v >> 16);
    dst[3] = (u8)(v >> 24);
}

static inline void stk_put_tag(u8 *b, const char *t)
{
    b[0] = (u8)t[0];
    b[1] = (u8)t[1];
    b[2] = (u8)t[2];
    b[3] = (u8)t[3];
}

static inline u32 kit_pad_tail(u32 frames, u32 channels)
{
    return frames * 2u * channels & 2u;
}

static inline u32 kit_record_bytes(u32 frames, u32 channels)
{
    return 16u + 44u + frames * 2u * channels + kit_pad_tail(frames, channels);
}

static inline void kit_wav_header(u8 *b, u32 data_bytes, u32 channels)
{
    stk_put_tag(b, "RIFF");
    stk_put_u32_le(b + 4, 36u + data_bytes);
    stk_put_tag(b + 8, "WAVE");
    stk_put_tag(b + 12, "fmt ");
    stk_put_u32_le(b + 16, 16u);
    stk_put_u32_le(b + 20, 1u | (channels << 16));
    stk_put_u32_le(b + 24, STK_SAMPLE_RATE);
    stk_put_u32_le(b + 28, STK_SAMPLE_RATE * 2u * channels);
    stk_put_u32_le(b + 32, (2u * channels) | (16u << 16));
    stk_put_tag(b + 36, "data");
    stk_put_u32_le(b + 40, data_bytes);
}

static inline u32 kit_write_pad_headers(u8 *b, u32 pad, u32 frames, u32 channels)
{
    u32 n = 0;
    u32 data = frames * 2u * channels;
    u32 rec = kit_record_bytes(frames, channels);

    if (pad > 0u) {
        stk_put_tag(b, "ISDT");
        stk_put_u32_le(b + 4, rec);
        stk_put_u32_le(b + 8, pad);
        stk_put_u32_le(b + 12, 1u);
        n = 16u;
    }
    kit_wav_header(b + n, data, channels);
    return n + 44u;
}

static inline void kit_set_path(char *path, const u8 *name_base)
{
    static const char dir[] = "SmplTrek/Pool/Kit/";
    u32 i, j = 18u;

    for (i = 0; i < 18u; i++) {
        path[i] = dir[i];
    }
    for (i = 0; i < 8u && name_base[i] != 0; i++) {
        path[j++] = (char)name_base[i];
    }
    path[j++] = '.';
    path[j++] = 's';
    path[j++] = 't';
    path[j++] = 'k';
    path[j] = 0;
}

static inline void kit_path_to_tmp(char *tmp, const char *stk_path)
{
    u32 n = 0;

    while (stk_path[n] != 0) {
        tmp[n] = stk_path[n];
        n++;
    }
    tmp[n] = 0;
    tmp[n - 3u] = 't';
    tmp[n - 2u] = 'm';
    tmp[n - 1u] = 'p';
}

#define STK_DRUM_DIR_LEN 25u

static inline u8 kit_pad_color(u8 root_note, u8 pad_note, u8 slices)
{
    u32 d;

    if (slices) {
        return 2u;
    }
    d = (u32)pad_note - (u32)root_note;
    if (d % 12u == 0u) {
        return 22u;
    }
    return ((d / 12u) & 1u) ? 6u : 2u;
}

static inline void kit_write_prelude(u8 *b, const u8 *name_base, const u32 *rec_bytes,
                       const u8 *notes, u8 choke, u8 slices)
{
    static const u8 magic[16] = {'V', 'D', 'K', '0', 0, 0, 0, 0,
                                 0, 0, 0, 0, 0x10, 0, 0, 0};
    static const char dir[] = "SmplTrek/Pool/Audio/Drum/";
    u32 p, j, total, z;

    for (z = 0; z < STK_PRELUDE_BYTES; z++) {
        b[z] = z < 16u ? magic[z] : 0;
    }
    b[16] = 'K';
    b[17] = 'T';
    b[18] = 'D';
    b[19] = 'T';
    stk_put_u32_le(b + 20, 0x1084u);
    total = 0x1094u;
    for (p = 0; p < STK_PAD_COUNT; p++) {
        total += rec_bytes[p];
    }
    stk_put_u32_le(b + 4, total - 24u);
    stk_put_u32_le(b + 28, 1u);
    for (p = 0; p < STK_PAD_COUNT; p++) {
        u8 *e = b + 0x20u + p * 280u;
        u32 k = STK_DRUM_DIR_LEN;

        __builtin_memcpy(e, dir, STK_DRUM_DIR_LEN);
        for (j = 0; j < 8u && name_base[j] != 0; j++) {
            e[k++] = name_base[j];
        }
        e[k++] = '/';
        e[k++] = 'p';
        e[k++] = 'a';
        e[k++] = 'd';
        e[k++] = (u8)('0' + (p >= 10u ? 1u : 0u));
        e[k++] = (u8)('0' + (p >= 10u ? p - 10u : p));
        e[k++] = '.';
        e[k++] = 'w';
        e[k++] = 'a';
        e[k++] = 'v';
        e[256] = 100u;
        e[259] = 0x7F;
        e[273] = choke;
        e[274] = kit_pad_color(notes[0], notes[p], slices);
    }
    b[0x20u + 4200u + 8u] = 0x64;
    {
        u8 *t = b + 0x20u + 4212u;
        stk_put_tag(t, "ISDT");
        stk_put_u32_le(t + 4, rec_bytes[0]);
        stk_put_u32_le(t + 8, 0u);
        stk_put_u32_le(t + 12, 1u);
    }
}

#endif
