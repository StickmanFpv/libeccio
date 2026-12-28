/* SPDX-License-Identifier: GPL-3.0-only
 * Portions Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * GR!MM's VA: Copyright (C) 2026 GR!MM */
/* VA: GR!MM's VA engine (GRiMMBIENT/grimm firmware/src/analog.c, GPL-3.0-only), which is Felucca's ANALOG oscillator
 * loop (two band-limited oscillators, OSC 2 DETUNE cents above OSC 1, mixed half and half; the cutoff key-tracked; a
 * trapezoidal low-pass and the soft knee after it) and GR!MM's own SUPERSAW (seven saws spread by DETUNE, after Adam
 * Szabo's analysis of the JP-8000's).
 *   WAVE    SAW, SQUARE, SUPERSAW
 *   DTUNE   OSC 2 above OSC 1 in cents (SUPERSAW: the saws' spread)
 *   CUT     the low-pass (the host's FLT and ENV move it)
 *   RES     its resonance
 * GR!MM's dark pads, drones, strings and brass come with their slow movement (va_preset_loaded: the track's LFO and
 * a route of the mod matrix, as VOICE's).
 * Port notes: SUPERSAW's seven phases are the voice's ph[0..2] and s[2..5] (s[0..1]: the filter). */
static const char *const N_VA_WAVE[] = {"SAW", "SQUARE", "SUPERSAW"};
enum { VA_SAW, VA_SQR, VA_SUPER };
static const int16_t VA_SSAW_OFF[7] = {-3605, -2061, -640, 0, 652, 2037, 3521};   /* the saws' offsets, Q15 of the
                                                         * full spread (GR!MM's SSAW_OFF_Q15) */

static inline int32_t va_saw(uint32_t ph, uint32_t inc) { return ((int32_t)(ph >> 16) - 32768) - blep(ph, inc); }
static inline int32_t va_sqr(uint32_t ph, uint32_t inc) { return (va_saw(ph, inc) - va_saw(ph + 0x80000000u, inc)) >> 1; }
static uint32_t *va_ph(voice_t *v, uint32_t k) { return k < 3u ? &v->ph[k] : (uint32_t *)&v->s[k - 1u]; }

static void va_note_on(track_t *t, voice_t *v)
{
    uint32_t k, r;
    (void)t;
    if (v->env || v->env_out)                           /* a retrigger: the oscillators run on */
        return;
    v->s[0] = v->s[1] = 0;
    r = 0x9E3779B9u ^ (v->age * 0x85EBCA6Bu) ^ (uint32_t)(uintptr_t)v;
    for (k = 0; k < 7u; k++) {                          /* free-running saws: SUPERSAW's at random phases */
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        *va_ph(v, k) = r;
    }
    v->ph[1] = v->ph[0] + 0x40000000u;                  /* SAW / SQUARE: OSC 2 a quarter cycle on, as Felucca */
}

static void va_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    int32_t wave = clamp(p[P_E0], 0, 2), det = clamp(p[P_E1], 0, 127), ic1 = v->s[0], ic2 = v->s[1];
    int32_t cut = (p[P_E2] << 8) + m->cutoff + ((64 * (m->pitch16 - 60 * 16)) >> 4);   /* KTR 64 */
    uint32_t inc1 = m->inc, i, k;
    tsvf_t f;
    tsvf_coef_k(&f, cut, 8192 - clamp(p[P_E3], 0, 127) * 7600 / 127);
    if (wave == VA_SUPER) {
        uint32_t inc[7], ph[7];
        int32_t spread = det * 258;
        for (k = 0; k < 7u; k++) {
            inc[k] = inc1 + (uint32_t)((int32_t)(inc1 >> 15) * ((VA_SSAW_OFF[k] * spread) >> 15));
            ph[k] = *va_ph(v, k);
        }
        for (i = 0; i < n; i++) {
            int32_t mid = 0, side = 0, s, y;
            for (k = 0; k < 7u; k++) {
                int32_t o = va_saw(ph[k], inc[k]);
                if (k == 3u) mid = o;
                else side += o;
                ph[k] += inc[k];
            }
            s = mulq15(mid, 9830) + mulq15(side, 4915);   /* the middle saw 0.3, each side one 0.15 */
            y = soft_knee(tsvf_lp(&f, s >> 1, &ic1, &ic2), 16000) << 1;
            out[i] += voice_amp(y, m, i);
        }
        for (k = 0; k < 7u; k++)
            *va_ph(v, k) = ph[k];
    } else {
        uint32_t inc2 = inc1 + (uint32_t)(((uint64_t)inc1 * (uint32_t)det * 2425u) >> 22);   /* + DTUNE cents */
        uint32_t ph0 = v->ph[0], ph1 = v->ph[1];
        for (i = 0; i < n; i++) {
            int32_t a = wave == VA_SQR ? va_sqr(ph0, inc1) : va_saw(ph0, inc1);
            int32_t b = wave == VA_SQR ? va_sqr(ph1, inc2) : va_saw(ph1, inc2);
            int32_t s = mulq15(a, 16255) + mulq15(b, 16512), y;
            ph0 += inc1;
            ph1 += inc2;
            y = soft_knee(tsvf_lp(&f, s >> 1, &ic1, &ic2), 16000) << 1;
            out[i] += voice_amp(y, m, i);
        }
        v->ph[0] = ph0;
        v->ph[1] = ph1;
    }
    v->s[0] = ic1;
    v->s[1] = ic2;
}

static uint32_t va_units(const track_t *t) { return t->p[P_E0] == VA_SUPER ? 2u : 1u; }

#define VA_MD_AMP 4                                     /* mod.c MD_AMP, MD_E1 (as eng_voice.c) */
#define VA_MD_E1 12
static const preset_t VA_PRESETS[] = {
    /* name, {WAVE, DTUNE, CUT, RES}, {A D S R}, fenv, mono: GR!MM's VA sounds (its store.c SND_FACTORY) */
    {"CRYPT PAD", {VA_SUPER, 70, 62, 20}, {105, 100, 110, 100}, 0, 0},
    {"ASH VEIL", {VA_SAW, 25, 50, 10}, {95, 90, 115, 95}, 0, 0},
    {"MOSS", {VA_SAW, 45, 60, 25}, {90, 90, 110, 95}, 0, 0},
    {"MONK DRONE", {VA_SAW, 15, 50, 0}, {100, 90, 120, 105}, 0, 0},
    {"ABYSS", {VA_SQR, 5, 52, 30}, {100, 90, 120, 110}, 0, 0},
    {"DUNGEON BRASS", {VA_SAW, 20, 70, 15}, {65, 85, 105, 75}, 20, 0},
    {"SORROW STRINGS", {VA_SUPER, 40, 75, 5}, {90, 90, 115, 95}, 0, 0},
    {"LANTERN", {VA_SQR, 6, 55, 10}, {40, 90, 110, 75}, 0, 0},
};
/* each sound's slow movement (GR!MM's LFO): RATE, WAVE (0 SIN, 1 TRI, 4 S&H), vibrato (the LFO's PIT), one route of
 * the mod matrix (LFO -> destination, amount): 0 none, VA_MD_AMP, VA_MD_E1 + k (EDIT k + 1) */
static const int8_t VA_MOVE[NELEM(VA_PRESETS)][5] = {
    {30, 0, 0, VA_MD_E1 + 2, 8}, {35, 4, 0, VA_MD_E1 + 2, 5}, {35, 4, 2, 0, 0}, {20, 0, 0, VA_MD_AMP, 4},
    {25, 0, 0, VA_MD_E1 + 2, 15}, {100, 0, 2, 0, 0}, {70, 0, 2, 0, 0}, {40, 0, 0, 0, 0}};

static void va_preset_loaded(track_t *t, uint32_t pi)
{
    const int8_t *mv;
    if (t->eng_req != ENGI_VA || pi >= NELEM(VA_PRESETS))
        return;
    mv = VA_MOVE[pi];
    t->p[P_LRATE] = mv[0];
    t->p[P_LWAVE] = mv[1];
    t->p[P_LD_PIT] = mv[2];
    if (mv[3]) {
        t->p[P_M1SRC] = 1;
        t->p[P_M1DST] = mv[3];
        t->p[P_M1AMT] = mv[4];
    }
}

_Static_assert(VA_MD_AMP == 4 && VA_MD_E1 == 12, "mod.c's destinations");
static const engine_t ENG_VA = {
    .name = "VA",
    .page_title = {"VA", "-"},
    .edit = {
        {"WAVE", F_ENUM, 0, 2, 0, N_VA_WAVE, 0},
        {"DTUNE", F_INT, 0, 127, 10, 0, 0},
        {"CUT", F_INT, 0, 127, 80, 0, 0},
        {"RES", F_PCT, 0, 127, 10, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
    },
    .presets = VA_PRESETS,
    .npresets = NELEM(VA_PRESETS),
    .note_on = va_note_on,
    .render = va_render,
    .knob = {P_E0, P_E1, P_E2, P_E3},                   /* GR!MM's four: WAVE DETUNE CUTOFF RESONANCE */
    .poly = 8,
    .units = va_units,
    .keep = 0x03,
};
