/* SMF export: writes one stored project sequence (track + scene) as .mid. */
#include "smf.h"
#include "smf_seq.h"
#include "smf_format.h"
#include "core/stock.h"
#include "core/str.h"
#include "core/file_replace.h"


static u32 smf_magic SEC_SMF;
static unsigned char filebuf[512] SEC_SMF;
static char path_tmp[40];
static char path_dst[40];
static u8 asking SEC_SMF;

u8 smf_name_base[9] SEC_SMF;
u8 smf_name_cursor SEC_SMF;
char smf_status[24] SEC_SMF;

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

    str_path_build_trim(path_dst, dir, (const char *)smf_name_base, 1u, ".mid");
    str_path_join(path_tmp, dir, "EXPORT.TMP");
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
    bpm = (u32)GET_TEMPO_X10();
    if (bpm < 200u || bpm > 3000u) {
        bpm = 1200u;
    }
    r = (u32)smf_stream(at_tick, 0, seq_last_tick(smf_src_kind, smf_src_seq),
                        seq_clip_step_ticks(smf_src_kind, smf_src_seq), bpm,
                        1u << seq_track_inst(smf_src_kind),
                        filebuf, sizeof filebuf, to_file, fil);
    if (r == 0u) {
        r = (u32)FILE_SYNC(fil);
    }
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
    k = seq_kind_of_track(CURSOR_TRACK);
    q = CURSOR_SCENE;
    if ((k >= SEQ_KINDS || q >= SEQ_COUNT) && !seq_first_used(&k, &q)) {
        k = 0;
        q = 0;
    }
    smf_src_kind = k;
    smf_src_seq = q;
    smf_src_notes = seq_note_count(k, q);
    smf_name_default();
}

void smf_pick_move(int dkind, int dseq)
{
    if (smf_src_kind == 0xFFu) {
        return;
    }
    if (dkind) {
        u32 n = seq_track_count();

        if (n) {
            smf_src_kind = (smf_src_kind + (dkind > 0 ? 1u : n - 1u)) % n;
        }
    }
    if (dseq) {
        smf_src_seq = (smf_src_seq + (dseq > 0 ? 1u : SEQ_COUNT - 1u)) % SEQ_COUNT;
    }
    smf_src_notes = seq_note_count(smf_src_kind, smf_src_seq);
    /* the name shown is this clip's, and the last clip's "WROTE" is not */
    smf_name_default();
    set_status("SMF IDLE");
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
    if (file_replace(path_tmp, path_dst) != 0u) {
        set_status("KEEP TMP");
        return 2;
    }
    set_status("SMF WROTE");
    return 0;
}

u32 smf_file_exists(const char *path)
{
    /* FILE_OPEN mode 1 (read, existing only): NULL when missing. UNVERIFIED on hw. */
    void *fil = FILE_OPEN(path, FS_MODE_READ);
    if (!fil) {
        return 0;
    }
    (void)FILE_CLOSE(fil);
    return 1;
}

int smf_export_ok(void)
{
    if (smf_src_kind >= SEQ_KINDS) {
        return 0;
    }
    smf_src_notes = seq_note_count(smf_src_kind, smf_src_seq);
    return smf_src_notes > 0u;
}

int smf_commit(void)
{
    int rc;

    smf_init();
    build_paths();
    if (smf_src_kind >= SEQ_KINDS) {
        set_status("NO TRACKS");
        return 2;
    }
    smf_src_notes = seq_note_count(smf_src_kind, smf_src_seq);
    if (smf_src_notes == 0u) {
        set_status("NO NOTES");
        return 2;
    }
    if (!smf_file_exists(path_dst)) {
        rc = write_seq();
        return rc == 0 ? 0 : 2;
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
