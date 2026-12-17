/* Synth preset (engine + vector) save/load to the card. File API addresses and semantics are
 * verified in the emulator; hardware still unverified.
 * Write pattern matches smf.c: unlink, then FILE_OPEN mode 0x32 (append). */
#include "preset_file.h"
#include "shared.h"
#include "ui_synth.h"
#include "ui_presets.h"

typedef void *(*file_open_fn)(const char *path, u32 mode);
typedef u32 (*file_rw_fn)(void *fil, void *buf, u32 *count);
typedef u32 (*file_close_fn)(void *fil);
typedef u32 (*file_unlink_fn)(const char *path);
typedef u32 (*file_mkdir_fn)(const char *path);

#define FILE_OPEN_P ((file_open_fn)FILE_OPEN_ADDR)
#define FILE_READ_P ((file_rw_fn)0xC1602B80u)
#define FILE_WRITE_P ((file_rw_fn)0xC1602AE0u)
#define FILE_CLOSE_P ((file_close_fn)0xC1602B0Cu)
#define FILE_UNLINK_P ((file_unlink_fn)0xC1602A7Cu)
#define FILE_MKDIR_P ((file_mkdir_fn)0xC1602B04u)

#define PF_MODE_READ 1u
#define PF_MODE_APPEND 0x32u

u16 pf_used;
char pf_slot_name[PF_SLOTS][9];
char pf_status[24];
u8 pf_corner_name[4][9];
u8 pf_preset_name[9];
static u8 names_ready;
/* card I/O buffer in payload RAM, not the task stack (as smf.c's filebuf) */
static u8 pf_buf[PF_VEC_MAX + 1u] __attribute__((section(".smfdata")));

void pf_set_status(const char *s)
{
    u32 i = 0;

    while (s[i] && i < 23u) {
        pf_status[i] = s[i];
        i++;
    }
    pf_status[i] = 0;
}

void pf_names_init(void)
{
    u32 j, i;
    static const char def[] = "CORNER_A";

    if (names_ready) {
        return;
    }
    for (j = 0; j < 4u; j++) {
        for (i = 0; i < PF_NAME; i++) {
            pf_corner_name[j][i] = (u8)def[i];
        }
        pf_corner_name[j][7] = (u8)('A' + j);
        pf_corner_name[j][8] = 0;
    }
    names_ready = 1;
}

void pf_names_reset(void)
{
    names_ready = 0;
    pf_names_init();
}

static u8 clean(u8 c)
{
    return (c >= 0x20u && c < 0x7Fu) ? c : (u8)'_';
}

void pf_path(u8 kind, u8 slot, char *out)
{
    static const char base[] = "SmplTrek/Preset/";
    u32 i = 0;
    u8 n = (u8)(slot + 1u);

    while (base[i]) {
        out[i] = base[i];
        i++;
    }
    out[i++] = kind == PF_VECTOR ? 'V' : 'E';
    out[i++] = kind == PF_VECTOR ? 'E' : 'N';
    out[i++] = kind == PF_VECTOR ? 'C' : 'G';
    out[i++] = '_';
    out[i++] = (char)('0' + (n >= 10u));
    out[i++] = (char)('0' + (n >= 10u ? n - 10u : n));
    out[i++] = '.';
    out[i++] = 'P';
    out[i++] = 'R';
    out[i++] = 'S';
    out[i] = 0;
}

/* corner j's voice, same mapping as macro_synth.c vec_slot()/vec_corner() */
static const ms_config_t *corner_cfg(u32 j)
{
    u8 v = j == 0u ? ms_cfg.dna_save : j == 1u ? ms_cfg.dna_load
         : j == 2u ? ms_cfg.dna_brda : ms_cfg.dna_brdb;

    return j == (u32)(ms_vec_edit & 3u) ? &ms_cfg : &ms_slots[v & 7u];
}

static ms_config_t *corner_slot_cfg(u32 j)
{
    u8 v = j == 0u ? ms_cfg.dna_save : j == 1u ? ms_cfg.dna_load
         : j == 2u ? ms_cfg.dna_brda : ms_cfg.dna_brdb;

    return &ms_slots[v & 7u];
}

static void put_name(u8 *out, const u8 *name)
{
    u32 i;

    for (i = 0; i < PF_NAME; i++) {
        out[i] = clean(name[i] ? name[i] : (u8)'_');
    }
}

static void get_name(u8 *name9, const u8 *in)
{
    u32 i;

    for (i = 0; i < PF_NAME; i++) {
        name9[i] = clean(in[i]);
    }
    name9[PF_NAME] = 0;
}

static u8 clamp_param(u32 i, u8 v)
{
    u8 hi = ui_synth_pmax((u8)i);

    return v > hi ? hi : v;
}

u32 pf_encode_engine(const ms_config_t *c, const u8 *name, u8 *out)
{
    u32 i;

    out[0] = 'C';
    out[1] = 'H';
    out[2] = 'K';
    out[3] = 'E';
    out[4] = PF_VERSION;
    out[5] = (u8)PF_ENG_PARAMS;
    put_name(out + PF_ENG_HDR, name);
    for (i = 0; i < PF_ENG_PARAMS; i++) {
        out[PF_ENG_HDR + PF_NAME + i] = MS_PARAM(c, i);
    }
    return PF_ENG_MAX;
}

int pf_decode_engine(const u8 *buf, u32 n, ms_config_t *c, u8 *name9)
{
    u32 i, cnt;
    ms_config_t t;

    if (n < PF_ENG_HDR + PF_NAME || buf[0] != 'C' || buf[1] != 'H' || buf[2] != 'K' ||
        buf[3] != 'E' || buf[4] != PF_VERSION) {
        return PF_ERR_FORMAT;
    }
    cnt = buf[5];
    if (cnt > PF_ENG_PARAMS || n < PF_ENG_HDR + PF_NAME + cnt) {
        return PF_ERR_FORMAT;
    }
    ms_config_copy(&t, c);   /* vector params + any param beyond cnt stay as they are */
    for (i = 0; i < cnt; i++) {
        MS_PARAM(&t, i) = clamp_param(i, buf[PF_ENG_HDR + PF_NAME + i]);
    }
    ms_config_copy(c, &t);
    get_name(name9, buf + PF_ENG_HDR);
    return PF_OK;
}

/* corner j as the VECTOR tab shows it: its own name, else its slot's label */
static void shown_name(u32 j, u8 *out8)
{
    static const char def[] = "CORNER_";
    const char *s = (const char *)pf_corner_name[j];
    u32 i;

    for (i = 0; i < 7u && s[i] == def[i]; i++) {
    }
    if (s[0] == 0 || i == 7u) {
        s = ui_slot_name((u8)((u32)(corner_slot_cfg(j) - ms_slots)));
    }
    for (i = 0; i < PF_NAME; i++) {
        out8[i] = *s ? clean((u8)*s++) : (u8)'_';
    }
}

u32 pf_encode_vector(u8 *out)
{
    u32 i, j;
    u8 *p;

    pf_names_init();
    out[0] = 'C';
    out[1] = 'H';
    out[2] = 'K';
    out[3] = 'V';
    out[4] = PF_VEC_VERSION;
    out[5] = (u8)PF_ENG_PARAMS;
    out[6] = (u8)(ms_vec_edit & 3u);
    out[7] = (u8)PF_VEC_PARAMS;
    p = out + PF_VEC_HDR;
    put_name(p, pf_preset_name);
    p += PF_NAME;
    for (j = 0; j < 4u; j++) {
        shown_name(j, p);
        p += PF_NAME;
    }
    for (i = 0; i < PF_VEC_PARAMS; i++) {
        *p++ = MS_PARAM(&ms_cfg, PF_ENG_PARAMS + i);
    }
    for (j = 0; j < 4u; j++) {
        const ms_config_t *c = corner_cfg(j);

        for (i = 0; i < PF_ENG_PARAMS; i++) {
            *p++ = MS_PARAM(c, i);
        }
    }
    return (u32)(p - out);
}

int pf_decode_vector(const u8 *buf, u32 n)
{
    u32 i, j, cnt, vcnt, edit;
    ms_config_t t[4];
    u8 vv[PF_VEC_PARAMS];
    u8 names[4][9];
    const u8 *p;

    if (n < PF_VEC_HDR || buf[0] != 'C' || buf[1] != 'H' || buf[2] != 'K' || buf[3] != 'V' ||
        buf[4] != PF_VEC_VERSION) {
        return PF_ERR_FORMAT;
    }
    cnt = buf[5];
    edit = buf[6] & 3u;
    vcnt = buf[7];
    if (cnt > PF_ENG_PARAMS || vcnt > PF_VEC_PARAMS ||
        n < PF_VEC_HDR + 5u * PF_NAME + vcnt + 4u * cnt) {
        return PF_ERR_FORMAT;
    }
    p = buf + PF_VEC_HDR + PF_NAME; /* the preset name is only for the list */
    for (j = 0; j < 4u; j++) {
        get_name(names[j], p);
        p += PF_NAME;
    }
    for (i = 0; i < PF_VEC_PARAMS; i++) {   /* vector params beyond vcnt keep live values */
        vv[i] = i < vcnt ? clamp_param(PF_ENG_PARAMS + i, p[i]) : i >= PF_VEC_PARAMS - 2u ? 0u /* older file: LFO shapes = sine */
                                                        : MS_PARAM(&ms_cfg, PF_ENG_PARAMS + i);
    }
    p += vcnt;
    for (j = 0; j < 4u; j++) {
        ms_config_defaults(&t[j]);
        for (i = 0; i < cnt; i++) {
            MS_PARAM(&t[j], i) = clamp_param(i, p[i]);
        }
        p += cnt;
    }
    /* valid: apply. Vector params first (they pick each corner's slot). */
    for (i = 0; i < PF_VEC_PARAMS; i++) {
        MS_PARAM(&ms_cfg, PF_ENG_PARAMS + i) = vv[i];
    }
    ms_vec_edit = (u8)edit;
    for (j = 0; j < 4u; j++) {
        for (i = 0; i < 9u; i++) {
            pf_corner_name[j][i] = names[j][i];
        }
        if (j != edit) {
            ms_config_copy(corner_slot_cfg(j), &t[j]);
        }
    }
    for (i = 0; i < PF_ENG_PARAMS; i++) {
        MS_PARAM(&ms_cfg, i) = MS_PARAM(&t[edit], i);
    }
    ms_vec_commit();   /* edit buffer wins if two corners share a slot */
    for (j = 0; j < 4u; j++) {
        ui_slot_rename_user((u8)((u32)(corner_slot_cfg(j) - ms_slots)));
    }
    names_ready = 1;
    return PF_OK;
}

static void read_name(u8 kind, u8 slot)
{
    char path[28];
    void *f;
    u32 cnt = 16u, i;
    u8 *buf = pf_buf;
    u8 off = kind == PF_VECTOR ? PF_VEC_HDR : PF_ENG_HDR;
    char *d = pf_slot_name[slot];

    d[0] = 0;
    pf_path(kind, slot, path);
    f = FILE_OPEN_P(path, PF_MODE_READ);
    if (!f) {
        return;
    }
    pf_used |= (u16)(1u << slot);
    if (FILE_READ_P(f, buf, &cnt) == 0u && cnt >= (u32)off + PF_NAME) {
        for (i = 0; i < PF_NAME; i++) {
            d[i] = (char)clean(buf[off + i]);
        }
        d[PF_NAME] = 0;
    }
    (void)FILE_CLOSE_P(f);
}

void pf_scan(u8 kind)
{
    u8 s;

    pf_used = 0;
    for (s = 0; s < PF_SLOTS; s++) {
        read_name(kind, s);
    }
}

static int write_file(const char *path, u8 *buf, u32 n)
{
    void *f;
    u32 cnt, r;

    /* open before unlinking, so a card that opens nothing keeps the old file */
    f = FILE_OPEN_P(path, PF_MODE_APPEND);
    if (f && FILE_CLOSE_P(f) == 0u) {
        (void)FILE_UNLINK_P(path);
        f = FILE_OPEN_P(path, PF_MODE_APPEND);
    } else {
        f = 0;
    }
    if (!f) {
        pf_set_status("OPEN FAIL");
        return PF_ERR_OPEN;
    }
    cnt = n;
    r = FILE_WRITE_P(f, buf, &cnt);
    if (FILE_CLOSE_P(f) != 0u || r != 0u || cnt != n) {
        pf_set_status("WRITE FAIL");
        return PF_ERR_IO;
    }
    return PF_OK;
}

int pf_save(u8 kind, u8 slot)
{
    u8 *buf = pf_buf;
    char path[28];
    u32 n;
    int rc;

    if (slot >= PF_SLOTS) {
        return PF_ERR_EMPTY;
    }
    pf_names_init();
    if (kind == PF_VECTOR) {
        /* overwriting keeps the slot's name; a new slot is PRESETnn */
        static const char fresh[] = "PRESET";
        u32 i;

        for (i = 0; i < PF_NAME; i++) {
            pf_preset_name[i] = (pf_used >> slot) & 1u ? (u8)pf_slot_name[slot][i]
                              : i < 6u ? (u8)fresh[i]
                              : (u8)('0' + (i == 6u ? (slot + 1u) / 10u : (slot + 1u) % 10u));
        }
        pf_preset_name[PF_NAME] = 0;
        n = pf_encode_vector(buf);
    } else {
        n = pf_encode_engine(&ms_cfg, pf_corner_name[ms_vec_edit & 3u], buf);
    }
    pf_path(kind, slot, path);
    (void)FILE_MKDIR_P("SmplTrek");          /* exists already -> harmless error */
    (void)FILE_MKDIR_P("SmplTrek/Preset");
    rc = write_file(path, buf, n);
    if (rc != PF_OK) {
        return rc;
    }
    pf_used |= (u16)(1u << slot);
    pf_set_status("SAVED");
    return PF_OK;
}

int pf_load(u8 kind, u8 slot)
{
    u8 *buf = pf_buf;
    char path[28];
    void *f;
    u32 cnt, r;
    int rc;

    if (slot >= PF_SLOTS) {
        return PF_ERR_EMPTY;
    }
    pf_names_init();
    pf_path(kind, slot, path);
    f = FILE_OPEN_P(path, PF_MODE_READ);
    if (!f) {
        pf_set_status("EMPTY");
        return PF_ERR_EMPTY;
    }
    cnt = PF_VEC_MAX;
    r = FILE_READ_P(f, buf, &cnt);
    (void)FILE_CLOSE_P(f);
    if (r != 0u) {
        pf_set_status("READ FAIL");
        return PF_ERR_IO;
    }
    if (kind == PF_VECTOR) {
        rc = pf_decode_vector(buf, cnt);
    } else {
        u8 nm[9];

        rc = pf_decode_engine(buf, cnt, &ms_cfg, nm);
        if (rc == PF_OK) {
            u32 i;

            for (i = 0; i < 9u; i++) {
                pf_corner_name[ms_vec_edit & 3u][i] = nm[i];
            }
            ms_vec_commit();
            ui_slot_rename_user((u8)((u32)(corner_slot_cfg(ms_vec_edit & 3u) - ms_slots)));
        }
    }
    pf_set_status(rc == PF_OK ? "LOADED" : "BAD FILE");
    return rc;
}

int pf_save_first_free(u8 kind)
{
    char msg[9] = {'S', 'A', 'V', 'E', 'D', ' ', '0', '0', 0};
    u8 s;
    int rc;

    for (s = 0; s < PF_SLOTS && ((pf_used >> s) & 1u); s++) {
    }
    if (s == PF_SLOTS) {
        pf_set_status("FULL");
        return PF_ERR_EMPTY;
    }
    rc = pf_save(kind, s);
    if (rc == PF_OK) {
        u8 n = (u8)(s + 1u);

        msg[6] = (char)('0' + (n >= 10u));
        msg[7] = (char)('0' + (n >= 10u ? n - 10u : n));
        pf_set_status(msg);
    }
    return rc;
}

int pf_delete(u8 kind, u8 slot)
{
    char path[28];

    if (slot >= PF_SLOTS) {
        return PF_ERR_EMPTY;
    }
    pf_path(kind, slot, path);
    if (FILE_UNLINK_P(path) != 0u) {
        pf_set_status("DELETE FAIL");
        return PF_ERR_IO;
    }
    pf_used &= (u16)~(1u << slot);
    pf_set_status("DELETED");
    return PF_OK;
}

int pf_rename(u8 kind, u8 slot, const u8 *name)
{
    u8 *buf = pf_buf;
    u32 off = kind == PF_VECTOR ? PF_VEC_HDR : PF_ENG_HDR;
    char path[28];
    void *f;
    u32 cnt = PF_VEC_MAX, r;
    int rc;

    if (slot >= PF_SLOTS) {
        return PF_ERR_EMPTY;
    }
    pf_path(kind, slot, path);
    f = FILE_OPEN_P(path, PF_MODE_READ);
    if (!f) {
        pf_set_status("EMPTY");
        return PF_ERR_EMPTY;
    }
    r = FILE_READ_P(f, buf, &cnt);
    (void)FILE_CLOSE_P(f);
    if (r != 0u || cnt < off + PF_NAME || buf[0] != 'C' || buf[1] != 'H' || buf[2] != 'K') {
        pf_set_status("BAD FILE");
        return PF_ERR_FORMAT;
    }
    put_name(buf + off, name);
    rc = write_file(path, buf, cnt);
    if (rc == PF_OK) {
        pf_set_status("RENAMED");
    }
    return rc;
}

void pf_load_factory(u8 which)
{
    u8 keep[PF_VEC_PARAMS];
    u8 j = (u8)(ms_vec_edit & 3u);
    const char *nm = ui_preset_name(which);
    u32 i;

    pf_names_init();
    for (i = 0; i < PF_VEC_PARAMS; i++) {
        keep[i] = MS_PARAM(&ms_cfg, PF_ENG_PARAMS + i);
    }
    ui_preset_apply(&ms_cfg, which); /* resets everything, vector params too */
    for (i = 0; i < PF_VEC_PARAMS; i++) {
        MS_PARAM(&ms_cfg, PF_ENG_PARAMS + i) = keep[i];
    }
    for (i = 0; i < PF_NAME; i++) {
        pf_corner_name[j][i] = *nm ? (u8)*nm++ : (u8)'_';
    }
    pf_corner_name[j][PF_NAME] = 0;
    ms_vec_commit();
    pf_set_status("LOADED");
}
