/* SPDX-License-Identifier: GPL-3.0-only
 * Portions Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * GR!MM's GRAIN: Copyright (C) 2026 GR!MM */
/* fork: GRAIN, a granular cloud for the shared FX rack: GR!MM's GRAIN effect (GRiMMBIENT/grimm firmware/src/grain.c,
 * GPL-3.0-only), which is Felucca's GRAIN engine (hugelton/Felucca eng_grain.c: the Hann grain, its length from SIZE,
 * the interval from DENSITY, the spread and jitter from SCATTER, the level by overlap) over a ring of what is sent to it.
 *   the send's mono sum through the slot's TONE, at half the rate (22.05 kHz) into a ring (0.5 s) -> up to eight
 *   grains read from it, each at its own place behind the newest sample and its own pan -> back to full rate.
 * Its knobs: MIX, SIZE (a grain: 10 ms x 2^(SIZE / 24), 10 .. 390 ms) and MODE (CHAR's place), GR!MM's DENSITY and
 * SCATTER set for each:
 *   DUST    a few grains, far apart, scattered: a sparse crackle of what was played
 *   CLOUD   GR!MM's cloud: dense, the grains from the last half second
 *   SWARM   as dense as it goes, from the whole ring, panned wide
 *   UP      the cloud an octave up (each grain read twice as fast)
 *   DOWN    the cloud an octave down
 *   BACK    each grain read backwards
 *   FREEZE  GR!MM's FREEZE: the ring stops recording, the grains go on from what it holds (choose it to hold a
 *           moment; another mode records again)
 * Port notes: Melodee's slots run sample by sample, so the grains are read a half-rate sample at a time; a grain's
 * read position is fixed point (Q8), so UP, DOWN and BACK are GR!MM's grains at another speed. 22 KiB from the audio
 * arena while it is on. */
#define GE_LEN 11000u                                    /* the ring (half rate): 0.5 s (22 KB: it shares the arena with
                                                         * MASSIVE; and GE_LEN << 8 stays out of the build's ROM-address
                                                         * check, which reads -3145728 .. -4194304 as one) */
#define GE_NG 8u
static const int16_t GE_NORM[GE_NG + 1u] __attribute__((section(".data.fx_sloop"))) =
    {32767, 32767, 23170, 18919, 16384, 14654, 13377, 12385, 11585};   /* 1 / sqrt(overlap), Q15 */
typedef struct { uint32_t pos, left, wph, winc; int32_t step, gl, gr; } ge_grain_t;
typedef struct {
    int16_t ring[GE_LEN];
    ge_grain_t g[GE_NG];
    uint32_t w, quiet, on, rng, len, iv;
    int32_t cd, in_prev, out_l, out_r;
    uint8_t half, ok, size, mode;
} fx_grain_t;
_Static_assert(sizeof(fx_grain_t) < 24u * 1024u, "GRAIN fits 24 KiB");

/* a mode: density (GR!MM's DENSITY 0..127: 2^(D x 10 / 192) grains a second), scatter (0..127), the grains' speed
 * (Q8: 256 as recorded, negative backwards), the ring held */
typedef struct { uint8_t dens, scat; int16_t step; uint8_t hold; } ge_mode_t;
static const ge_mode_t GE_MODE[GE_NMODE] __attribute__((section(".data.fx_sloop"))) = {
    {40, 115, 256, 0},                                   /* DUST */
    {85, 45, 256, 0},                                    /* CLOUD */
    {112, 127, 256, 0},                                  /* SWARM */
    {85, 60, 512, 0},                                    /* UP */
    {80, 60, 128, 0},                                    /* DOWN */
    {80, 70, -256, 0},                                   /* BACK */
    {95, 90, 256, 1},                                    /* FREEZE */
};
static const int16_t GE_HANN[129] __attribute__((section(".data.fx_sloop"))) = {   /* sin^2(pi i / 128), Q15 */
    0, 20, 79, 177, 315, 491, 705, 958, 1247, 1573, 1935, 2331, 2761, 3224, 3719, 4244,
    4799, 5381, 5990, 6624, 7281, 7961, 8660, 9379, 10114, 10864, 11628, 12403, 13187, 13980, 14778, 15580,
    16383, 17187, 17989, 18787, 19580, 20364, 21139, 21903, 22653, 23388, 24107, 24806, 25486, 26143, 26777, 27386,
    27968, 28523, 29048, 29543, 30006, 30436, 30832, 31194, 31520, 31809, 32062, 32276, 32452, 32590, 32688, 32747,
    32767, 32747, 32688, 32590, 32452, 32276, 32062, 31809, 31520, 31194, 30832, 30436, 30006, 29543, 29048, 28523,
    27968, 27386, 26777, 26143, 25486, 24806, 24107, 23388, 22653, 21903, 21139, 20364, 19580, 18787, 17989, 17187,
    16384, 15580, 14778, 13980, 13187, 12403, 11628, 10864, 10114, 9379, 8660, 7961, 7281, 6624, 5990, 5381,
    4799, 4244, 3719, 3224, 2761, 2331, 1935, 1573, 1247, 958, 705, 491, 315, 177, 79, 20,
    0,
};
static inline uint32_t ge_rnd(fx_grain_t *s)
{
    uint32_t x = s->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return s->rng = x;
}
static void ge_design(fx_grain_t *s, uint32_t size, uint32_t mode)
{
    float len = 0.010f * (FS / 2.0f) * fm_exp2f((float)size / 24.0f);
    float iv = (FS / 2.0f) * fm_exp2f(-(float)GE_MODE[mode].dens * 10.0f / 192.0f);
    s->len = (uint32_t)len < 16u ? 16u : (uint32_t)len;
    s->iv = (uint32_t)iv < 1u ? 1u : (uint32_t)iv;
    s->size = (uint8_t)size;
    s->mode = (uint8_t)mode;
}

/* a grain now: free voice, a place behind the newest sample (as far as it reads, so it never reaches it), a pan */
static void ge_spawn(fx_grain_t *s, const ge_mode_t *m)
{
    uint32_t k, len = s->len, span, d, ov, sc = m->scat, reach;
    int32_t pan, gain;
    ge_grain_t *g;
    for (k = 0; k < GE_NG && (s->on >> k & 1u); k++)
        ;
    if (k == GE_NG)
        return;
    g = &s->g[k];
    reach = m->step > 256 ? len * (uint32_t)m->step / 256u : len;   /* (UP reads twice its length) */
    if (reach + 64u >= GE_LEN) {                        /* (longer than the ring holds: as long as it can) */
        reach = GE_LEN - 65u;
        len = m->step > 256 ? reach * 256u / (uint32_t)m->step : reach;
    }
    span = GE_LEN - 32u - reach;
    d = reach + 2u + (uint32_t)(((uint64_t)span * sc * (ge_rnd(s) & 0xFFFFu)) >> 23);   /* (sc / 128 of the span) */
    if (d >= GE_LEN - 2u) d = GE_LEN - 2u;
    g->pos = ((s->w + GE_LEN - d) % GE_LEN) << 8;
    g->step = m->step;
    g->wph = 0;
    g->winc = 0xFFFFFFFFu / len;
    g->left = len;
    ov = len / s->iv;
    gain = GE_NORM[ov < 1u ? 1u : ov > GE_NG ? GE_NG : ov];
    pan = (((int32_t)(ge_rnd(s) & 0xFFFFu) - 32768) * (int32_t)sc) / 127;
    g->gl = mulq15(gain, mulq15(23170, 32768 - pan));
    g->gr = mulq15(gain, mulq15(23170, 32768 + pan));
    s->on |= 1u << k;
}

static __attribute__((noinline,section(".audio_text"))) void fx_grain_run(fx_state_t *restrict f, fx_grain_t *restrict s,
                                                                          uint32_t n, int32_t target, int32_t *restrict l,
                                                                          int32_t *restrict r)
{
    uint32_t mode = (uint32_t)clamp(f->character, 0, GE_NMODE - 1), size = (uint32_t)clamp(f->rate, 0, 127), i, k;
    const ge_mode_t *m = &GE_MODE[mode];
    int32_t mix = f->mix;
    if (!s->ok) {
        memset(s, 0, sizeof *s);
        s->ok = 1;
        s->rng = 0x2545F491u;
        s->quiet = GE_LEN;
        ge_design(s, size, mode);
    } else if (s->size != size || s->mode != mode) {
        ge_design(s, size, mode);
    }
    if (!n)
        return;
    for (i = 0; i < n; i++) {
        int32_t dry_l = l[i], dry_r = r[i], wl, wr;
        int32_t mono = fx_div_pow2(clamp(dry_l, -1048575, 1048575) + clamp(dry_r, -1048575, 1048575), 1);
        int32_t x = fx_tone_input(f, mono, 1.0f / (0.010f * FS));
        if (s->half ^= 1u) {
            s->in_prev = x;
            wl = s->out_l;
            wr = s->out_r;
        } else {
            int32_t a = fx_div_pow2(clamp((s->in_prev + x) >> 1, -262143, 262143), 3), ol = 0, orr = 0;
            if (!m->hold) {                             /* the ring records (FREEZE: it holds) */
                s->ring[s->w] = (int16_t)clamp(a, -32767, 32767);
                s->quiet = a ? 0u : s->quiet + (s->quiet < GE_LEN);
                if (++s->w == GE_LEN) s->w = 0;
            }
            if (s->quiet < GE_LEN || m->hold) {         /* (a silent ring: no grains) */
                if (--s->cd <= 0) {                     /* the next grain, its interval jittered by SCATTER */
                    int32_t j = (((int32_t)(ge_rnd(s) & 0xFFFFu) - 32768) * (int32_t)m->scat) / 254;
                    ge_spawn(s, m);
                    s->cd = (int32_t)s->iv + mulq15((int32_t)s->iv, j);
                    if (s->cd < 1) s->cd = 1;
                }
            }
            for (k = 0; k < GE_NG; k++) {
                ge_grain_t *g = &s->g[k];
                uint32_t p0, p1, wi;
                int32_t y, fr, wv;
                if (!(s->on >> k & 1u))
                    continue;
                p0 = g->pos >> 8, p1 = p0 + 1u == GE_LEN ? 0u : p0 + 1u, fr = (int32_t)(g->pos & 255u);
                y = s->ring[p0] + (((s->ring[p1] - s->ring[p0]) * fr) >> 8);
                wi = g->wph >> 25;
                wv = GE_HANN[wi] + (((GE_HANN[wi + 1u] - GE_HANN[wi]) * (int32_t)((g->wph >> 10) & 0x7FFFu)) >> 15);
                y = (y * wv) >> 15;
                ol += (y * g->gl) >> 15;
                orr += (y * g->gr) >> 15;
                g->wph += g->winc;
                g->pos = (uint32_t)((int32_t)g->pos + g->step);
                if ((int32_t)g->pos < 0) g->pos += GE_LEN << 8;
                else if (g->pos >= GE_LEN << 8) g->pos -= GE_LEN << 8;
                if (!--g->left) s->on &= ~(1u << k);
            }
            ol *= 8, orr *= 8;                          /* (the ring's scale back to the bus's) */
            wl = (s->out_l + ol) >> 1;
            wr = (s->out_r + orr) >> 1;
            s->out_l = ol;
            s->out_r = orr;
        }
        if (mix != target) mix += clamp(target - mix, -128, 128);
        l[i] = dry_l + fx_scale(clamp(wl, -262143, 262143) - dry_l, (uint32_t)mix * 2u);
        r[i] = dry_r + fx_scale(clamp(wr, -262143, 262143) - dry_r, (uint32_t)mix * 2u);
    }
    f->mix = mix;
}
