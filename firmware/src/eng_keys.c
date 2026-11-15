/* SPDX-License-Identifier: GPL-3.0-only */
/* fork: KEYS, after the Volca Keys (original DSP): three sawtooth oscillators a note arranged by the VOICE knob, a
 * resonant two-pole low-pass that sings at the top of PEAK, one envelope on one knob, an LFO on one knob.
 *   VOICE   the Volca's voicings, each note's three oscillators:
 *             POLY     two saws, DTUNE apart (thick, cheap: the host's polyphony gives the chords)
 *             UNI      three saws spread by DTUNE (a fat mono line in the factory sounds)
 *             OCT      the note, an octave down and an octave up (softer)
 *             FIFTH    the note, a fifth up, an octave down
 *             U.RING   three spread saws, the first ring-modulated by the second (gnarly)
 *             P.RING   a saw ring-modulated by a sine at 1 .. 4.5 times the pitch (DTUNE): bells and metal
 *   EG      one knob for the envelope, as easy as the Volca's: PLUCK (0) .. KEYS .. ORGAN (64) .. PAD .. SWELL (127);
 *           it writes the track's ADSR (the ENV page shows it, and edits there stay until EG moves again)
 *   EGINT   how far the envelope opens the filter (0 = none, below 0 closes it)
 *   LFO     one knob, two ways from the middle: left a vibrato (pitch), right a wobble (cutoff); RATE its speed
 * CUT and PEAK glide between the knob's steps (the sweep knobs' bigger steps become ramps), as MOOG's and SEM's.
 * Voice state: s[0] s[1] the filter, s[2] the noise of the drift. ph[0..2] the oscillators. */
static const char *const N_KEYS_VOICE[] = {"POLY", "UNI", "OCT", "FIFTH", "U.RING", "P.RING"};
enum { KV_POLY, KV_UNI, KV_OCT, KV_FIFTH, KV_URING, KV_PRING };

static int32_t keys_sm[NPART][2];                    /* CUT, PEAK smoothed (Q16) */
static uint8_t keys_sm_ok;
static uint32_t keys_lfo[NPART];                     /* the part's LFO phase */
static int16_t keys_eg_was[NPART] = {-1, -1, -1, -1};   /* the EG value last written into the ADSR */

/* EG: five shapes, the knob between them: {ATK, DEC, SUS, REL} (the host's ENV values) */
static const uint8_t KEYS_EG[5][4] = {
    {0, 40, 0, 30},          /* PLUCK */
    {0, 70, 50, 45},         /* KEYS */
    {2, 80, 127, 50},        /* ORGAN */
    {60, 90, 110, 85},       /* PAD */
    {100, 100, 127, 105},    /* SWELL */
};
static void keys_eg_adsr(int32_t eg, track_t *t)        /* (in the ISR too: through the macros' hold, macros.c) */
{
    int32_t x = clamp(eg, 0, 127) * 4 * 256 / 127, i = x >> 8, f = x & 255, k;
    if (i >= 4) { i = 3; f = 256; }
    for (k = 0; k < 4; k++)
        macro_store(t, P_ATK + (uint32_t)k, (int16_t)(KEYS_EG[i][k] + (((KEYS_EG[i + 1][k] - KEYS_EG[i][k]) * f) >> 8)));
}

static inline int32_t keys_saw(uint32_t ph, uint32_t inc) { return ((int32_t)(ph >> 16) - 32768) - blep(ph, inc); }

/* once a block and part: the EG knob into the ADSR (when it moved), the knobs' glide, the LFO */
static void keys_block(track_t *t)
{
    uint32_t part = (uint32_t)(t - trk), i, j;
    static const uint8_t KN[2] = {P_E0, P_E1};
    if (part >= NPART)
        return;
    if (keys_eg_was[part] != t->p[P_E2]) {
        keys_eg_adsr(t->p[P_E2], t);
        keys_eg_was[part] = t->p[P_E2];
    }
    keys_lfo[part] += LFO_INC[clamp(t->p[P_E6], 0, 127)];
    for (i = 0; i < NVOICE && !t->v[i].active; i++)
        ;
    for (j = 0; j < 2; j++) {
        int32_t want = (int32_t)clamp(t->p[KN[j]], 0, 127) << 16, d = want - keys_sm[part][j], st;
        if (i == NVOICE || !(keys_sm_ok & (1u << part))) {
            keys_sm[part][j] = want;
            continue;
        }
        st = d >= 0 ? (int32_t)(((int64_t)d * 790) >> 16) : -(int32_t)(((int64_t)-d * 790) >> 16);
        if (!st)
            st = d > 0 ? 1 : d < 0 ? -1 : 0;
        keys_sm[part][j] += st;
    }
    if (i == NVOICE)
        keys_sm_ok &= (uint8_t)~(1u << part);
    else
        keys_sm_ok |= (uint8_t)(1u << part);
}

static void keys_note_on(track_t *t, voice_t *v)
{
    uint32_t lane = (uint32_t)(v - t->v);
    if (!v->env_out) {                                    /* from silence: the filter from rest, the saws apart */
        v->s[0] = v->s[1] = 0;
        v->ph[1] = v->ph[0] + 0x55555555u;
        v->ph[2] = v->ph[0] + 0xAAAAAAAAu;
    }
    if (!v->s[2])
        v->s[2] = (int32_t)(0x2545F491u + lane * 0x9E3779B9u);
}

static void keys_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t part = (uint32_t)(t - trk), i, mode = (uint32_t)clamp(p[P_E3], 0, 5);
    int32_t dt = clamp(p[P_E4], 0, 127), dc = 2 + dt * dt * 48 / 16129;   /* cents */
    int32_t lfo = part < NPART ? osc_tri(keys_lfo[part]) : 0, la = clamp(p[P_E7], -64, 63);
    int32_t vib = la < 0 ? (lfo * -la) >> 12 : 0;         /* 1/16 semitones: up to about a semitone */
    int32_t c16 = part < NPART ? keys_sm[part][0] : p[P_E0] << 16, r16 = part < NPART ? keys_sm[part][1] : p[P_E1] << 16;
    int32_t pitch = clamp(m->pitch16 + vib, 0, 2047), cut, k, egint = clamp(p[P_E5], -64, 63);
    uint32_t inc0, inc1, inc2;
    int32_t g0 = 20000, g1 = 0, g2 = 0, ic1 = v->s[0], ic2 = v->s[1];
    tsvf_t f;
    switch (mode) {
    case KV_POLY:
        inc0 = cents_inc(pitch, -dc / 2, m->fine); inc1 = cents_inc(pitch, dc / 2, m->fine); inc2 = 0;
        g0 = 17000; g1 = 17000; break;
    case KV_UNI: case KV_URING:
        inc0 = cents_inc(pitch, 0, m->fine); inc1 = cents_inc(pitch, dc, m->fine); inc2 = cents_inc(pitch, -dc, m->fine);
        g0 = 13000; g1 = 12000; g2 = 12000; break;
    case KV_OCT:
        inc0 = cents_inc(pitch, 0, m->fine); inc1 = cents_inc(clamp(pitch - 192, 0, 2047), dc / 3, m->fine);
        inc2 = cents_inc(clamp(pitch + 192, 0, 2047), -dc / 3, m->fine);
        g0 = 15000; g1 = 13000; g2 = 7000; break;
    case KV_FIFTH:
        inc0 = cents_inc(pitch, 0, m->fine); inc1 = cents_inc(clamp(pitch + 112, 0, 2047), dc / 3, m->fine);
        inc2 = cents_inc(clamp(pitch - 192, 0, 2047), -dc / 3, m->fine);
        g0 = 14000; g1 = 11000; g2 = 11000; break;
    default:                                              /* P.RING: the sine at 1 .. 4.5 times (DTUNE) */
        inc0 = cents_inc(pitch, 0, m->fine);
        inc1 = (uint32_t)(((uint64_t)inc0 * (uint32_t)(65536 + dt * 1806)) >> 16);
        inc2 = 0;
        g0 = 24000; break;
    }
    /* the cutoff: the knob, the host's FLT (its LFO, ENV DEST, the matrix), the envelope by EGINT, the LFO's
     * right half, the keyboard (half) */
    cut = (c16 >> 8) + m->cutoff + ((m->envq15 * egint) >> 9) + (la > 0 ? (lfo * la) >> 9 : 0) +
          ((v->pitch_cur - 60 * 16) * 8);
    k = 8192 - (int32_t)(((int64_t)r16 * 7900 / 127) >> 16);   /* PEAK: to the edge of singing */
    tsvf_coef_k(&f, clamp(cut, 0, 127 << 8), k);
    for (i = 0; i < n; i++) {
        int32_t a = keys_saw(v->ph[0], inc0), s, v3, bp, lp;
        if (mode == KV_PRING) {
            s = mulq15(mulq15(a, osc_sine(v->ph[1])), g0) + (mulq15(a, 6000));
        } else if (mode == KV_URING) {
            int32_t b = keys_saw(v->ph[1], inc1), c = keys_saw(v->ph[2], inc2);
            s = mulq15(mulq15(a, b), g0) + mulq15(b, g1 / 2) + mulq15(c, g2);
        } else {
            s = mulq15(a, g0);
            if (g1) s += mulq15(keys_saw(v->ph[1], inc1), g1);
            if (g2) s += mulq15(keys_saw(v->ph[2], inc2), g2);
        }
        v->ph[0] += inc0; v->ph[1] += inc1; v->ph[2] += inc2;
        v3 = s - ic2;                                     /* the two-pole low-pass (dsp.c tsvf) */
        bp = (f.a1 * ic1 + f.a2 * v3) >> 13;
        lp = ic2 + ((f.a2 * ic1 + f.a3 * v3) >> 13);
        ic1 = clamp(2 * bp - ic1, -150000, 150000);
        ic2 = clamp(2 * lp - ic2, -150000, 150000);
        out[i] += voice_amp(soft_knee(lp, 16000) * 2, m, i) * 2;
    }
    v->s[0] = ic1;
    v->s[1] = ic2;
}

static uint32_t keys_units(const track_t *t) { return t->p[P_E3] == KV_POLY || t->p[P_E3] == KV_PRING ? 1u : 2u; }

static const preset_t KEYS_PRESETS[] = {
    /* name, {CUT, PEAK, EG, VOICE, DTUNE, EGINT, RATE, LFO}, {A D S R} (EG's), fenv, mono */
    {"KEYS", {70, 30, 32, KV_POLY, 30, 20, 60, 0}, {0, 70, 50, 45}, 0, 0},
    {"POLY BRASS", {56, 24, 46, KV_POLY, 44, 32, 60, 0}, {0, 0, 0, 0}, 0, 0},
    {"UNI BASS", {44, 50, 20, KV_UNI, 50, 28, 60, 0}, {0, 0, 0, 0}, 0, 1},
    {"OCT BASS", {40, 40, 24, KV_OCT, 20, 26, 60, 0}, {0, 0, 0, 0}, 0, 1},
    {"FIFTH LEAD", {72, 44, 60, KV_FIFTH, 30, 14, 70, -10}, {0, 0, 0, 0}, 0, 1},
    {"RING BELL", {96, 20, 18, KV_PRING, 68, 6, 60, 0}, {0, 0, 0, 0}, 0, 0},
    {"RING GRIT", {64, 60, 30, KV_URING, 40, 24, 60, 0}, {0, 0, 0, 0}, 0, 1},
    {"PLUCK", {50, 56, 12, KV_POLY, 24, 40, 60, 0}, {0, 0, 0, 0}, 0, 0},
    {"ORGAN", {84, 10, 64, KV_OCT, 10, 0, 80, -12}, {0, 0, 0, 0}, 0, 0},
    {"PAD", {58, 30, 100, KV_UNI, 70, 10, 30, 12}, {0, 0, 0, 0}, 0, 0},
    {"SWELL", {48, 46, 127, KV_FIFTH, 60, 26, 24, 16}, {0, 0, 0, 0}, 0, 0},
    {"WOBBLE", {40, 80, 50, KV_UNI, 40, 0, 70, 46}, {0, 0, 0, 0}, 0, 1},
};
#define KEYS_NPRESETS NELEM(KEYS_PRESETS)

/* a factory sound loaded (ui.c apply_preset_to): its ADSR from its EG (the presets' own ADSR is the EG's) */
static void keys_preset_loaded(track_t *t, uint32_t pi)
{
    uint32_t part = (uint32_t)(t - trk);
    (void)pi;
    if (t->eng_req != ENGI_KEYS)
        return;
    keys_eg_adsr(t->p[P_E2], t);
    if (part < NPART)
        keys_eg_was[part] = t->p[P_E2];
}

static const engine_t ENG_KEYS = {
    .name = "KEYS",
    .page_title = {"KEYS", "MOTION"},
    .edit = {
        {"CUT", F_CUTOFF, 0, 127, 70, 0, 0},
        {"PEAK", F_PCT, 0, 127, 30, 0, 0},
        {"EG", F_PCT, 0, 127, 32, 0, 0},
        {"VOICE", F_ENUM, 0, 5, 0, N_KEYS_VOICE, 0},
        {"DTUNE", F_PCT, 0, 127, 30, 0, 0},
        {"EGINT", F_BIPCT, -64, 63, 20, 0, 0},
        {"RATE", F_LFOHZ, 0, 127, 60, 0, 0},
        {"LFO", F_BIPCT, -64, 63, 0, 0, 0},
    },
    .presets = KEYS_PRESETS,
    .npresets = KEYS_NPRESETS,
    .knob = {P_E0, P_E1, P_E2, P_E3},      /* the Volca's: CUTOFF, PEAK, the envelope, the voicing */
    .poly = 6,
    .note_on = keys_note_on,
    .render = keys_render,
    .block = keys_block,
    .units = keys_units,
    .keep = 0x03,                          /* s[0] s[1]: the filter over a retrigger */
};
