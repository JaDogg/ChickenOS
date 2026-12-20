/* SMF GEN: see smf_gen.h. Two random streams: `mus` decides the notes, `hum` only the
 * humanising, and `hum` draws the same count of values whatever the knobs are set to. */
#include "smf_gen.h"

#define STEP 18u            /* one 16th, ticks */
#define BEAT 72u

typedef struct {
    unsigned mus, hum;
    SeSong *s;
    const GenCfg *c;
    int full;
} G;

static const unsigned char SCALE_IV[GEN_SCALES][7] = {
    {0, 2, 4, 5, 7, 9, 11},   /* major */
    {0, 2, 3, 5, 7, 8, 10},   /* natural minor */
    {0, 2, 3, 5, 7, 9, 10},   /* dorian */
    {0, 1, 3, 5, 7, 8, 10},   /* phrygian */
    {0, 2, 4, 6, 7, 9, 11},   /* lydian */
    {0, 2, 4, 5, 7, 9, 10},   /* mixolydian */
    {0, 2, 3, 5, 7, 8, 11},   /* harmonic minor */
    {0, 2, 4, 7, 9, 0, 0},    /* major pentatonic */
    {0, 3, 5, 7, 10, 0, 0},   /* minor pentatonic */
};
static const unsigned char SCALE_N[GEN_SCALES] = {7, 7, 7, 7, 7, 7, 7, 5, 5};
/* chords are stacked thirds of the 7-note parent of each scale */
static const unsigned char SCALE_PARENT[GEN_SCALES] = {0, 1, 2, 3, 4, 5, 6, 0, 1};
static const char *const SCALE_NAME[GEN_SCALES] = {"MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN",
                                                   "MIXOLYD", "HARM MIN", "MAJ PENT", "MIN PENT"};
static const char *const ROOT_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const PROG_NAME[GEN_PROGS] = {"I-vi-IV-V", "I-V-vi-IV", "I-V-VI-V", "vi-IV-I-V",
                                                 "I-I-IV-V", "ii-V-I-I", "i-VI-III-VII", "AUTO"};
static const unsigned char PROG_DEG[GEN_PROGS - 1u][4] = {
    {0, 5, 3, 4}, {0, 4, 5, 3}, {0, 4, 5, 4}, {5, 3, 0, 4}, {0, 0, 3, 4}, {1, 4, 0, 0}, {0, 5, 2, 6},
};
static const char *const PART_NAME[GP_N] = {"CHORDS", "BASS", "MELODY", "SUPPORT"};
static const char *const CHORD_STYLE[GS_CHORD_N] = {"BLOCK", "STRUM", "PULSE"};
static const char *const BASS_STYLE[GB_N] = {"ROOT", "OCTAVE", "WALK", "FUNK", "ARP"};
static const char *const SUP_STYLE[GU_N] = {"ARP UP", "ARP DOWN", "ARP UPDN", "ARP RND", "PAD"};

/* onset masks for one bar of 16 steps (bit n = step n), 3 per density */
static const unsigned short MELODY_MASK[4][3] = {
    {0x0101, 0x0111, 0x1011}, {0x1111, 0x1151, 0x0511}, {0x5555, 0x5515, 0x5155}, {0xFFFF, 0xDDDD, 0x7777},
};

const char *gen_root_name(unsigned r) { return ROOT_NAME[r % 12u]; }
const char *gen_scale_name(unsigned s) { return SCALE_NAME[s % GEN_SCALES]; }
const char *gen_prog_name(unsigned p) { return PROG_NAME[p % GEN_PROGS]; }
const char *gen_part_name(unsigned p) { return PART_NAME[p % GP_N]; }
const char *gen_style_name(unsigned part, unsigned style)
{
    if (part == GP_CHORDS) {
        return CHORD_STYLE[style % GS_CHORD_N];
    }
    if (part == GP_BASS) {
        return BASS_STYLE[style % GB_N];
    }
    return part == GP_SUPPORT ? SUP_STYLE[style % GU_N] : "-";
}

void gen_defaults(GenCfg *c)
{
    c->part = GP_CHORDS;
    c->style = 0;
    c->root = 0;
    c->scale = 0;
    c->prog = 1;
    c->bars = 4;
    c->density = 2;
    c->hum_vel = 4;
    c->hum_time = 3;
    c->hum_gate = 3;
    c->seed = 1;
    c->tempo_x10 = 1200;
}

static unsigned rnd(unsigned *st)
{
    unsigned x = *st;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *st = x;
    return x >> 8;
}

static unsigned clampu(unsigned v, unsigned lo, unsigned hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* One note. start/len in ticks; accent adds to the velocity. Humanising lives here. */
static void emit(G *g, unsigned start, unsigned len, unsigned pitch, unsigned vel, int tight)
{
    const GenCfg *c = g->c;
    unsigned r1 = rnd(&g->hum), r2 = rnd(&g->hum), r3 = rnd(&g->hum), r4 = rnd(&g->hum);
    unsigned total = (unsigned)c->bars * SE_BAR;
    int v = (int)vel;
    unsigned sh = 0, cut;
    int dir = (r4 & 1u) ? 1 : -1;

    v += (int)(r1 % (2u * c->hum_vel * 2u + 1u)) - (int)(c->hum_vel * 2u);
    vel = (unsigned)(v < 1 ? 1 : (v > 127 ? 127 : v));
    if (!tight && c->hum_time && (r2 % 100u) < c->hum_time * 10u) {
        sh = 1;
    }
    if (sh) {
        if (dir < 0 && start == 0u) {
            dir = 1;
        }
        start = dir > 0 ? start + 1u : start - 1u;
    }
    cut = c->hum_gate ? r3 % (c->hum_gate * 2u + 1u) : 0u;
    if (cut > len / 4u) {
        cut = len / 4u;
    }
    len -= cut;
    if (len < 4u) {
        len = 4u;
    }
    if (start >= total) {
        return;
    }
    if (start + len > total) {
        len = total - start;
    }
    if (g->s->n + 2u > SE_MAX) {
        g->full = 1;
        return;
    }
    g->s->ev[g->s->n].tick = start;
    g->s->ev[g->s->n].kind = 1;
    g->s->ev[g->s->n].pitch = (unsigned char)pitch;
    g->s->ev[g->s->n].vel = (unsigned char)vel;
    g->s->ev[g->s->n].track = 1;
    g->s->n++;
    g->s->ev[g->s->n].tick = start + len;
    g->s->ev[g->s->n].kind = 0;
    g->s->ev[g->s->n].pitch = (unsigned char)pitch;
    g->s->ev[g->s->n].vel = 0;
    g->s->ev[g->s->n].track = 1;
    g->s->n++;
}

/* --- harmony --- */

static unsigned chord_degree(const GenCfg *c, unsigned prog, unsigned bar)
{
    (void)c;
    const unsigned char *d = PROG_DEG[prog];

    return d[bar & 3u];
}

/* Triad pitch classes (semitones above the key root) of scale degree d of the parent scale. */
static void triad_pcs(const GenCfg *c, unsigned d, unsigned *pc)
{
    const unsigned char *iv = SCALE_IV[SCALE_PARENT[c->scale]];
    unsigned k;

    for (k = 0; k < 3u; k++) {
        pc[k] = ((unsigned)iv[(d + 2u * k) % 7u] + 12u * ((d + 2u * k) / 7u)) % 12u;
    }
}

/* Smoothest voicing of the triad near middle C, given the previous one (prev[0] == 0: none). */
static void voice(const GenCfg *c, unsigned d, unsigned *prev, unsigned *out)
{
    unsigned pc[3], inv, o, k, best = 0xFFFFFFFFu;

    triad_pcs(c, d, pc);
    out[0] = 60u + c->root;
    out[1] = out[0] + 4u;
    out[2] = out[0] + 7u;
    for (inv = 0; inv < 3u; inv++) {
        for (o = 0; o < 3u; o++) {
            unsigned n[3], cost = 0;
            unsigned base = 48u + c->root + 12u * o;

            n[0] = base + pc[inv];
            for (k = 1; k < 3u; k++) {
                n[k] = base + pc[(inv + k) % 3u];
                while (n[k] <= n[k - 1u]) {
                    n[k] += 12u;
                }
            }
            if (n[0] < 52u || n[2] > 76u) {
                continue;
            }
            if (prev[0]) {
                for (k = 0; k < 3u; k++) {
                    cost += n[k] > prev[k] ? n[k] - prev[k] : prev[k] - n[k];
                }
            } else {
                cost = (n[0] + n[1] + n[2]) / 3u > 62u ? (n[0] + n[1] + n[2]) / 3u - 62u
                                                       : 62u - (n[0] + n[1] + n[2]) / 3u;
            }
            if (cost < best) {
                best = cost;
                out[0] = n[0];
                out[1] = n[1];
                out[2] = n[2];
            }
        }
    }
    prev[0] = out[0];
    prev[1] = out[1];
    prev[2] = out[2];
}

/* --- parts --- */

static void part_chords(G *g, unsigned prog)
{
    const GenCfg *c = g->c;
    unsigned bar, prev[3] = {0, 0, 0};

    for (bar = 0; bar < c->bars; bar++) {
        unsigned v[3], hits, h, spacing, k, b0 = bar * SE_BAR;
        unsigned first = 0, stride = 0;

        voice(c, chord_degree(c, prog, bar), prev, v);
        if (c->style == GS_PULSE) {
            stride = c->density >= 3u ? STEP : 2u * STEP;
            first = 0;
            hits = SE_BAR / stride;
            spacing = stride;
        } else {
            hits = 1u << (c->density - 1u);
            hits = hits > 8u ? 8u : hits;
            spacing = SE_BAR / hits;
        }
        for (h = 0; h < hits; h++) {
            unsigned at = b0 + first + h * spacing;
            unsigned len = c->style == GS_PULSE ? spacing * 2u / 3u : spacing - 4u;

            for (k = 0; k < 3u; k++) {
                unsigned off = c->style == GS_STRUM ? k * 3u : 0u;

                emit(g, at + off, len - off, v[k], (h % 4u == 0u) ? 92u : 80u, 0);
            }
        }
    }
}

/* 16-step onset masks for FUNK, one per density */
static const unsigned short FUNK_MASK[4] = {0x0401, 0x0449, 0x2549, 0x4DCD};
static const unsigned char FUNK_UP[8] = {0, 0, 12, 0, 7, 0, 12, 0};
static const unsigned char ARP_A[4] = {0, 7, 12, 7};
static const unsigned char ARP_B[8] = {0, 12, 7, 12, 0, 7, 12, 7};

/* One bar of a moving bass line. root is 24..35; below is the pitch one scale step under the next bar's root. */
static void bass_line(G *g, unsigned style, unsigned b0, unsigned root, unsigned below, unsigned t3, unsigned t5)
{
    unsigned dens = g->c->density, n, k, len;

    if (style == GB_OCTAVE) {
        n = 2u << (dens - 1u);
        len = SE_BAR / n;
        for (k = 0; k < n; k++) {
            emit(g, b0 + k * len, len - (len > 12u ? 6u : 3u), root + ((k & 1u) ? 12u : 0u), k == 0u ? 104u : 90u, 1);
        }
    } else if (style == GB_WALK) {
        static const unsigned char line8[8] = {0, 1, 2, 3, 2, 1, 2, 1};
        unsigned tone[4];

        tone[0] = root;
        tone[1] = root + t3;
        tone[2] = root + t5;
        tone[3] = root + 12u;
        n = dens == 1u ? 2u : (dens == 2u ? 4u : (dens == 3u ? 8u : 16u));
        len = SE_BAR / n;
        for (k = 0; k < n; k++) {
            unsigned pitch;

            if (k == n - 1u) {
                pitch = below;                          /* lead into the next chord from below */
            } else if (n == 2u) {
                pitch = tone[k ? 2 : 0];
            } else if (n == 4u) {
                pitch = tone[k];
            } else {
                pitch = tone[line8[k % 8u]];
            }
            emit(g, b0 + k * len, len - (len > 12u ? 6u : 3u), pitch, k == 0u ? 104u : 90u, 1);
        }
    } else if (style == GB_FUNK) {
        unsigned mask = FUNK_MASK[dens - 1u], step, hit = 0;

        for (step = 0; step < 16u; step++) {
            if (mask & (1u << step)) {
                unsigned nx = step + 1u, gap, up = FUNK_UP[hit % 8u];

                while (nx < 16u && !(mask & (1u << nx))) {
                    nx++;
                }
                gap = nx - step > 3u ? 3u : nx - step;
                emit(g, b0 + step * STEP, gap * STEP - 4u, root + up, step == 0u ? 108u : (up ? 96u : 88u), 1);
                hit++;
            }
        }
    } else {
        n = dens == 1u ? 4u : (dens == 2u ? 8u : 16u);
        len = SE_BAR / n;
        for (k = 0; k < n; k++) {
            unsigned up = dens == 4u ? ARP_B[k % 8u] : ARP_A[k % 4u];

            emit(g, b0 + k * len, len - (len > 12u ? 6u : 3u), root + up, (k & 3u) == 0u ? 104u : 88u, 1);
        }
    }
}

static void part_bass(G *g, unsigned prog)
{
    const GenCfg *c = g->c;
    const unsigned char *iv = SCALE_IV[SCALE_PARENT[c->scale]];
    unsigned bar;

    for (bar = 0; bar < c->bars; bar++) {
        unsigned d = chord_degree(c, prog, bar);
        unsigned root = 24u + (c->root + iv[d % 7u]) % 12u;
        unsigned b0 = bar * SE_BAR;

        if (c->style % GB_N != GB_ROOT) {
            unsigned dn = chord_degree(c, prog, (bar + 1u) % c->bars);
            unsigned next = 24u + (c->root + iv[dn % 7u]) % 12u;
            unsigned below = next - (iv[dn % 7u] + 12u - iv[(dn + 6u) % 7u]) % 12u;
            unsigned t3 = (iv[(d + 2u) % 7u] + 12u - iv[d % 7u]) % 12u;
            unsigned t5 = (iv[(d + 4u) % 7u] + 12u - iv[d % 7u]) % 12u;

            bass_line(g, c->style % GB_N, b0, root, below, t3, t5);
        } else if (c->density == 1u) {
            emit(g, b0, SE_BAR - 6u, root, 100, 1);
        } else if (c->density == 2u) {
            emit(g, b0, 2u * BEAT - 4u, root, 104, 1);
            emit(g, b0 + 2u * BEAT, 2u * BEAT - 4u, root, 92, 1);
        } else if (c->density == 3u) {
            static const unsigned char at[4] = {0, 6, 8, 12};
            static const unsigned char up[4] = {0, 0, 7, 0};
            unsigned k;

            for (k = 0; k < 4u; k++) {
                unsigned nxt = k < 3u ? at[k + 1u] : 16u;

                emit(g, b0 + at[k] * STEP, (nxt - at[k]) * STEP - 6u, root + up[k], k == 0u ? 104u : 92u, 1);
            }
        } else {
            static const unsigned char up[8] = {0, 0, 12, 0, 0, 7, 12, 0};
            unsigned k;

            for (k = 0; k < 8u; k++) {
                emit(g, b0 + k * 2u * STEP, 2u * STEP - 6u, root + up[k], (k & 3u) == 0u ? 104u : 90u, 1);
            }
        }
    }
}

/* Scale position p -> pitch: octave and degree of the scale itself (pentatonic included). */
static unsigned spitch(const GenCfg *c, unsigned p)
{
    unsigned n = SCALE_N[c->scale];

    return 48u + c->root + 12u * (p / n) + SCALE_IV[c->scale][p % n];
}

static unsigned near_pos(const GenCfg *c, unsigned target)
{
    unsigned n = SCALE_N[c->scale], p, best = 0, bd = 0xFFFFFFFFu;

    for (p = 0; p < 3u * n; p++) {
        unsigned x = spitch(c, p);
        unsigned d = x > target ? x - target : target - x;

        if (d < bd) {
            bd = d;
            best = p;
        }
    }
    return best;
}

static void part_melody(G *g, unsigned prog)
{
    const GenCfg *c = g->c;
    const unsigned char *iv = SCALE_IV[SCALE_PARENT[c->scale]];
    unsigned n = SCALE_N[c->scale];
    unsigned mask = MELODY_MASK[c->density - 1u][rnd(&g->mus) % 3u];
    int off[16];
    unsigned step, notes = 0, bar, prevpos = n + n / 2u;
    int walk = 0;

    for (step = 0; step < 16u; step++) {
        if (mask & (1u << step)) {
            if (notes) {
                unsigned r = rnd(&g->mus) % 10u;

                walk += r < 4u ? 1 : (r < 8u ? -1 : (r == 8u ? 2 : -2));
                walk = walk > 4 ? 4 : (walk < -4 ? -4 : walk);
            }
            off[notes++] = walk;
        }
    }
    for (bar = 0; bar < c->bars; bar++) {
        unsigned d = chord_degree(c, prog, bar), pos0, tone, best = 0xFFFFFFFFu;
        unsigned b0 = bar * SE_BAR, idx = 0;
        unsigned prevp = prevpos;

        /* first note: the chord tone (root, third or fifth) nearest the previous bar's start */
        pos0 = prevpos;
        for (tone = 0; tone < 3u; tone++) {
            unsigned pcv = (c->root + iv[(d + 2u * tone) % 7u]) % 12u, o;

            for (o = 3; o < 7u; o++) {
                unsigned target = 12u * o + pcv;
                unsigned dist = target > spitch(c, prevp) ? target - spitch(c, prevp) : spitch(c, prevp) - target;

                if (dist < best && target >= 60u && target <= 84u) {
                    best = dist;
                    pos0 = near_pos(c, target);
                }
            }
        }
        if (bar > 0u && (rnd(&g->mus) % 3u) == 0u) {
            unsigned which = rnd(&g->mus) % notes;

            off[which] += (rnd(&g->mus) & 1u) ? 1 : -1;
        }
        prevpos = pos0;
        for (step = 0; step < 16u; step++) {
            if (mask & (1u << step)) {
                unsigned nxt = step + 1u, len;
                int pos = (int)pos0 + off[idx];

                while (nxt < 16u && !(mask & (1u << nxt))) {
                    nxt++;
                }
                pos = pos < 0 ? 0 : (pos >= (int)(3u * n) ? (int)(3u * n) - 1 : pos);
                len = (nxt - step) * STEP;
                len = len > 8u ? len * 9u / 10u : len;
                if (bar + 1u == c->bars && idx + 1u == notes) {
                    /* final note: the key root, held to the end */
                    pos = (int)near_pos(c, 60u + c->root);
                    len = SE_BAR - step * STEP - 6u;
                }
                emit(g, b0 + step * STEP, len, spitch(c, (unsigned)pos), step % 4u == 0u ? 100u : 88u, 0);
                idx++;
            }
        }
    }
}

static void part_support(G *g, unsigned prog)
{
    const GenCfg *c = g->c;
    unsigned bar, prev[3] = {0, 0, 0};
    unsigned counter = 0;

    for (bar = 0; bar < c->bars; bar++) {
        unsigned v[3], b0 = bar * SE_BAR, k, stride, steps, seq[6];

        voice(c, chord_degree(c, prog, bar), prev, v);
        if (c->style == GU_PAD) {
            for (k = 0; k < 3u; k++) {
                emit(g, b0, SE_BAR - 8u, v[k] + 12u, 64, 0);
            }
            continue;
        }
        for (k = 0; k < 3u; k++) {
            seq[k] = v[k] + 12u;
            seq[k + 3u] = v[k] + 24u;
        }
        stride = c->density <= 1u ? 4u : (c->density == 2u ? 2u : 1u);
        steps = 16u / stride;
        for (k = 0; k < steps; k++) {
            unsigned idx, pitch;

            if (c->style == GU_UP) {
                idx = counter % 6u;
            } else if (c->style == GU_DOWN) {
                idx = 5u - counter % 6u;
            } else if (c->style == GU_UPDOWN) {
                idx = counter % 10u;
                idx = idx < 6u ? idx : 10u - idx;
            } else {
                idx = rnd(&g->mus) % 6u;
            }
            counter++;
            pitch = seq[idx];
            emit(g, b0 + k * stride * STEP, stride * STEP - 3u, pitch, (k & 3u) == 0u ? 78u : 66u, 0);
        }
    }
}

/* No note may still sound when the same pitch starts again. */
static void fix_overlaps(SeSong *s)
{
    unsigned i, j;

    for (i = 0; i + 1u < s->n; i += 2u) {      /* events come as on, off pairs */
        for (j = 0; j + 1u < s->n; j += 2u) {
            if (j != i && s->ev[j].pitch == s->ev[i].pitch && s->ev[j].tick > s->ev[i].tick &&
                s->ev[j].tick < s->ev[i + 1u].tick) {
                s->ev[i + 1u].tick = s->ev[j].tick;
            }
        }
    }
}

int gen_make(const GenCfg *cfg, SeSong *s)
{
    G g;
    unsigned prog = cfg->prog % GEN_PROGS;
    GenCfg c = *cfg;

    c.density = (unsigned char)clampu(c.density, 1u, 4u);
    c.bars = (unsigned char)(c.bars >= 8u ? 8u : (c.bars >= 4u ? 4u : 2u));
    c.scale %= GEN_SCALES;
    c.root %= 12u;
    g.mus = ((unsigned)c.seed * 2654435761u) ^ 0x9E3779B9u;
    g.hum = ((unsigned)c.seed * 40503u) ^ 0xA5A5A5A5u;
    g.mus = g.mus ? g.mus : 1u;
    g.hum = g.hum ? g.hum : 1u;
    g.s = s;
    g.c = &c;
    g.full = 0;
    s->n = 0;
    s->end = (unsigned)c.bars * SE_BAR;
    s->tempo_x10 = c.tempo_x10 ? c.tempo_x10 : 1200u;
    s->mask = 2u;
    if (prog == GEN_PROGS - 1u) {
        prog = rnd(&g.mus) % (GEN_PROGS - 1u);  /* same for every part: the part never draws first */
    }
    if (c.part == GP_CHORDS) {
        part_chords(&g, prog);
    } else if (c.part == GP_BASS) {
        part_bass(&g, prog);
    } else if (c.part == GP_MELODY) {
        part_melody(&g, prog);
    } else {
        part_support(&g, prog);
    }
    fix_overlaps(s);
    return g.full ? SE_TOO_BIG : SE_OK;
}
