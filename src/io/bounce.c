/* Streams to the card while the scene plays (bounce_stream.h), using the
 * skipback ring as the queue. Scene start and stop are the calls the
 * STEP and STOP keys make; mutes and metronome are restored on every exit. */
#include "bounce.h"
#include "bounce_logic.h"
#include "bounce_stream.h"
#include "core/stock.h"
#include "core/obuf.h"
#include "skipback.h"
#include "smf.h"


#define START_TIMEOUT_MS 3000u
#define REC_SLACK_MS 2000u
#define CHUNK_FRAMES OBUF_STEREO_FRAMES /* 8 KiB a write, as the skipback save */
#define CHUNKS_PER_DRAW 4u
#define BUF ((unsigned *)(void *)obuf)
extern unsigned short obuf[OBUF_SAMPLES];

unsigned char bn_clip SEC_DATA = 1u;
unsigned char bn_len_clip SEC_DATA;
unsigned char bn_tails SEC_DATA = 1u;
static u8 bn_phase SEC_DATA;
static const char *bn_msg SEC_DATA;
static u32 began SEC_DATA;
static u32 bn_deadline SEC_DATA;
static Bs stream SEC_DATA;
static BlSaved saved SEC_DATA;
static nz_job_t job SEC_DATA = {0};

/* mute byte of a track: per-type block, 52 bytes a track */
static volatile u8 *mute_byte(u32 t)
{
    u32 base;

    switch (TRACK_TYPE[t]) {
    case 1u: base = MUTE_LOOP; break; /* LOOP */
    case 2u: base = MUTE_SHOT; break; /* SHOT */
    case 3u: base = MUTE_INST; break; /* INST */
    case 4u: base = MUTE_DRUM; break; /* DRUM */
    case 5u: base = MUTE_MIDI; break; /* MIDI */
    default: return 0;
    }
    return (volatile u8 *)(base + 52u * t);
}

static unsigned get_mute(unsigned t)
{
    volatile u8 *p = mute_byte(t);

    return p ? *p : 0u;
}

static void set_mute(unsigned t, unsigned v)
{
    if (mute_byte(t)) {
        SET_MUTE((int)t, (int)v);
    }
}

static unsigned get_metro(void) { return METRONOME; }
static void set_metro(unsigned v) { METRONOME = v; }

static const BlIo IO = {get_mute, set_mute, get_metro, set_metro};

unsigned bn_state(void) { return bn_phase; }
unsigned bn_scene(void) { return CURSOR_SCENE; }
const char *bn_status(void) { return bn_msg ? bn_msg : ""; }
void bn_clear(void) { bn_msg = ""; }

unsigned bn_track(void)
{
    u32 t = CURSOR_TRACK;

    return t < BL_TRACKS && TRACK_TYPE[t] != 0u ? t : 0u;
}

/* live clip settings: byte 2 = LEN, byte 4 = NOTE (10 tracks, 16 scenes) */
static u32 clip_ticks(void)
{
    u32 t = bn_track(), s = CURSOR_SCENE;
    const volatile u8 *r;
    u32 type;

    if (s >= 16u || t >= 10u) {
        return 0u;
    }
    type = TRACK_TYPE[t];
    if (type < 2u || type > 4u) {
        return 0u; /* LEN x NOTE is for SHOT, INST and DRUM */
    }
    r = (const volatile u8 *)(CLIP_REC_ADDR + 140u * t + 1400u * s);
    return bl_clip_ticks(r[2], r[4]);
}

static unsigned frames_of(u32 ticks)
{
    u32 bpm = (u32)GET_TEMPO_X10();

    /* the tick limit keeps bl_frames() in range */
    if (bpm < 200u || bpm > 3000u || ticks > 0x10000u) {
        return 0u;
    }
    return bl_frames(ticks, bpm);
}

unsigned bn_frames(void)
{
    u32 ticks = SCENE_TICKS, t = bn_track(), s = CURSOR_SCENE;

    if (bn_clip && bn_len_clip) {
        if (TRACK_TYPE[t] == 1u && s < 16u) {
            const volatile u32 *r =
                (const volatile u32 *)(LOOP_CLIP + 4416u * t + 276u * s);
            return bl_loop_frames(r[0], r[1], frames_of(ticks));
        }
        ticks = bl_take_ticks(ticks, clip_ticks());
    }
    return frames_of(ticks);
}

unsigned bn_percent(void)
{
    if (bn_phase == BN_IDLE) {
        return 0u;
    }
    if (bn_phase == BN_NORM) {
        return nz_percent(&job);
    }
    return bn_phase == BN_SAVE
               ? bs_percent(&stream)
               : (stream.skipped + stream.wr) / ((stream.lead + stream.total) / 100u + 1u);
}

int bn_check(void)
{
    u32 n = bn_frames();

    /* the ring is shared: no bounce while SKIPBACK records, holds or saves */
    if (bn_clip) {
        u32 ct = CURSOR_TRACK;

        if (ct >= BL_TRACKS) {
            bn_msg = "BAD TRACK";
            return 0;
        }
        if (TRACK_TYPE[ct] == 0u) {
            bn_msg = "EMPTY";
            return 0;
        }
    }
    bn_msg = sb_state() != SB_OFF ? "SKIPBACK IS ON"
           : n == 0u ? "NO LENGTH"
           : n > BN_MAX_SECS * SB_RATE ? "TOO LONG (10 min)"
           : "";
    if (*bn_msg) {
        return 0;
    }
    return 1;
}

void bn_default_name(unsigned char *name)
{
    u32 s = bn_scene() + 1u, t = bn_track() + 1u, i = 0, k;

    name[i++] = 'S';
    if (s >= 10u) {
        name[i++] = (u8)('0' + s / 10u % 10u);
    }
    name[i++] = (u8)('0' + s % 10u);
    if (bn_clip) {
        name[i++] = 'T';
        if (t >= 10u) {
            name[i++] = '1';
        }
        name[i++] = (u8)('0' + t % 10u);
    }
    for (k = i; k < 8u; k++) {
        name[k] = '_';
    }
    name[8] = 0;
}

static void silence_ui(void)
{
    if (SEQ_STATE != 0u) {
        STOP_ALL(1);
    }
    bl_restore(&saved, &IO);
}

/* leave the skipback the way BOUNCE found it */
static void finish(const char *why)
{
    sb_stop(); /* gives the ring back */
    bn_msg = why;
    bn_phase = BN_IDLE;
}

static const char *result(unsigned st)
{
    return st == BS_DONE ? "SAVED TO Pool/Audio"
         : st == BS_SILENT ? "EMPTY"
         : st == BS_OVERRUN ? "CARD TOO SLOW"
         : "WRITE ERR";
}

void bn_start(const unsigned char *name)
{
    unsigned *ring;

    if (bn_phase != BN_IDLE || !bn_check()) {
        return;
    }
    if (sb_name_taken(name)) {
        bn_msg = "NAME EXISTS";
        return;
    }
    if (SEQ_STATE != 0u) {
        STOP_ALL(1);
    }
    ring = sb_lend();
    if (ring == 0) {
        finish("NO MEMORY");
        return;
    }
    /* the file is open and has its header before anything plays */
    if (!bs_begin(&stream, ring, SB_FRAMES, bn_frames(), BUF, sb_file_io(name))) {
        finish("CARD ERROR");
        return;
    }
    /* round one is dropped, so reverb and delay tails ring into the start */
    bs_lead(&stream, bn_tails ? frames_of(SCENE_TICKS) : 0u);
    sb_feed(&stream);
    bl_apply(&saved, &IO, bn_clip ? (int)bn_track() : -1);
    began = CLOCK_MS;
    bn_deadline = began + START_TIMEOUT_MS
                 + (bn_frames() + stream.lead) / (SB_RATE / 1000u) + REC_SLACK_MS; /* x 1000 first wraps past 89 s */
    bn_phase = BN_REC;
    SCENE_PLAY(0, 1);
}

void bn_step(void)
{
    u32 st;

    if (bn_phase == BN_IDLE) {
        return;
    }
    if (bn_phase == BN_NORM) {
        st = nz_step(&job);
        if (st != NZ_RUN) {
            finish(st == NZ_DONE ? result(BS_DONE) : "NORMALISE ERR");
        }
        return;
    }
    sb_rehook();
    if (bn_phase == BN_REC) {
        if (bs_full(&stream)) {
            silence_ui(); /* everything is captured: the rest is writing */
            bn_phase = BN_SAVE;
        } else if (bs_heard(&stream) && SEQ_STATE == 0u) {
            bs_abort(&stream);
            bl_restore(&saved, &IO);
            finish("STOPPED");
            return;
        } else if (!bs_heard(&stream) && CLOCK_MS - began > START_TIMEOUT_MS) {
            bs_abort(&stream);
            silence_ui();
            finish("DID NOT START");
            return;
        } else if (CLOCK_MS > bn_deadline) {
            bs_abort(&stream);
            silence_ui();
            finish("STOPPED");
            return;
        }
    }
    st = bs_step(&stream, BUF, CHUNK_FRAMES, CHUNKS_PER_DRAW);
    if (st != BS_RUN) {
        if (bn_phase == BN_REC) {
            silence_ui();
        }
        if (st == BS_DONE && sb_file_normalise(&job, stream.total)) {
            sb_stop(); /* gives the ring back */
            bn_phase = BN_NORM;
            return;
        }
        finish(result(st));
    }
}

void bn_abort(void)
{
    if (bn_phase == BN_IDLE) {
        return;
    }
    bs_abort(&stream);
    nz_abort(&job);
    if (bn_phase == BN_REC) {
        silence_ui();
    }
    finish("STOPPED");
}
