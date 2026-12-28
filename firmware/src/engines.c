/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio)
 * Portions Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol) and the parts'
 * sounds at power-on. */
#include "dsp.c"
#include "audio_batch.h"
#if MELODEE_PROPHET
#include "eng_prophet_test.c"
#endif
#include "eng_phase.c"
#include "eng_cz.c"
#include "eng_sid.c"
#if MELODEE_LEGACY_EXTRAS
#include "eng_formant.c"
#endif
#include "eng_trio.c"
#include "eng_wheel.c"
#include "eng_phys.c"           /* PHYS: DaisySP physical models (phys_dsp.c, MIT) */
#include "eng_drum.c"           /* DRUM: synthesized 808 circuits (drum_808.c), the 909, a C64's SID (drum_sid.c) */
#if MELODEE_LEGACY_EXTRAS
#include "eng_noise.c"
static void noise_preset_loaded(track_t *t, uint32_t pi) { (void)t; (void)pi; }   /* (fork: Caravel's NOISE's hook) */
#elif LIBECCIO_NOISE
#include "eng_noise_cv.c"       /* fork: NOISE, Caravel's (MIT) */
#endif
#include "eng_fm6.c"            /* FM6: 6-operator FM rendered as Dexed renders it (fm6_core.c) */
#include "eng_midi.c"
#include "eng_pulsar.c"         /* PULSAR: big driven drums after the Pulsar-23 */
#include "eng_keys.c"           /* KEYS: after the Volca Keys */
#include "eng_voice.c"          /* VOICE: GR!MM's sung vowels (the formant DSP of eng_formant.c) */
static void *eng_part_state(uint32_t part, uint32_t bytes);   /* fork: a part's engine state in the arena (below) */
#include "eng_ensemble.c"       /* ENSEMBLE: string machine with its ensemble (Caravel, GPL-3.0) */
#include "eng_drone.c"          /* DRONE: four coupled cells (Caravel, GPL-3.0) */
#include "eng_va.c"             /* VA: GR!MM's saws, squares and SUPERSAW (Felucca's ANALOG loop) */
#include "eng_choir.c"          /* CHOIR: GR!MM's choirs of real singers (VocalSet cycles, CC BY 4.0) */
#include "eng_moog.c"           /* MOOG: Minimoog-style ladder synth (FMini-1, GPL-3.0) */
#include "eng_hades.c"          /* HADES: dark sub-bass synth (Caravel, GPL-3.0) */
#include "eng_sem.c"            /* SEM: Oberheim-style state-variable synth (Caravel, GPL-3.0) */
#if MELODEE_SLICE
#include "eng_slice.c"
#else
static void slice_gone_note_on(struct track *t, voice_t *v) { (void)t; (void)v; }
static void slice_gone_render(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    (void)t; (void)v; (void)out; (void)n; (void)m;
}
static const engine_t ENG_RETIRED = {         /* 13 without MELODEE_SLICE: reserved, never offered (eng_ok) */
    .name = "-",
    .page_title = {"-", "-"},
    .edit = {{"-", F_INT, 0, 0, 0, 0, 0}, {"-", F_INT, 0, 0, 0, 0, 0}, {"-", F_INT, 0, 0, 0, 0, 0},
             {"-", F_INT, 0, 0, 0, 0, 0}, {"-", F_INT, 0, 0, 0, 0, 0}, {"-", F_INT, 0, 0, 0, 0, 0},
             {"-", F_INT, 0, 0, 0, 0, 0}, {"-", F_INT, 0, 0, 0, 0, 0}},
    .note_on = slice_gone_note_on,
    .render = slice_gone_render,
    .knob = {P_E4, P_E5, P_E6, P_REL},
};
#endif

/* Each track owns only its selected engine's working state. Simple engines
 * use voice_t alone. State is released after the old engine's switch fade. */
#include "resources.c"
static uint32_t eng_state_size(uint32_t e)
{
    switch (e) {
#if MELODEE_PROPHET
    case ENGI_PROPHET: return sizeof(p5_part_t);
#if MELODEE_PROPHET_PROTOTYPE
    case 0: return sizeof(p5_part_t);
#endif
#endif
#if MELODEE_LEGACY_EXTRAS
    case ENGI_PHYS: return sizeof(phys_slot_t) * PHYS_POLY;
#endif
#if MELODEE_LEGACY_EXTRAS || LIBECCIO_WHEEL
    case 7: return sizeof(drw_part_t);
#endif
#if MELODEE_LEGACY_EXTRAS || LIBECCIO_PHASE
    case 2:                                         /* (PHASE: CZ-1's core) */
#endif
    case ENGI_CZ: return sizeof(cz_part_t);
    case 3: return sizeof(sid_part_t);              /* SID (eng_sid.c) */
    case ENGI_DRUM: return sizeof(drum909_part_t);
    case ENGI_FM6: return sizeof(fm6_part_t);
    case ENGI_ENSEMBLE: return sizeof(ens_t);      /* fork */
    case ENGI_DRONE: return sizeof(drone_part_t);
    case ENGI_CHOIR: return sizeof(ch_part_t);
#if MELODEE_SLICE
    case ENGI_SLICE: return sizeof(slc_rb_t);
#endif
    default: return 0;
    }
}
static void eng_state_clear(uint32_t part)
{
    if (part < NPART) resource_release(RES_ENGINE0 + part);
}
static void eng_state_reset(void) { for (uint32_t k = 0; k < NPART; k++) eng_state_clear(k); }
static int eng_state_prepare(const track_t *t)
{
    uint32_t size = t->engine==ENGI_DRUM?drum_bytes(t):eng_state_size(t->engine);
    return !size || resource_get(RES_ENGINE0 + (uint32_t)(t - trk), size) != 0;
}
static void *eng_part_state(uint32_t part, uint32_t bytes) { return resource_get(RES_ENGINE0 + part % NPART, bytes); }
static phys_slot_t *phys_slots(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(phys_slot_t) * PHYS_POLY); }
static drum909_part_t *drum909_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(drum909_part_t)); }
static drum_lane_t *drum_kit_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(drum_lane_t) * DV_NLANE); }
static dsk_part_t *dsk_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(dsk_part_t)); }
static drw_part_t *drw_of(const track_t *t) { return resource_get(RES_ENGINE0 + (uint32_t)(t - trk), sizeof(drw_part_t)); }
static fm6_part_t *fm6_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(fm6_part_t)); }
static cz_part_t *cz_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(cz_part_t)); }
static sid_part_t *sid_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(sid_part_t)); }
#if MELODEE_PROPHET
static p5_part_t *p5_part(uint32_t part) { return resource_get(RES_ENGINE0 + part % NPART, sizeof(p5_part_t)); }
#endif
#if MELODEE_SLICE
static int16_t (*slc_rbuf(uint32_t part))[SLC_RB] { return resource_get(RES_ENGINE0 + part % NPART, sizeof(slc_rb_t)); }
#endif

/* the editor protocol, user presets and projects store these indices: append, never reorder */
static const engine_t *const ENGINES[NENGINES] = {
#if MELODEE_PROPHET_PROTOTYPE
    &ENG_P5_TEST,                /* test firmware only: RAM patches, NEVER persist */
#else
    &ENG_RETIRED,                /* 0: retired ANALOG; stored ID reserved */
#endif
    &ENG_RETIRED,                /* 1: retired DIGITAL; stored ID reserved */
#if MELODEE_LEGACY_EXTRAS || LIBECCIO_PHASE
    &ENG_PHASE,                  /* 2 (fork: back, LIBECCIO_PHASE) */
#else
    &ENG_RETIRED,                /* 2: retired PHASE; stored ID reserved (its core: CZ-1's) */
#endif
    &ENG_SID,                    /* 3: SID replaces LOFI without reusing a stored ID */
    &ENG_RETIRED,                /* 4: retired SAMPLE; reserved to preserve stored indices */
#if MELODEE_LEGACY_EXTRAS
    &ENG_FORMANT,                /* 5 VOICE (eng_formant.c: "voice" is a sounding note in voice.c) */
#else
    &ENG_RETIRED,                /* 5: retired VOICE; stored ID reserved */
#endif
#if MELODEE_LEGACY_EXTRAS
    &ENG_TRIO,
#else
    &ENG_RETIRED,                /* 6: retired TRIO; stored ID reserved */
#endif
#if MELODEE_LEGACY_EXTRAS || LIBECCIO_WHEEL
    &ENG_WHEEL,                  /* 7 (fork: back, LIBECCIO_WHEEL) */
#else
    &ENG_RETIRED,                /* 7: retired WHEEL; stored ID reserved */
#endif
    &ENG_RETIRED,                /* 8: retired GRAIN; stored index reserved */
#if MELODEE_LEGACY_EXTRAS
    &ENG_PHYS,
#else
    &ENG_RETIRED,                /* 9: retired PHYS; stored ID reserved */
#endif
    &ENG_DRUM,                   /* 10 (ENGI_DRUM) */
#if MELODEE_LEGACY_EXTRAS
    &ENG_NOISE,                  /* 11 */
#elif LIBECCIO_NOISE
    &ENG_NOISE_CV,               /* 11: fork, Caravel's NOISE */
#else
    &ENG_RETIRED,                /* 11: retired NOISE; stored ID reserved */
#endif
    &ENG_FM6,                    /* 12 (ENGI_FM6) */
#if MELODEE_SLICE
    &ENG_SLICE,                  /* 13 (ENGI_SLICE) */
#else
    &ENG_RETIRED,             /* 13: reserved (MELODEE_SLICE=0 builds without SLICE) */
#endif
    &ENG_RETIRED,                /* 14: retired OBXF; stored index reserved */
    &ENG_CZ,                     /* 15: native Casio CZ-1 */
    &ENG_RETIRED, &ENG_RETIRED, &ENG_RETIRED, /* 16..18 reserved */
    &ENG_P5_TEST,                /* 19: Prophet (ANALOG's ID 0 stays reserved) */
    &ENG_RETIRED,                /* 20: Prophet user-preset namespace */
    &ENG_MIDI,                   /* 21: USB MIDI Track */
    &ENG_SEM,                    /* 22: SEM */
    &ENG_HADES,                  /* 23: HADES */
    &ENG_MOOG,                   /* 24: MOOG */
    &ENG_PULSAR,                 /* 25: PULSAR */
    &ENG_VOICE,                  /* 26: VOICE (GR!MM's) */
    &ENG_KEYS,                   /* 27: KEYS */
    &ENG_CHOIR,                  /* 28: CHOIR */
    &ENG_ENSEMBLE,               /* 29: ENSEMBLE */
    &ENG_DRONE,                  /* 30: DRONE */
    &ENG_VA,                     /* 31: VA */
};

/* a track's engine number as an index (the audio paths: a compare, cheaper than % NENGINES; a bad number: 0) */
static inline uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* preset k (< npresets) of e: its row, or one made on demand (Prophet, CZ-1: their names live in the native data).
 * Made presets take turns in two slots: two can be held at once (main loop only) */
static const preset_t *eng_preset(const engine_t *e, uint32_t k)
{
    static preset_t made[2];
    static char made_name[2][21];
    static uint8_t turn;
    if (e->presets)
        return &e->presets[k];
    turn ^= 1u;
    memset(&made[turn], 0, sizeof made[turn]);
    made_name[turn][0] = 0;
    made[turn].name = made_name[turn];
    e->preset_make(k, &made[turn], made_name[turn]);
    return &made[turn];
}

/* the order the engines are shown in (PRESETS browsing and its ENG knob, the editor's list):
 * engine indices, never a retired one. The indices stay as they are (the
 * stores and the protocol hold them); only this table orders them */
static const uint8_t ENGINE_ORDER[NENG_SHOWN] = {
    ENGI_KEYS, ENGI_MOOG, ENGI_SEM, ENGI_HADES, ENGI_VA, ENGI_ENSEMBLE, ENGI_DRONE, ENGI_CHOIR, ENGI_VOICE, ENGI_PULSAR,   /* fork: its own engines first */
    ENGI_PROPHET,                /* Prophet replaces ANALOG in new-sound browsing */
    12,                          /* FM6 */
#if LIBECCIO_PHASE && !MELODEE_LEGACY_EXTRAS
    2,                           /* fork: PHASE */
#endif
#if LIBECCIO_WHEEL && !MELODEE_LEGACY_EXTRAS
    7,                           /* fork: WHEEL */
#endif
#if LIBECCIO_NOISE && !MELODEE_LEGACY_EXTRAS
    11,                          /* fork: NOISE (Caravel's) */
#endif
#if MELODEE_LEGACY_EXTRAS
    2, ENGI_CZ, 3, 5,             /* PHASE CZ-1 SID VOICE */
    6, 7, 9,
    11,                          /* NOISE */
#else
    ENGI_CZ, 3,                   /* CZ-1 SID */
#endif
#if MELODEE_SLICE
    13,                          /* SLICE */
#endif
    10,                          /* DRUM */
    ENGI_MIDI,
};

/* Retired synth records (ANALOG and DIGITAL since 2.0 too) retain their stored identity and render silence.
 * Never relabel retired records FM6. */
static int eng_extra_retired(uint32_t e)
{
#if !MELODEE_PROPHET_PROTOTYPE
    if (e == ENGI_ANALOG) return 1;
#endif
    return e == ENGI_DIGITAL || (!MELODEE_LEGACY_EXTRAS && ((e == 2u && !LIBECCIO_PHASE) || e == 5u || e == 6u || (e == 7u && !LIBECCIO_WHEEL) || e == 9u || (e == 11u && !LIBECCIO_NOISE)));
}
/* the engines one can pick, in ENGINE_ORDER: eng_ok(e), the n-th of them
 * eng_vis(n), e's place among them eng_rank(e), the next / previous one eng_step(e, dir) (wraps) */
static int eng_ok(uint32_t e)
{
    return e < NENGINES && e != USER_NATIVE_P5 && !(e >= 16u && e <= 18u) && !eng_extra_retired(e) && e != 4u && e != 8u && e != 14u && (MELODEE_SLICE || e != ENGI_SLICE);
}
static uint32_t eng_sound_idx(uint32_t e)
{
    return eng_extra_retired(e) || eng_ok(e) ? e : ENGI_FM6;
}
static uint32_t eng_vis(uint32_t n) { return ENGINE_ORDER[n % NENG_SHOWN]; }
static uint32_t eng_rank(uint32_t e)
{
    uint32_t n;
    if (!eng_ok(e))
        e = ENGI_FM6;                            /* (a retired or reserved engine: FM6's place) */
    for (n = 0; n < NENG_SHOWN && ENGINE_ORDER[n] != e; n++)
        ;
    return n < NENG_SHOWN ? n : 0u;
}
static uint32_t eng_step(uint32_t e, int32_t dir)
{
    return eng_vis((eng_rank(e % NENGINES) + (dir > 0 ? 1u : NENG_SHOWN - 1u)) % NENG_SHOWN);
}

/* the parts at power-on and in a new song (engine, preset; the steps empty): poly, bass, lead, drums. IT'S A
 * PROPHET 5, FM6 SOLID BASS, CZ-1 SYNTH.LEAD 1, 808 KIT (until 2026-10-16: PROPHET FUNK BASS II, FM6 PAD, SID INIT
 * SID, 808 KIT) */
/* fork: Libeccio's own engines: MOOG MINI BASS, SEM WARM PAD, HADES DEEP SUB, PULSAR. Melodee's (It's a Prophet 5,
 * FM6 SOLID BASS, CZ-1 SYNTH.LEAD 1, 808 KIT) stay for its own tests, which are written around them
 * (LIBECCIO_MELODEE_DEFAULTS: tests/hostsim.c) */
static const uint8_t TRK_DEF_LIBECCIO[NPART][2] = {{ENGI_MOOG, 0}, {ENGI_SEM, 1}, {ENGI_HADES, 0}, {ENGI_PULSAR, 0}};
static const uint8_t TRK_DEF_MELODEE[NPART][2] = {{ENGI_PROPHET, 1}, {ENGI_FM6, 10}, {ENGI_CZ, 52}, {ENGI_DRUM, 0}};
#ifndef LIBECCIO_MELODEE_DEFAULTS
#define LIBECCIO_MELODEE_DEFAULTS 0
#endif
/* fork: LIBECCIO_UI 1: Libeccio's own HOME (the part card, the macros on its knobs, SELECT turning the LIBRARY, the
 * LIBRARY first in LIST, a knob's range in about 24 detents). 0 (the default, since 2026-12): Melodee's interface as it
 * was; the engines, the sounds, the MIDI slots, the LIBRARY (a LIST) and the pattern tools stay */
#ifndef LIBECCIO_UI
#define LIBECCIO_UI 0
#endif
#if LIBECCIO_MELODEE_DEFAULTS
#define TRK_DEF TRK_DEF_MELODEE
#else
#define TRK_DEF TRK_DEF_LIBECCIO
#endif
/* fork: a new song's reverb: MASSIVE (HALL) in the shared rack's first slot, and each track's send into it (the bass
 * a little, the pad more, the drums some), so the reverb is there from the start */
static const uint8_t TRK_SEND_LIBECCIO[NPART] = {14, 46, 10, 20};
static void libeccio_song_defaults(void)
{
#if !LIBECCIO_MELODEE_DEFAULTS
    uint32_t k;
    song.g[G_MFXTYPE] = FX_MASSIVE;
    song.g[G_MFXMIX] = 127;
    song.g[G_MFXRATE] = 72;
    song.g[G_MFXCHAR] = 0;
    for (k = 0; k < NPART; k++)
        trk[k].p[P_FXSEND] = TRK_SEND_LIBECCIO[k];
#endif
}
/* track k's power-on engine and preset: TRK_DEF's, a MIDI-only track the MIDI Track's */
static uint32_t trk_def_engine(uint32_t k) { return k < NPART ? TRK_DEF[k][0] : ENGI_MIDI; }
static uint32_t trk_def_preset(uint32_t k) { return k < NPART ? TRK_DEF[k][1] : 0u; }
