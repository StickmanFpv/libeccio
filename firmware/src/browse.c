/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio) */
/* The sound browser (the PRESETS knob, SAVE > PRESETS): one list of every sound, in ENGINE_ORDER each engine's factory
 * presets and then its native user slots, then the general user presets. LIST (KNOB 4 of PRESETS) shows all of it, the
 * favourites (FAV, favorites.filter as before), the sounds loaded lately (RECENT, kept in RAM) or one category.
 * Categories follow Felucca 1.4's category.c (Leo Kuroshita, Hügelton Instruments): its numbers 1..8, then Melodee's.
 * Factory presets have a letter each below; native and user slots take the category of a factory sound of their
 * engine with the same name, else the words in their name, cached until a user bank changes (up_gen).
 * A turn moves a pending place in the list, drawn at once; its sound loads when the knob rests (BROWSE_REST_MS) or at
 * once for a slow detent, so a fast turn does not load every sound it passes. Included by ui.c. */
static void preset_go(uint32_t n);

enum { CAT_NONE, CAT_BASS, CAT_LEAD, CAT_PAD, CAT_PLUCK, CAT_KEYS, CAT_DRUM, CAT_FX, CAT_OTHER,
       CAT_ORGAN, CAT_STRING, CAT_BRASS, CAT_WIND, CAT_BELL, CAT_N };
static const char *const CAT_NAME[CAT_N] = {"-", "BASS", "LEAD", "PAD", "PLUCK", "KEYS", "DRUM", "FX", "OTHER",
                                            "ORGAN", "STRING", "BRASS", "WIND", "BELL"};
static const char CAT_LETTER[CAT_N + 1u] = "?BLPUKDFOGSRWE";   /* a letter's index is its CAT_* */
static const uint8_t CAT_ORDER[] = {CAT_BASS, CAT_LEAD, CAT_PAD, CAT_KEYS, CAT_ORGAN, CAT_STRING, CAT_BRASS, CAT_WIND,
                                    CAT_PLUCK, CAT_BELL, CAT_DRUM, CAT_FX, CAT_OTHER};   /* LIST's order */

/* the factory presets' categories, a letter per preset in its engine's order; tests/ui_test.c checks each string's
 * length against its engine's preset count. An engine without one: cat_of_engine */
static const char *const PRESET_CAT[NENGINES] = {
    [ENGI_MIDI] = "O",                                  /* non-audio destination: OTHER */
    [ENGI_SEM] = "RPSBPLPK",                            /* SEM: BRASS PAD STRING BASS PAD LEAD PAD KEYS */
    [ENGI_HADES] = "BBBBBBUL",                          /* HADES: basses, DARK PLK, RAW LEAD */
    [ENGI_MOOG] = "BBLLRPWULBPL",                       /* MOOG */
    [ENGI_VOICE] = "PPFPFFLBLP",
    [ENGI_KEYS] = "KRBBLEFUGPPB",                       /* KEYS */                        /* VOICE: GR!MM's choirs, whispers, a lead, a bass */
    [ENGI_ENSEMBLE] = "SPSPPSPPEPFLSP",                  /* ENSEMBLE: Caravel's strings, choirs, drones, a pulse, a solo */
    [ENGI_DRONE] = "PPPPPPPPPPEPFFFP",                  /* DRONE: drones (PAD), IRON BELLS, noisy ones FX */
    [ENGI_VA] = "PPPPPRSK",                             /* VA: GR!MM's pads and drones, brass, strings, a lead */
#if !MELODEE_LEGACY_EXTRAS
    [2] = "RGSLEUPKLK",                                 /* fork: PHASE (its six, GR!MM's four) */
    [11] = "PPPPFFFPFFFP",                              /* fork: NOISE, Caravel's (its categories) */
#endif
    [7] = "GGGGGPGG",                                   /* fork: WHEEL (its five, GR!MM's three) */
    [ENGI_CHOIR] = "PPPPPPPP",                          /* CHOIR: GR!MM's four, four more */
    [ENGI_PULSAR] = "DDDDDDDDDDDDDD",                           /* PULSAR: kits */
#if MELODEE_LEGACY_EXTRAS                                /* (retired: PHASE VOICE NOISE) */
    [2] = "RGSLEUPKLK",                                 /* PHASE: BRASS ORGAN STRING RESO BELL WIRE; fork: GR!MM's four */
    [5] = "PLBF",                                       /* VOICE: CHOIR AAH, VOX LEAD, WOW BASS, WHISPER */
    [11] = "FFFF",                                      /* NOISE */
#endif
    [3] = "OLBBBBBBLLLLLLLLPSPPGGKKUUERFFFF",          /* SID */
    [10] = "DDDD",                                      /* DRUM: the kits (808, 909, SID, SID DIGI) */
    [12] = "KEBRPEGUKRBEEKGSPLUEWEBEO" "PPPEEEEPKKRU",     /* FM6, INIT VOICE; fork: GR!MM's twelve */
    [ENGI_CZ] = "ORRRSSSSSUUUBBBBURWSWWWWUKKKKKKKKGGGGGPPPEEEEEDEESSULLLLFDDDEFFFF",   /* INIT TONE, Casio's 64 */
    [ENGI_PROPHET] =                                    /* INIT, Sequential's 200 */
        "OOOKBPROOOGKLPWPOLOUUBEOEGFPOOBOEOOODDDEOOGKSGBPEPPLBROOOOPOKPKOFOSOOEPRODFLFOOEOULWOPBOLOPKFORGLPOBULROOSKOO"
        "PSBUEFDEEEWEUOUEOOOOSERPUOBOOOBOFLGUGRLOOOBUFOOFEUFORSKKWKLGLGGKROGBGLKSLOOFOFOFLUUEFFEOFEPF",
};
static uint32_t cat_of_engine(uint32_t e) { return e == ENGI_DRUM || e == ENGI_PULSAR ? CAT_DRUM : e == 11u ? CAT_FX : CAT_OTHER; }
static uint32_t preset_cat(uint32_t e, uint32_t k)           /* factory preset k of engine e */
{
    const char *s = e < NENGINES ? PRESET_CAT[e] : 0;
    uint32_t c;
    if (!s || !s[0] || k >= ENGINES[e]->npresets)
        return cat_of_engine(e);
    for (c = 1; c < CAT_N && CAT_LETTER[c] != s[k]; c++)
        ;
    return c < CAT_N ? c : cat_of_engine(e);
}

/* a name's category from its words: the first rule whose word starts a word of the name ('|': and ends it) */
static const struct { uint8_t cat; const char *w; } CAT_WORDS[] = {
    {CAT_KEYS, "PIANO"}, {CAT_KEYS, "EP|"}, {CAT_KEYS, "E.P"}, {CAT_KEYS, "TINE"}, {CAT_KEYS, "WURL"},
    {CAT_KEYS, "CLAV"}, {CAT_KEYS, "HARPSI"}, {CAT_KEYS, "KEYS"}, {CAT_KEYS, "HONKY"}, {CAT_KEYS, "RHODES"},
    {CAT_ORGAN, "ORGAN"}, {CAT_ORGAN, "DRAWBAR"}, {CAT_ORGAN, "HARMONIUM"}, {CAT_ORGAN, "ACCORDION"},
    {CAT_ORGAN, "LESLIE"}, {CAT_ORGAN, "CHURCH"},
    {CAT_BELL, "BELL"}, {CAT_BELL, "STEEL DRUM"}, {CAT_BELL, "TUNED"}, {CAT_BELL, "MARIMBA"}, {CAT_BELL, "XYLO"},
    {CAT_BELL, "VIBRAPHONE"}, {CAT_BELL, "VIBES"}, {CAT_BELL, "MALLET"}, {CAT_BELL, "KALIMBA"}, {CAT_BELL, "GAMELAN"},
    {CAT_BELL, "MUSIC BOX"}, {CAT_BELL, "TUBULAR"}, {CAT_BELL, "GONG"}, {CAT_BELL, "CHIME"}, {CAT_BELL, "CARILLON"},
    {CAT_BELL, "GLOCK"}, {CAT_BELL, "CELESTA"},
    {CAT_DRUM, "DRUM"}, {CAT_DRUM, "KIT|"}, {CAT_DRUM, "PERC"}, {CAT_DRUM, "CONGA"}, {CAT_DRUM, "BONGO"},
    {CAT_DRUM, "TAIKO"}, {CAT_DRUM, "HAT"}, {CAT_DRUM, "TIMPAN"}, {CAT_DRUM, "TOM|"}, {CAT_DRUM, "SNARE"},
    {CAT_DRUM, "KICK"}, {CAT_DRUM, "CLAP"}, {CAT_DRUM, "808"}, {CAT_DRUM, "909"},
    {CAT_BASS, "BASS"}, {CAT_BASS, "SUB|"},
    {CAT_LEAD, "LEAD"}, {CAT_LEAD, "LD|"}, {CAT_LEAD, "SOLO"}, {CAT_LEAD, "SYNC"}, {CAT_LEAD, "GLIDE"},
    {CAT_PAD, "PAD"}, {CAT_PAD, "CHOIR"}, {CAT_PAD, "CHORAL"}, {CAT_PAD, "VOICE"}, {CAT_PAD, "VOCAL"},
    {CAT_PAD, "VOX"}, {CAT_PAD, "AAH"}, {CAT_PAD, "SWELL"}, {CAT_PAD, "DREAM"}, {CAT_PAD, "DRONE"}, {CAT_PAD, "ATMOS"},
    {CAT_STRING, "STRING"}, {CAT_STRING, "CELLO"}, {CAT_STRING, "VIOL"}, {CAT_STRING, "ORCHESTRA"},
    {CAT_STRING, "ENSEMBLE"},
    {CAT_BRASS, "BRASS"}, {CAT_BRASS, "HORN"}, {CAT_BRASS, "TRUMPET"}, {CAT_BRASS, "TROMBONE"}, {CAT_BRASS, "TUBA"},
    {CAT_BRASS, "STAB"},
    {CAT_WIND, "FLUTE"}, {CAT_WIND, "SAX"}, {CAT_WIND, "CLARINET"}, {CAT_WIND, "REED"}, {CAT_WIND, "RECORDER"},
    {CAT_WIND, "HARMONICA"}, {CAT_WIND, "WHISTLE"}, {CAT_WIND, "OBOE"}, {CAT_WIND, "WINDS"},
    {CAT_PLUCK, "PLUCK"}, {CAT_PLUCK, "GUITAR"}, {CAT_PLUCK, "GTR"}, {CAT_PLUCK, "HARP|"}, {CAT_PLUCK, "KOTO"},
    {CAT_PLUCK, "SITAR"}, {CAT_PLUCK, "NYLON"}, {CAT_PLUCK, "PIZZ"}, {CAT_PLUCK, "ARP"}, {CAT_PLUCK, "BANJO"},
    {CAT_FX, "NOISE"}, {CAT_FX, "SWEEP"}, {CAT_FX, "ALIEN"}, {CAT_FX, "SIREN"}, {CAT_FX, "LASER"}, {CAT_FX, "RISER"},
    {CAT_FX, "FX"}, {CAT_FX, "SFX"}, {CAT_FX, "WIND|"}, {CAT_FX, "RAIN"}, {CAT_FX, "JET|"}, {CAT_FX, "ROBOT"},
};
static uint32_t up_ch(char c) { return (uint32_t)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static int word_ch(char c)
{
    uint32_t u = up_ch(c);
    return (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9');
}
static int name_has_word(const char *nm, const char *w)
{
    uint32_t i, j;
    for (i = 0; nm[i]; i++) {
        if (i && word_ch(nm[i - 1u]))
            continue;
        for (j = 0; w[j] && w[j] != '|' && nm[i + j] && up_ch(nm[i + j]) == (uint32_t)w[j]; j++)
            ;
        if (w[j] == '|' ? !word_ch(nm[i + j]) : !w[j])
            return 1;
    }
    return 0;
}
static int name_same(const char *a, const char *b)           /* the first 12 characters, any case */
{
    uint32_t i;
    for (i = 0; i < 12u && (a[i] || b[i]); i++)
        if (up_ch(a[i]) != up_ch(b[i]))
            return 0;
    return 1;
}
static uint32_t cat_guess(uint32_t e, const char *nm)
{
    const engine_t *en = ENGINES[e % NENGINES];
    uint32_t k;
    if (e == ENGI_DRUM || e == 11u)
        return cat_of_engine(e);
    for (k = 0; k < en->npresets; k++)
        if (name_same(eng_preset(en, k)->name, nm))
            return preset_cat(e % NENGINES, k);
    for (k = 0; k < NELEM(CAT_WORDS); k++)
        if (name_has_word(nm, CAT_WORDS[k].w))
            return CAT_WORDS[k].cat;
    return CAT_OTHER;
}

/* list entries: src is the engine of a factory preset, else USER_NATIVE_P5 / _FM / _CZ or USER_GENERAL; k the preset
 * or the slot. The slots' categories: a nibble each (0: not worked out yet), dropped when up_gen moves */
#define BRW_P5 128u                                    /* (native_presets.c, prophet_user.c, core.h assert these) */
#define BRW_FM 64u
#define BRW_CZ 128u
#define BRW_DYN UP_SLOTS
static uint8_t cat_dyn[BRW_DYN / 2u];
static uint32_t cat_dyn_gen = 0xFFFFFFFFu;
static int src_slot(uint32_t src)
{
    return src == USER_GENERAL || src == USER_NATIVE_P5 || src == USER_NATIVE_FM || src == USER_NATIVE_CZ;
}
static uint32_t src_engine(uint32_t src, uint32_t k)       /* the engine that plays entry src, k */
{
    return src == USER_NATIVE_P5 ? ENGI_PROPHET : src == USER_NATIVE_FM ? ENGI_FM6 : src == USER_NATIVE_CZ ? ENGI_CZ :
           src == USER_GENERAL ? up_engine(k) % NENGINES : src % NENGINES;
}
static uint32_t entry_cat(uint32_t src, uint32_t k)
{
    uint32_t i, c;
    char nm[16];
    if (!src_slot(src))
        return preset_cat(src % NENGINES, k);
    i = k;
    if (i >= BRW_DYN)
        return CAT_OTHER;
    if (cat_dyn_gen != up_gen) {
        memset(cat_dyn, 0, sizeof cat_dyn);
        cat_dyn_gen = up_gen;
    }
    c = (cat_dyn[i / 2u] >> (i % 2u * 4u)) & 15u;
    if (!c) {
        if (src == USER_GENERAL)
            up_name(k, nm);
        else
            native_name(src_engine(src, k), k, nm);
        c = cat_guess(src_engine(src, k), nm);
        cat_dyn[i / 2u] |= (uint8_t)(c << (i % 2u * 4u));
    }
    return c;
}
static int entry_ok(uint32_t src, uint32_t k)              /* (a RECENT entry may have been erased since) */
{
    if (src == USER_GENERAL)
        return up_used(k);
    if (src_slot(src))
        return native_used(src_engine(src, k), k);
    return src < NENGINES && eng_ok(src) && k < ENGINES[src]->npresets;
}

/* the entry track t plays (USER_GENERAL, UP_SLOTS: none of the list's) */
static void cur_entry_of(const track_t *t, uint32_t *src, uint32_t *k)
{
    uint32_t u = user_of(t), e = t->eng_req % NENGINES, np = ENGINES[e]->npresets;
    if (u < USER_NONE && t->user_native) {
        *src = e == ENGI_PROPHET ? USER_NATIVE_P5 : e == ENGI_FM6 ? USER_NATIVE_FM : USER_NATIVE_CZ;
        *k = u;
    } else if (u < UP_SLOTS) {
        *src = USER_GENERAL;
        *k = u;
    } else {
        *src = e;
        *k = np ? t->preset % np : 0u;
    }
}
static void cur_entry(uint32_t *src, uint32_t *k) { cur_entry_of(TSEL, src, k); }

/* RECENT: the sounds loaded by browsing, newest first (src << 8 | k; RAM only) */
#define RECENT_N 8u
static uint32_t recent[RECENT_N];
static uint8_t recent_n;
static void recent_push(uint32_t src, uint32_t k)
{
    uint32_t v = src << 16 | (k & 0xFFFFu);
    uint32_t i, j = recent_n < RECENT_N ? recent_n : RECENT_N - 1u;
    for (i = 0; i < recent_n; i++)
        if (recent[i] == v) {
            j = i;
            break;
        }
    if (j == recent_n)
        recent_n++;
    for (; j; j--)
        recent[j] = recent[j - 1u];
    recent[0] = v;
}

/* LIST: 0 ALL, 1 FAV, 2 RECENT, then a category (CAT_ORDER). Each track browses its own (list_trk, RAM): the one picked
 * while it was selected, so PRESETS on one track never turns its sound into the kind another track picked. A track
 * without one (power-on, a project, a new track) takes the last one picked, kept with the settings: a category as the
 * one of its own sound. The category is kept in a byte no engine uses (lcat: CAT_*, 0 none; earlier firmware ignores
 * it and keeps showing ALL / FAV as favorites.filter says, as do the editor and backups); RECENT is not kept */
#define list_lcat (favorites.factory[15][29])
enum { LM_LIB, LM_ALL, LM_FAV, LM_RECENT, LM_CAT };   /* fork: LM_LIB, the LIBRARY, first */
/* fork: the LIBRARY, Libeccio's curated sounds from every engine, eight of each kind in this order (the browser's
 * first LIST, and what a MIDI program change 0..63 loads: lib_pc_poll) */
#define LIB_CATS 8u
static const char *const LIB_CAT_NAME[LIB_CATS] = {"Choir", "Bass", "Keys", "Pads", "Leads", "Plucks", "Drums", "FX"};
static const uint8_t LIBRARY[][2] = {
    /* CHOIR */  {ENGI_CHOIR, 0}, {ENGI_CHOIR, 3}, {ENGI_CHOIR, 2}, {ENGI_VOICE, 0}, {ENGI_CHOIR, 4},
                 {ENGI_ENSEMBLE, 1}, {ENGI_VOICE, 1}, {ENGI_ENSEMBLE, 6},
    /* BASS */   {ENGI_HADES, 0}, {ENGI_MOOG, 0}, {ENGI_KEYS, 2}, {ENGI_HADES, 4}, {ENGI_MOOG, 1}, {ENGI_PROPHET, 52},
                 {ENGI_KEYS, 3}, {ENGI_FM6, 10},
    /* KEYS */   {ENGI_KEYS, 0}, {ENGI_FM6, 0}, {ENGI_PROPHET, 62}, {ENGI_CZ, 28}, {ENGI_KEYS, 8}, {7, 7},
                 {ENGI_SEM, 7}, {ENGI_FM6, 14},
    /* PADS */   {ENGI_SEM, 1}, {ENGI_VA, 0}, {ENGI_ENSEMBLE, 0}, {ENGI_MOOG, 5}, {ENGI_FM6, 25}, {ENGI_DRONE, 0},
                 {ENGI_VA, 6}, {ENGI_PROPHET, 54},
    /* LEADS */  {ENGI_MOOG, 2}, {ENGI_KEYS, 4}, {ENGI_SEM, 5}, {ENGI_MOOG, 8}, {ENGI_VOICE, 6}, {ENGI_PROPHET, 88},
                 {3, 8}, {ENGI_HADES, 7},
    /* PLUCKS */ {ENGI_KEYS, 7}, {ENGI_MOOG, 7}, {ENGI_HADES, 6}, {ENGI_PROPHET, 133}, {ENGI_FM6, 7}, {ENGI_KEYS, 5},
                 {ENGI_FM6, 11}, {ENGI_FM6, 36},
    /* DRUMS */  {ENGI_PULSAR, 0}, {ENGI_PULSAR, 10}, {ENGI_PULSAR, 3}, {ENGI_PULSAR, 8}, {ENGI_PULSAR, 12},
                 {ENGI_DRUM, 0}, {ENGI_DRUM, 1}, {ENGI_PULSAR, 11},
    /* FX */     {ENGI_KEYS, 11}, {ENGI_KEYS, 6}, {ENGI_VOICE, 8}, {ENGI_VOICE, 5}, {ENGI_PULSAR, 4}, {ENGI_PULSAR, 5},
                 {ENGI_DRONE, 12}, {ENGI_DRONE, 8},
};
#define LIB_N NELEM(LIBRARY)
_Static_assert(LIB_N == 8u * LIB_CATS, "the LIBRARY: eight of each kind");
static uint8_t list_all_on;                                /* ALL picked since power-on (else the LIBRARY first) */
#define LM_N (LM_CAT + NELEM(CAT_ORDER))
static uint8_t list_recent;
static uint8_t list_trk[NTRK];                             /* each track's LIST + 1, 0 none */
static struct { uint8_t on, trk, mode, x; uint16_t n; uint32_t t; } brw;   /* the pending place: list index n; x the
                                                                             * turn's acceleration (the browser's badge) */
static uint32_t list_cat(uint32_t c)                       /* category c's LIST (none: ALL) */
{
    uint32_t i;
    for (i = 0; i < NELEM(CAT_ORDER) && CAT_ORDER[i] != c; i++)
        ;
    return i < NELEM(CAT_ORDER) ? LM_CAT + i : LM_ALL;
}
static uint32_t list_saved(void)                            /* the last LIST picked */
{
    if (favorites.filter)
        return LM_FAV;
    if (list_recent)
        return LM_RECENT;
    return list_lcat ? list_cat(list_lcat) : list_all_on || LIBECCIO_MELODEE_DEFAULTS || !LIBECCIO_UI ? LM_ALL : LM_LIB;
}
static uint32_t trk_list(uint32_t t)                        /* the LIST track t browses */
{
    uint32_t m = list_trk[t % NTRK], src, k;
    if (m)
        return m - 1u;
    m = list_saved();
    if (m < LM_CAT)
        return m;
    cur_entry_of(&trk[t % NTRK], &src, &k);
    return list_cat(entry_cat(src, k));
}
static uint32_t list_mode(void) { return trk_list(song.sel); }
static void list_forget(void) { memset(list_trk, 0, sizeof list_trk); }   /* every track: the last LIST picked */
static void list_set(uint32_t m)                            /* the selected track's LIST (the others keep theirs) */
{
    uint32_t t;
    for (t = 0; t < NTRK; t++)
        if (!list_trk[t])
            list_trk[t] = (uint8_t)(trk_list(t) + 1u);
    list_trk[song.sel % NTRK] = (uint8_t)(m + 1u);
    favorites.filter = m == LM_FAV;
    list_recent = m == LM_RECENT;
    list_all_on = m == LM_ALL;
    list_lcat = (uint8_t)(m >= LM_CAT && m < LM_N ? CAT_ORDER[m - LM_CAT] : 0u);
    brw.on = 0;
}
static int list_keep(uint32_t m, uint32_t src, uint32_t k)
{
    return m == LM_ALL ? 1 : m == LM_FAV ? favorite_has(src, k) :
           m >= LM_CAT && m < LM_N ? entry_cat(src, k) == CAT_ORDER[m - LM_CAT] : 0;
}

/* one pass over the list LIST keeps: *total its length; the place of entry (ws, wk) (total: not in it); entry n in
 * *as, *ak (USER_GENERAL, UP_SLOTS past the end). The segments: 2 per engine in ENGINE_ORDER (factory, native), then
 * the user presets */
#define LSEG_USER (2u * NENG_SHOWN)
static uint32_t lseg_src(uint32_t seg){return seg&1u?USER_GENERAL:eng_vis(seg/2u);}
static uint32_t lseg_len(uint32_t seg){return seg&1u?UP_SLOTS:ENGINES[eng_vis(seg/2u)]->npresets;}
static uint32_t list_scan(uint32_t m, uint32_t ws, uint32_t wk, uint32_t n, uint32_t *as, uint32_t *ak,
                          uint32_t *total)
{
    uint32_t seg, src, k, i, c = 0, pos = 0xFFFFFFFFu;
    *as = USER_GENERAL;
    *ak = UP_SLOTS;
    if (m == LM_LIB) {                                      /* fork: the LIBRARY, in its order */
        for (i = 0; i < LIB_N; i++) {
            src = LIBRARY[i][0];
            k = LIBRARY[i][1];
            if (!entry_ok(src, k))
                continue;
            if (src == ws && k == wk && pos == 0xFFFFFFFFu)
                pos = c;
            if (c == n)
                *as = src, *ak = k;
            c++;
        }
    } else if (m == LM_RECENT) {
        for (i = 0; i < recent_n; i++) {
            src = recent[i] >> 16;
            k = recent[i] & 0xFFFFu;
            if (!entry_ok(src, k))
                continue;
            if (src == ws && k == wk)
                pos = c;
            if (c == n)
                *as = src, *ak = k;
            c++;
        }
    } else {
        for (seg = 0; seg < LSEG_USER; seg++) {
            uint32_t len = lseg_len(seg), slot = seg & 1u, init;
            src = lseg_src(seg);
            init = slot || !len ? 0u : preset_init(src);   /* (an engine's INIT first: FM6's comes after F24) */
            for (i = 0; i < len; i++) {
                k = !i ? init : i <= init ? i - 1u : i;   /* fork: INIT, then the rest in order (FM6: F1.., GR!MM's last) */
                if (slot && (!up_used(k) || up_engine(k)!=eng_vis(seg/2u)))
                    continue;
                if (!list_keep(m, src, k))
                    continue;
                if (src == ws && k == wk)
                    pos = c;
                if (c == n)
                    *as = src, *ak = k;
                c++;
            }
        }
    }
    *total = c;
    return pos == 0xFFFFFFFFu ? c : pos;
}
static uint32_t list_cur(uint32_t *total)                   /* the loaded sound's place (total: not in the list) */
{
    uint32_t s, k, as, ak;
    cur_entry(&s, &k);
    return list_scan(list_mode(), s, k, 0xFFFFFFFFu, &as, &ak, total);
}
/* the whole list (ALL), whatever LIST shows: the loaded sound's place, entry n */
static uint32_t preset_all_pos(uint32_t *total)
{
    uint32_t s, k, as, ak;
    cur_entry(&s, &k);
    return list_scan(LM_ALL, s, k, 0xFFFFFFFFu, &as, &ak, total);
}
static uint32_t preset_all_at(uint32_t n, uint32_t *k)
{
    uint32_t total, src;
    list_scan(LM_ALL, 0xFFFFFFFFu, 0, n, &src, k, &total);
    return src;
}
static int browse_pending(void) { return brw.on && brw.trk == song.sel && brw.mode == list_mode(); }
static void recent_loaded(void)                            /* after a browsing load: the sound joins RECENT */
{
    uint32_t src, k;
    if (list_mode() == LM_RECENT)                           /* (browsing RECENT does not reorder it under the knob) */
        return;
    cur_entry(&src, &k);
    recent_push(src, k);
}

/* the place the list shows: the pending one while browsing, else the loaded sound's */
static uint32_t preset_pos(uint32_t *total)
{
    uint32_t cur = list_cur(total);
    return browse_pending() && brw.n < *total ? brw.n : cur;
}
static uint32_t preset_at(uint32_t n, uint32_t *k)         /* list entry n: its src, *k */
{
    uint32_t total, src;
    list_scan(list_mode(), 0xFFFFFFFFu, 0, n, &src, k, &total);
    return src;
}
/* the entry the PRESETS page and HOME show as the sound: the pending one, else the loaded one */
static uint32_t browse_shown(uint32_t *k)
{
    uint32_t src;
    if (browse_pending())
        return preset_at(brw.n, k);
    cur_entry(&src, k);
    return src;
}
static void browse_commit(void)                             /* load the pending sound now */
{
    uint32_t total, n = brw.n, cur;
    if (!brw.on)
        return;
    brw.on = 0;
    if (brw.trk != song.sel || brw.mode != list_mode())
        return;
    cur = list_cur(&total);
    if (n < total && n != cur)
        preset_go(n);
    ui.force = 1;
}
/* fork: MIDI program change n (0..63) loads LIBRARY sound n into the track its channel plays (the K.O. II's or the
 * KeyStep's program buttons change sounds); others are ignored */
static void lib_pc_poll(void)
{
    uint32_t k;
    for (k = 0; k < NPART; k++) {
        uint32_t r = lib_pc_req[k], e, p;
        if (!r)
            continue;
        lib_pc_req[k] = 0;
        if (r - 1u >= LIB_N || k >= trk_n())
            continue;
        e = LIBRARY[r - 1u][0];
        p = LIBRARY[r - 1u][1];
        if (k == song.sel) {
            browse_commit();
            if (e != TSEL->eng_req)
                set_engine(e);
            apply_preset(p);
            recent_loaded();
            ui.force = 1;
        } else {
            engine_load_of(&trk[k], e, p);
        }
    }
}
/* fork: SELECT on HOME (HOME SELECT: SOUND): the LIBRARY on the selected track, one sound a detent, from the one it
 * plays (or the first); the name shows at once (ui_libeccio.c), the sound loads when the knob rests (LIB_REST_MS), so a
 * quick turn passes sounds by without loading each */
#define LIB_REST_MS 90u
static struct { uint8_t on, part; uint16_t pos; uint32_t ms; } lib_home;
static uint32_t lib_index_of(const track_t *t)            /* t's sound's place in the LIBRARY, LIB_N: not in it */
{
    uint32_t i;
    for (i = 0; i < LIB_N; i++)
        if (LIBRARY[i][0] == t->eng_req && LIBRARY[i][1] == t->preset && !t->user)
            return i;
    return LIB_N;
}
static void lib_home_turn(int32_t s)
{
    uint32_t from;
    if (!s)
        return;
    if (lib_home.on && lib_home.part == song.sel)
        from = lib_home.pos;
    else {
        from = lib_index_of(TSEL);
        if (from == LIB_N)
            from = s > 0 ? LIB_N - 1u : 0u;             /* (not in it: the first turn lands on its first or last) */
    }
    lib_home.pos = (uint16_t)(((int32_t)from + (s > 0 ? 1 : -1) + (int32_t)LIB_N) % (int32_t)LIB_N);
    lib_home.part = (uint8_t)song.sel;
    lib_home.on = 1;
    lib_home.ms = fm1_ms;
    ui.force = 1;
}
static int lib_home_pending(uint32_t *src, uint32_t *k)  /* a sound shown, not loaded yet (on the selected track) */
{
    if (!lib_home.on || lib_home.part != song.sel)
        return 0;
    *src = LIBRARY[lib_home.pos][0];
    *k = LIBRARY[lib_home.pos][1];
    return 1;
}
static void lib_home_poll(void)
{
    if (lib_home.on && fm1_ms - lib_home.ms >= LIB_REST_MS) {
        lib_pc_req[lib_home.part % NTRK] = (uint8_t)(lib_home.pos + 1u);
        lib_home.on = 0;
        lib_pc_poll();
    }
}
#define BROWSE_REST_MS 120u
static void browse_poll(void)
{
    lib_home_poll();
    lib_pc_poll();
    if (brw.on && fm1_ms - brw.t >= BROWSE_REST_MS)
        browse_commit();
}

/* a turn of the knob role by s detents: the list moves by its acceleration (list_accel), wrapping at its ends on a
 * slow single detent as before; a slow detent loads at once, a fast turn waits for the knob to rest */
static int32_t list_accel(uint32_t role, int32_t s, uint32_t total, uint32_t *fast);
static void browse_turn(uint32_t role, int32_t s)
{
    uint32_t total, loaded, cur, n, fast, m = list_mode();
    int32_t d;
    if (brw.on && !browse_pending())
        brw.on = 0;
    loaded = list_cur(&total);
    if (!total) {
        ui_message(m == LM_FAV ? "NO FAVORITES" : m == LM_RECENT ? "NO RECENT SOUNDS" : "NO SOUNDS IN LIST");
        return;
    }
    d = list_accel(role, s, total, &fast);
    brw.x = (uint8_t)clamp((d < 0 ? -d : d) / (s < 0 ? -s : s), 1, 99);
    cur = brw.on && brw.n < total ? brw.n : loaded;
    if (cur >= total)                                       /* the sound is not in the list: its first or last */
        n = d > 0 ? 0u : total - 1u;
    else if (!fast && (d == 1 || d == -1))
        n = (cur + (d > 0 ? 1u : total - 1u)) % total;
    else
        n = (uint32_t)clamp((int32_t)cur + d, 0, (int32_t)total - 1);
    if (fast) {
        brw.on = 1;
        brw.trk = song.sel;
        brw.mode = (uint8_t)m;
        brw.n = (uint16_t)n;
        brw.t = fm1_ms;
        return;
    }
    brw.on = 0;
    if (n != loaded)
        preset_go(n);
}
