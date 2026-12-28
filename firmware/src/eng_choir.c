/* SPDX-License-Identifier: GPL-3.0-only
 * GR!MM's choirs: Copyright (C) 2026 GR!MM */
/* CHOIR: real singers, GR!MM's VOICE TYPEs GREGORIAN, NUNS and CATHEDRAL (GRiMMBIENT/grimm firmware/src/formant.c
 * choir_block, GPL-3.0-only), as an engine of its own: VOICE keeps its eight knobs.
 * Each note is sung by up to six singers, each one a single cycle of a recorded singer (VocalSet, CC BY 4.0: the
 * tables, choir_tables.h) at the nearer of the two notes recorded, a little detuned, a slow random drift, a vibrato
 * and a slower chorus sway of its own. VOWEL morphs between the vowels' cycles (A E I O U).
 *   TYPE    GREGORIAN six men; NUNS six women; CATHEDRAL the three men, the three women an octave above them
 *   VOWEL   A -> E -> I -> O -> U, gliding (the host's FLT moves it)
 *   SPREAD  the singers' detune and sway: 0 unison, 12 as GR!MM set it, 24 twice as wide
 *   TONE    GR!MM's BUZZ: a low-pass, dark .. open (the host's SHP moves it)
 *   BRTH    breath noise; at the top the singing fades into a whisper
 *   VIB     the vibrato, x0 .. x2 of GR!MM's (64: as set)
 *   DRIFT   the slow wander of each singer's pitch, x0 .. x2 (64: as set)
 *   SING    singers a note, 2 .. 6 (fewer: lighter on the voice budget, a smaller choir)
 * Port notes: GR!MM's four sizes a cycle (band-limited for higher notes) are drawn at power-on from the largest
 * (ch_tables_init: the first 64, 32, 16, 8 harmonics), into RAM: half the flash, and RAM is quicker to read.
 * A voice slot's choir state lives beside the voices (ch_vs, in the pool). */
#include "choir_tables.h"

#define CHR_SING 6u
#define CHR_LEN 480u
enum { CT_GREG, CT_NUNS, CT_CATH, NCT };
static const char *const N_CH_TYPE[NCT] = {"GREGORN", "NUNS", "CATHEDRL"};
static const struct {
    uint8_t women, oct;
    int8_t det[CHR_SING];
    uint8_t vib, drift;
} CHR_TYPE[NCT] = {
    {0x00, 0x00, {-9, -5, -2, 2, 5, 9}, 4, 6},          /* GREGORIAN: six men (the three recorded, twice) */
    {0x3F, 0x00, {-8, -5, -2, 2, 5, 8}, 12, 4},         /* NUNS: six women, a gentle vibrato */
    {0x2A, 0x2A, {-7, -6, -3, 3, 6, 7}, 9, 5},          /* CATHEDRAL: the men, the women an octave above */
};
static const uint32_t CHR_VIB_INC[CHR_SING] = {16517421u, 17764019u, 15582473u, 18387318u, 14958174u, 17140708u};   /*
                                                         * a control block's: 5.3 .. 5.9 Hz (2^32 x 32 / 44100 a Hz) */
static const uint16_t CHR_OFF[4] = {0, 256, 384, 448};  /* a cycle's sizes in ch_t: 256, 128, 64, 32 */
static const uint16_t CHR_G[CHR_SING + 1u] = {0, 0, 23170, 18919, 16384, 14654, 13377};   /* 1 / sqrt(n), Q15 */

static int8_t ch_t[2][3][2][5][CHR_LEN] __attribute__((section(".pool")));
static uint8_t ch_ready;
typedef struct {
    uint32_t ph[CHR_SING], vp[CHR_SING], cp[CHR_SING];   /* each singer's phase, its vibrato's, its sway's */
    int32_t dr[CHR_SING], dt[CHR_SING];                 /* its drift now and where it goes (cents x 256) */
    int32_t nst, lp, nl, vpos;                        /* the drift's random; TONE's low-pass, the breath's; VOWEL */
    uint8_t lv[CHR_SING];                              /* its cycle's size (CHR_OFF's; 255: none yet) */
} ch_vs_t;
static ch_vs_t ch_vs[NPART * NVOICE + 1u] __attribute__((section(".pool")));
static int32_t ch_nz = 0x3C6EF372;

/* the three smaller sizes of every cycle from its largest: its first 64 harmonics measured (a DFT), the first 32,
 * 16, 8 drawn again at 128, 64, 32 samples (as GR!MM's tool draws them, within one step). Main loop, once (~1.3 M
 * multiplies) */
static void ch_tables_init(void)
{
    static int32_t re[33], im[33];
    uint32_t c, k, i, sz, lv;
    if (ch_ready)
        return;
    for (c = 0; c < 60u; c++) {
        const int8_t *x = &CH_T256[0][0][0][0][0] + c * 256u;
        int8_t *y = &ch_t[0][0][0][0][0] + c * CHR_LEN;
        int32_t dc = 0;
        for (i = 0; i < 256u; i++)
            y[i] = x[i], dc += x[i];
        for (k = 1; k <= 32u; k++) {                    /* (the smaller sizes need the first 32) */
            int32_t a = 0, b = 0;
            for (i = 0; i < 256u; i++) {
                uint32_t ph = (uint32_t)(k * i) << 24;
                a += x[i] * sine_i(ph + 0x40000000u);
                b += x[i] * sine_i(ph);
            }
            re[k] = a, im[k] = b;                       /* x 128 x 32768 (cos, sin) */
        }
        for (lv = 1; lv < 4u; lv++) {
            sz = 256u >> lv;
            for (i = 0; i < sz; i++) {
                int64_t s = (int64_t)dc << 15;          /* (x 256 x 32768: the mean) */
                int32_t v;
                for (k = 1; k <= sz / 4u; k++) {
                    uint32_t ph = (uint32_t)(((uint64_t)k * i << 32) / sz);
                    s += ((int64_t)re[k] * sine_i(ph + 0x40000000u) + (int64_t)im[k] * sine_i(ph)) >> 14;   /* (x 2) */
                }
                v = (int32_t)((s + (s >= 0 ? (1 << 22) : -(1 << 22))) / (256 * 32768));
                y[CHR_OFF[lv] + i] = (int8_t)clamp(v, -127, 127);
            }
        }
    }
    ch_ready = 1;
}

static ch_vs_t *ch_st(const track_t *t, const voice_t *v)
{
    uint32_t part = (uint32_t)(t - trk), lane = (uint32_t)(v - t->v);
    return &ch_vs[part < NPART && lane < NVOICE ? part * NVOICE + lane : NPART * NVOICE];
}

static void ch_note_on(track_t *t, voice_t *v)
{
    ch_vs_t *c = ch_st(t, v);
    uint32_t i;
    if (!ch_ready)                                      /* (the firmware: drawn at power-on; the host tools: here) */
        ch_tables_init();
    if (v->env || v->env_out)                           /* a retrigger: the singers sing on */
        return;
    c->nst = (int32_t)(0x9E3779B9u ^ ((uint32_t)(c - ch_vs) * 0x85EBCA6Bu) ^ (uint32_t)ch_nz) | 1;
    ch_nz = (int32_t)noise32(&ch_nz);
    for (i = 0; i < CHR_SING; i++) {                     /* the singers out of step, their vibratos, sways too */
        c->ph[i] = noise32(&c->nst), c->vp[i] = noise32(&c->nst), c->cp[i] = noise32(&c->nst);
        c->dr[i] = c->dt[i] = 0;
        c->lv[i] = 255u;
    }
    c->lp = c->nl = 0;
    c->vpos = -1;
}

static void ch_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    static struct {
        const int8_t *t0, *t1;                          /* its cycle: VOWEL's two vowels' */
        uint32_t ph, inc, sh, sf, mk;
    } sg[CHR_SING];
    const int16_t *p = t->p;
    ch_vs_t *c = ch_st(t, v);
    uint32_t ty = (uint32_t)clamp(p[P_E0], 0, NCT - 1), ns = (uint32_t)clamp(p[P_E7], 2, CHR_SING), i, k;
    int32_t pitch = m->pitch16, br = clamp(p[P_E4], 0, 127), sp = clamp(p[P_E2], 0, 24);
    int32_t vibk = clamp(p[P_E5], 0, 127), drk = clamp(p[P_E6], 0, 127);
    int32_t pos = (clamp((p[P_E1] << 8) + m->cutoff, 0, 127 << 8) * 4) / 127, vi, mf, l = c->lp, nl = c->nl;
    int32_t tone = clamp((p[P_E3] << 8) + m->shape - (64 << 8), 0, 127 << 8) >> 8;
    int32_t tc = clamp(1500 + tone * tone * 2, 0, 32767), gv = 32767 - br * br * 2, gn = br * br >> 1;
    int32_t g = CHR_G[ns], nst = ch_nz;
    if (!ch_ready)
        return;
    if ((pos & 255) < 8) pos &= ~255;                   /* (on a vowel, near enough: that vowel, half the reading) */
    else if ((pos & 255) > 248) pos = (pos | 255) + 1;
    c->vpos = c->vpos < 0 ? pos : c->vpos + clamp(pos - c->vpos, -3, 3);   /* (~0.3 s from A to U) */
    vi = c->vpos >> 8, mf = c->vpos & 255;
    if (vi >= 4) vi = 3, mf = 256;
    for (k = 0; k < ns; k++) {
        uint32_t w = CHR_TYPE[ty].women >> k & 1u, rv = noise32(&c->nst), lv, b, up = CHR_TYPE[ty].oct >> k & 1u;
        int32_t pk = pitch + (up ? 192 : 0), z = pk >= (w ? 66 * 16 : 54 * 16), d;
        const int8_t *cy = ch_t[w][k % 3u][z][0];
        if (!(rv & 511u)) c->dt[k] = (((int32_t)(rv >> 16 & 255u) - 128) * CHR_TYPE[ty].drift * 2 * drk) >> 6;
        c->dr[k] += (c->dt[k] - c->dr[k]) >> 8;
        c->vp[k] += CHR_VIB_INC[k];
        c->cp[k] += CHR_VIB_INC[k] >> 4;                 /* (the sway: a sixteenth of the vibrato's rate) */
        d = ((CHR_TYPE[ty].det[k] * 256 + c->dr[k] + ((sine_i(c->cp[k]) * 4) >> 7)) * sp) / 12 +
            ((((sine_i(c->vp[k]) * CHR_TYPE[ty].vib) >> 7) * vibk) >> 6);   /* (cents x 256) */
        b = up ? m->inc << 1 : m->inc;
        sg[k].inc = b + (uint32_t)(int32_t)(((int64_t)b * (d * 38)) >> 24);   /* (2^(c / 1200) ~ 1 + c x 0.000578) */
        for (lv = 0; lv < 3u && (b >> 20) * (64u >> lv) > 1858u; lv++)   /* (its harmonics under ~20 kHz) */
            ;
        if (lv < c->lv[k] && c->lv[k] < 4u && ((b + (b >> 5)) >> 20) * (64u >> lv) > 1858u)
            lv = c->lv[k];                              /* (the larger cycle only once clearly under its edge) */
        c->lv[k] = (uint8_t)lv;
        sg[k].t0 = cy + vi * (int32_t)CHR_LEN + CHR_OFF[lv];
        sg[k].t1 = mf ? cy + (vi + 1) * (int32_t)CHR_LEN + CHR_OFF[lv] : sg[k].t0;
        sg[k].sh = 24u + lv, sg[k].sf = 16u + lv, sg[k].mk = (256u >> lv) - 1u, sg[k].ph = c->ph[k];
    }
    for (i = 0; i < n; i++) {
        int32_t acc = 0, x, nz;
        for (k = 0; k < ns; k++) {
            uint32_t ph = sg[k].ph, j = ph >> sg[k].sh, j1 = (j + 1u) & sg[k].mk;
            int32_t fr = (int32_t)(ph >> sg[k].sf & 255u), a0 = sg[k].t0[j], a = (a0 << 8) + (sg[k].t0[j1] - a0) * fr;
            if (mf) {
                int32_t e0 = sg[k].t1[j], e = (e0 << 8) + (sg[k].t1[j1] - e0) * fr;
                a += ((e - a) * mf) >> 8;
            }
            acc += a;
            sg[k].ph = ph + sg[k].inc;
        }
        x = mulq15(acc, g) << 1;                        /* (to about VOICE's level) */
        x = (int32_t)(((int64_t)x * gv) >> 15);
        if (gn) {                                       /* the breath: noise less its low-pass, airy */
            nz = (int32_t)(noise32(&nst) >> 16) - 32768;
            nl += (nz - nl) >> 3;
            x += ((nz - nl) * gn) >> 13;
        }
        l += (int32_t)(((int64_t)(x - l) * tc) >> 15);  /* TONE */
        out[i] += voice_amp(clamp(l, -200000, 200000), m, i) << 1;
    }
    for (k = 0; k < ns; k++)
        c->ph[k] = sg[k].ph;
    c->lp = l, c->nl = nl;
    ch_nz = nst;
}

static uint32_t ch_units(const track_t *t) { return t->p[P_E7] <= 3 ? 2u : 3u; }

static const preset_t CHR_PRESETS[] = {
    /* name, {TYPE, VOWEL, SPREAD, TONE, BRTH, VIB, DRIFT, SING}, {A D S R}, fenv, mono. GR!MM's four first */
    {"GREGORIAN", {CT_GREG, 95, 12, 75, 15, 64, 64, 6}, {82, 90, 120, 110}, 0, 0},
    {"PLAINCHANT", {CT_GREG, 0, 9, 85, 18, 64, 64, 6}, {80, 90, 120, 106}, 0, 0},
    {"CATHEDRAL", {CT_CATH, 0, 15, 80, 12, 64, 64, 6}, {85, 90, 105, 112}, 0, 0},
    {"NUNS", {CT_NUNS, 95, 12, 90, 20, 64, 64, 6}, {84, 90, 120, 108}, 0, 0},
    {"REQUIEM", {CT_CATH, 120, 18, 55, 25, 50, 80, 6}, {95, 90, 120, 118}, 0, 0},
    {"AVE", {CT_NUNS, 0, 8, 100, 10, 80, 50, 6}, {70, 90, 120, 100}, 0, 0},
    {"MONASTERY", {CT_GREG, 127, 6, 50, 30, 30, 64, 6}, {88, 90, 120, 112}, 0, 0},
    {"SMALL CHOIR", {CT_CATH, 32, 10, 85, 14, 64, 64, 3}, {75, 90, 115, 100}, 0, 0},
};

static const engine_t ENG_CHOIR = {
    .name = "CHOIR",
    .page_title = {"CHOIR", "SINGERS"},
    .edit = {
        {"TYPE", F_ENUM, 0, NCT - 1, 0, N_CH_TYPE, 0},
        {"VOWEL", F_INT, 0, 127, 0, 0, 0},
        {"SPREAD", F_INT, 0, 24, 12, 0, 0},
        {"TONE", F_PCT, 0, 127, 80, 0, 0},
        {"BRTH", F_PCT, 0, 127, 15, 0, 0},
        {"VIB", F_PCT, 0, 127, 64, 0, 0},
        {"DRIFT", F_PCT, 0, 127, 64, 0, 0},
        {"SING", F_INT, 2, CHR_SING, CHR_SING, 0, 0},
    },
    .presets = CHR_PRESETS,
    .npresets = NELEM(CHR_PRESETS),
    .note_on = ch_note_on,
    .render = ch_render,
    .knob = {P_E1, P_E2, P_E3, P_E4},                   /* VOWEL SPREAD TONE BRTH */
    .poly = 6,
    .units = ch_units,
    .keep = 0x00,
};
