/* SMF export: writes one stored project sequence (track + scene) as .mid. */
#include "smf.h"
#include "smf_seq.h"
#include "smf_format.h"
#include "shared.h"

typedef void *(*file_open_fn)(const char *path, u32 mode);
typedef u32 (*file_write_fn)(void *fil, const void *buf, u32 *count);
typedef u32 (*file_close_fn)(void *fil);
typedef u32 (*file_unlink_fn)(const char *path);
typedef u32 (*file_mkdir_fn)(const char *path);

#define FILE_OPEN ((file_open_fn)FILE_OPEN_ADDR)
#define FILE_WRITE ((file_write_fn)FILE_WRITE_ADDR)
#define FILE_CLOSE ((file_close_fn)FILE_CLOSE_ADDR)
#define FILE_UNLINK ((file_unlink_fn)FILE_UNLINK_ADDR)
#define FILE_MKDIR ((file_mkdir_fn)FILE_MKDIR_ADDR)
#define MODE_APPEND 0x32u
#define GET_TEMPO_X10 ((int (*)(void))0xC1611428u)

static u32 smf_magic __attribute__((section(".smfdata")));
static unsigned char filebuf[512] __attribute__((section(".smfdata")));
static char path_tmp[40];
static char path_dst[40];
static u8 asking __attribute__((section(".smfdata")));

u8 smf_name_base[9] __attribute__((section(".smfdata")));
u8 smf_name_cursor __attribute__((section(".smfdata")));
char smf_status[24] __attribute__((section(".smfdata")));

static void set_status(const char *s)
{
    char *d = smf_status;
    while (*s && (d - smf_status) < 23) {
        *d++ = *s++;
    }
    *d = 0;
}

void smf_init(void)
{
    if (smf_magic == 0x534D4631u) {
        return;
    }
    asking = 0;
    smf_name_cursor = 0;
    smf_name_default();
    set_status("SMF IDLE");
    smf_magic = 0x534D4631u;
}

void smf_name_default(void)
{
    /* 4-char track name (from the project) + scene 0-F */
    char n[9];
    u32 i = 0;

    if (smf_src_kind < SEQ_KINDS) {
        i = seq_file_stem(smf_src_kind, n);
        n[i++] = "0123456789ABCDEF"[smf_src_seq & 15u];
    }
    while (i < 8u) {
        n[i++] = '_';
    }
    for (i = 0; i < 8u; i++) {
        smf_name_base[i] = (u8)n[i];
    }
    smf_name_base[8] = 0;
    smf_name_cursor = 0;
}

static void build_paths(void)
{
    const char *dir = "SmplTrek/Pool/SMF/";
    const char *tmp = "EXPORT.TMP";
    u32 i = 0;
    u32 j = 0;
    while (dir[i]) {
        path_dst[i] = dir[i];
        path_tmp[i] = dir[i];
        i++;
    }
    {
        u32 n = 8u;

        while (n > 1u && smf_name_base[n - 1u] == '_') {
            n--;
        }
        for (j = 0; j < n; j++) {
            path_dst[i + j] = (char)smf_name_base[j];
        }
        path_dst[i + n] = '.';
        path_dst[i + n + 1] = 'm';
        path_dst[i + n + 2] = 'i';
        path_dst[i + n + 3] = 'd';
        path_dst[i + n + 4] = 0;
    }
    j = 0;
    while (tmp[j]) {
        path_tmp[i + j] = tmp[j];
        j++;
    }
    path_tmp[i + j] = 0;
}

static unsigned at_tick(const void *ctx, unsigned track, unsigned tick, SmfEvent *out)
{
    (void)ctx;
    if (track != seq_track_inst(smf_src_kind)) {
        return 0;
    }
    return seq_tick_events(smf_src_kind, smf_src_seq, tick, out);
}

static int to_file(void *fil, const unsigned char *data, unsigned n)
{
    u32 count = n;

    return FILE_WRITE(fil, data, &count) != 0u || count != n;
}

static u32 write_path(const char *path)
{
    void *fil;
    u32 r, bpm;

    /* open before unlinking, so a card that opens nothing keeps the old file */
    fil = FILE_OPEN(path, MODE_APPEND);
    if (fil == 0 || FILE_CLOSE(fil) != 0u) {
        return 1u;
    }
    (void)FILE_UNLINK(path);
    fil = FILE_OPEN(path, MODE_APPEND);
    if (fil == 0) {
        return 1u;
    }
    bpm = (u32)GET_TEMPO_X10();
    if (bpm < 200u || bpm > 3000u) {
        bpm = 1200u;
    }
    r = (u32)smf_stream(at_tick, 0, seq_last_tick(smf_src_kind, smf_src_seq),
                        seq_clip_step_ticks(smf_src_kind, smf_src_seq), bpm,
                        1u << seq_track_inst(smf_src_kind),
                        filebuf, sizeof filebuf, to_file, fil);
    if (FILE_CLOSE(fil) != 0u || r != 0u) {
        return 2u;
    }
    return 0u;
}

u32 smf_src_kind = 0xFFu;   /* track slot, 0xFF = no tracks found */
u32 smf_src_seq;
u32 smf_src_notes;

void smf_pick_init(void)
{
    u32 k, q;
    set_status("SMF IDLE");
    smf_src_kind = 0xFFu;
    smf_src_seq = 0;
    smf_src_notes = 0;
    if (seq_scan() == 0u) {
        set_status("NO TRACKS");
        return;
    }
    /* open on the clip under the home screen cursor */
    k = seq_kind_of_track(*(volatile u32 *)0xC1503808u);
    q = *(volatile u32 *)0xC150380Cu;
    if ((k >= SEQ_KINDS || q >= SEQ_COUNT) && !seq_first_used(&k, &q)) {
        k = 0;
        q = 0;
    }
    smf_src_kind = k;
    smf_src_seq = q;
    smf_src_notes = seq_note_count(k, q);
}

void smf_pick_move(int dkind, int dseq)
{
    if (smf_src_kind == 0xFFu) {
        return;
    }
    if (dkind) {
        smf_src_kind = (smf_src_kind + 1u) % seq_track_count();
    }
    if (dseq) {
        smf_src_seq = (smf_src_seq + (dseq > 0 ? 1u : SEQ_COUNT - 1u)) % SEQ_COUNT;
    }
    smf_src_notes = seq_note_count(smf_src_kind, smf_src_seq);
}

static int write_seq(void)
{
    if (seq_note_count(smf_src_kind, smf_src_seq) == 0u) {
        set_status("NO NOTES");
        return 2;
    }
    (void)FILE_MKDIR("SmplTrek");
    (void)FILE_MKDIR("SmplTrek/Pool");
    (void)FILE_MKDIR("SmplTrek/Pool/SMF");
    build_paths();
    if (write_path(path_tmp) != 0u) {
        set_status("TMP ERR");
        return 2;
    }
    if (write_path(path_dst) != 0u) {
        set_status("KEEP TMP");
        return 2;
    }
    (void)FILE_UNLINK(path_tmp);
    set_status("SMF WROTE");
    return 0;
}

u32 smf_file_exists(const char *path)
{
    /* FILE_OPEN mode 1 (read, existing only): NULL when missing. UNVERIFIED on hw. */
    void *fil = FILE_OPEN(path, 1u);
    if (!fil) {
        return 0;
    }
    (void)FILE_CLOSE(fil);
    return 1;
}

int smf_commit(void)
{
    smf_init();
    build_paths();
    if (!smf_file_exists(path_dst)) {
        (void)write_seq();
        return 0;
    }
    asking = 1;
    set_status("OVERWRITE?");
    return 1;
}

void smf_overwrite_yes(void)
{
    if (!asking) {
        return;
    }
    asking = 0;
    (void)write_seq();
}

void smf_overwrite_no(void)
{
    asking = 0;
    set_status("SMF IDLE");
}
