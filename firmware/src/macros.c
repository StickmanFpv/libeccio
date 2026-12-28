/* SPDX-License-Identifier: GPL-3.0-only */
/* fork: the macros. Four knobs on HOME, the same four on every sound (-64 .. 63, 0 = the sound as made), each moving
 * several things at once, as a soft synth's macros:
 *   TONE    the filter: the cutoff (every engine's, through the FLT modulation)
 *   BITE    the edge: the resonance and the drive (each engine's own: MACRO_BITE), elsewhere the SHP modulation
 *   SHAPE   the envelope's length: left a short pluck, right a long swell (ATK DEC REL; PULSAR: its four decays)
 *   SPACE   the reverb: the send into the shared rack, and a longer release with it
 * They modulate, as the matrix does (mod.c): the stored sound is never changed, so a macro back at 0 is the sound
 * again, and a new sound starts with them at 0. In the audio ISR, after mod_begin, before the part renders:
 * the offsets go into t->p (and into mod.cut, mod.shp), mod_end puts the stored values back. Each glides (~30 ms
 * over half its range), so a knob's steps are a sweep. They are stored in the track (P_MACRO0..3, projects keep
 * them). Only on Libeccio's own build: the host tests keep Melodee (LIBECCIO_MELODEE_DEFAULTS). */
static int32_t macro_cur[NPART][MACRO_N];              /* the macros as they glide, Q8 */

/* BITE's parameters per engine: {EDIT k, weight (64: one step a step)}, up to two */
static const struct { uint8_t eng, id[2], w[2]; } MACRO_BITE[] = {
    {ENGI_SEM, {P_E5, 0}, {64, 0}},
    {ENGI_HADES, {P_E5, P_E6}, {40, 64}},
    {ENGI_MOOG, {P_E1, P_E3}, {50, 64}},
    {ENGI_KEYS, {P_E1, 0}, {64, 0}},
    {ENGI_VOICE, {P_E2, 0}, {64, 0}},
    {ENGI_CHOIR, {P_E3, 0}, {64, 0}},
    {ENGI_ENSEMBLE, {P_E6, 0}, {64, 0}},
    {ENGI_DRONE, {P_E4, 0}, {64, 0}},
    {ENGI_VA, {P_E3, 0}, {64, 0}},
    {ENGI_PULSAR, {P_E6, P_E4}, {64, 24}},
};

/* the stored value of parameter id becomes v (an engine writing its own parameters in the ISR, as KEYS's EG does):
 * where a macro or the matrix holds it this block, the value mod_end puts back */
static void macro_store(track_t *t, uint32_t id, int16_t v)
{
    uint32_t j;
    t->p[id] = v;
    for (j = 0; mod.on && j < mod.nk; j++)
        if (mod.kid[j] == id)
            mod.keep[j] = v;
}

/* parameter id by off (its range), held for mod_end */
static void macro_add(track_t *t, uint32_t id, int32_t off)
{
    const param_desc_t *pd = id >= P_E0 ? &ENGINES[t->engine]->edit[id - P_E0] : &TP[id];
    uint32_t j;
    if (!off)
        return;
    for (j = 0; j < mod.nk && mod.kid[j] != id; j++)
        ;
    if (j == mod.nk) {
        if (j >= NELEM(mod.kid))
            return;
        mod.kid[j] = (uint8_t)id;
        mod.keep[j] = t->p[id];
        mod.nk++;
    }
    t->p[id] = (int16_t)clamp(t->p[id] + off, pd->min, pd->max);
}

/* mix.c: mod_begin, then the macros */
static __attribute__((noinline)) int macro_mod_begin(track_t *t)
{
    int r = mod_begin(t);
#if !LIBECCIO_MELODEE_DEFAULTS
    uint32_t part = (uint32_t)(t - trk), k, any = 0;
    int32_t v[MACRO_N];
    if (part >= NPART || t->engine == ENGI_MIDI)
        return r;
    for (k = 0; k < MACRO_N; k++) {
        int32_t want = clamp(t->p[P_MACRO0 + k], -64, 63) * 256, c = macro_cur[part][k];
        c += clamp(want - c, -384, 384);
        macro_cur[part][k] = c;
        v[k] = c / 256;
        any |= (uint32_t)(c != 0);
    }
    if (!any)
        return r;
    if (!mod.on) {                                      /* the matrix idle: the macros alone */
        mod.on = 1;
        mod.amp = 0;
        mod.nv = mod.nk = 0;
        mod.pit = mod.cut = mod.shp = 0;
        mod.gain = mod.ldep = 32767;
    }
    mod.cut += v[0] * 256;                              /* TONE: the cutoff, half its range each way */
    {                                                   /* BITE */
        uint32_t i, found = 0;
        for (i = 0; i < NELEM(MACRO_BITE); i++)
            if (MACRO_BITE[i].eng == t->engine) {
                found = 1;
                macro_add(t, MACRO_BITE[i].id[0], v[1] * MACRO_BITE[i].w[0] / 64);
                if (MACRO_BITE[i].w[1])
                    macro_add(t, MACRO_BITE[i].id[1], v[1] * MACRO_BITE[i].w[1] / 64);
            }
        if (!found)
            mod.shp += v[1] * 256;
    }
    if (v[2]) {                                         /* SHAPE: the envelope's times (PULSAR: its decays) */
        macro_add(t, P_ATK, v[2] > 0 ? v[2] * 3 / 4 : v[2]);
        macro_add(t, P_DEC, v[2] * 3 / 4);
        if (t->engine == ENGI_PULSAR)
            macro_add(t, P_SUS, v[2] * 3 / 4);          /* (its SUS is the metal's decay) */
        macro_add(t, P_REL, v[2]);
    }
    if (v[3]) {                                         /* SPACE: the send, the release */
        macro_add(t, P_FXSEND, v[3] * 2);
        macro_add(t, P_REL, v[3] / 3);
    }
    return 1;
#else
    return r;
#endif
}
