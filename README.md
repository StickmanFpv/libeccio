# Libeccio

Custom firmware for the M-VAVE FM-1, built to play along with a Teenage Engineering K.O. II and a KeyStep Pro:
Melodee's interface as it is, with the sounds of GR!MM and Caravel (and a few of its own) added, and one MIDI channel
per sound.

Libeccio is a fork of [Melodee](https://github.com/keremimo/melodee) by Kerem Kilic (Ellic Studio), itself based on
[Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita / Hügelton Instruments. It is not affiliated with or
endorsed by them, by M-VAVE, Teenage Engineering or SOMA Laboratory. Everything Melodee does is still here; its
README is [docs/MELODEE_README.md](docs/MELODEE_README.md).

**Status: early and untested on hardware.** The sound engines and the UI are tested on a computer with Melodee's own
test suite; CPU load on the FM-1 is not measured yet. Keep a backup and the official V15 firmware before installing.

## What Libeccio adds

| Engine | Sound | From |
|---|---|---|
| **KEYS** | After the Volca Keys: three saws a note in the Volca's voicings (POLY, UNI, OCT, FIFTH, U.RING, P.RING), a resonant low-pass that sings at the top of PEAK, the envelope on one knob (EG: pluck, keys, organ, pad, swell), an LFO on one knob (left vibrato, right wobble); CUT, PEAK, EG, VOICE on the main knobs | new (original DSP) |
| **MOOG** | Minimoog-style: the transistor-ladder filter and its contour (FILTER: CUT EMPH CNTR DRIVE; CONTOUR: F.ATK F.DEC F.SUS KBD), and the oscillators on four knobs (OSC: WAVE, OSCS 1..3, DTUNE, OCTS: unison, sub, octaves, fifths, bass 16'/8', one-finger chords) | DSP from [FMini-1](https://github.com/ruppert/fmini-1) |
| **SEM** | Oberheim SEM-style: two oscillators into a state-variable filter whose STATE morphs LP → notch → HP | [Caravel](https://github.com/bonszaimusic/caravel) |
| **HADES** | Dark basses and subs: saw / pulse with two divider sub-octaves, a three-pole filter, BODY and DRIVE | Caravel |
| **VOICE** | Sung vowels, GR!MM's VOICE: VOWEL, SHIFT, BUZZ, BREATH on the main knobs, the vowel's glide (VOWL2, TALK), Q and RAND; GR!MM's choirs, monks and whispers with their slow movement | [GR!MM](https://github.com/GRiMMBIENT/grimm) (Felucca's formant oscillator) |
| **CHOIR** | Real singers, GR!MM's choirs: GREGORIAN (six men), NUNS (six women), CATHEDRAL (men and women an octave apart), each note sung by up to six recorded singers with their own drift, vibrato and sway; VOWEL, SPREAD, TONE, BREATH on the main knobs | [GR!MM](https://github.com/GRiMMBIENT/grimm) (its choir TYPEs; the singers' cycles from VocalSet, CC BY 4.0) |
| **ENSEMBLE** | A string machine with its own ensemble: registers 16' / 8' / 4', MORPH from STRINGS through CHOIR to DARK, a three-tap chorus ensemble; Caravel's 14 sounds | Caravel |
| **DRONE** | Four sine cells phase-modulating one another along a topology (PAIRS, CHAIN, RING), or, in the CELL topologies, a cell for each key you hold, so a chord grows the network; WIDTH, COUPLE, CHAR, DRIFT, TONE; Caravel's 16 sounds | Caravel |
| **VA** | GR!MM's saws: SAW, SQUARE (two detuned oscillators) or SUPERSAW (seven saws), a resonant low-pass; GR!MM's dark pads, drones, brass and strings with their slow movement | [GR!MM](https://github.com/GRiMMBIENT/grimm) (Felucca's ANALOG loop, its own SUPERSAW) |
| **WHEEL** | Melodee's retired tonewheel organ back (Felucca's, the organ GR!MM's WHEEL is): 16 drawbar registrations, percussion, click, drive, the rotary; with GR!MM's TOMB HUM, FUNERAL ORGAN and CHAPEL | Felucca, [GR!MM](https://github.com/GRiMMBIENT/grimm) |
| **NOISE** | Caravel's NOISE (Felucca's, made rougher): analog noise, dust, shift registers and metallic register tones through a resonant filter, DIRT folding and crushing it; Caravel's 12 drones and textures. Melodee's retired NOISE sounds play again | Caravel (MIT) |
| **PHASE** | Melodee's retired phase-distortion engine back (Felucca's CrispyZebra core, as GR!MM's PHASE is), with GR!MM's LAST LIGHT, CATHEDRAL KEYS, WRAITH and CANDLE | Felucca, [GR!MM](https://github.com/GRiMMBIENT/grimm) |
| **PULSAR** | Big driven drums after SOMA's Pulsar-23, a full kit on the keys (GM map, the first C is the kick): kick and deep kick, snare, second snare, rimshot, clap, closed / pedal / open hats, cymbals, six toms (and congas), cowbell and bells; DROP, a tunable snare, TONE (808 squares to ring-mod to lo-fi digital noise), per-voice grit, a glued bus, SUST for drones, SHAOS for per-hit chaos, SIZE from muffled to thunder; the four decays on the ENV page (kick, snare, metal, toms) | new (original DSP) |

They come first in the sound browser; Melodee's PROPHET, FM6, CZ-1, SID and DRUM follow. The four tracks start as MOOG,
SEM, HADES and PULSAR. FM6 also has GR!MM's four FM patches and its twelve FM sounds (FROZEN HALL .. SPIDER PLUCK)
after INIT VOICE; VOICE has GR!MM's sung voices, CHOIR its choirs, VA its saws, WHEEL its organs and PHASE its phase-distortion sounds: 37 of GR!MM's 44 factory sounds (not its seven PHYS ones).

**Interface: Melodee's own.** HOME, the knobs, the browser and the menus are Melodee's as they were (its README:
docs/MELODEE_README.md). Libeccio's own home screen and macros (below) are still in the code, off: a build with
`-DLIBECCIO_UI=1` brings them back.

**Library.** (Now with the choirs, ENSEMBLE, VA, DRONE, WHEEL and GR!MM's FM sounds.) In the sound browser's LIST (KNOB 1: ALL, favourites, RECENT, the categories) there is also LIBRARY: 64
curated sounds from every engine, eight of each kind (Choir, Bass, Keys, Pads, Leads, Plucks, Drums, FX). A MIDI program
change 0..63 on a track's channel loads that LIBRARY sound into it (the K.O. II's or the KeyStep's program buttons).

**Pattern shape.** On the PATTERN page, OCT+ held opens its sheet: Shift (KNOB 1 moves every note a step later or
earlier, the end wrapping round to the start), Trim start, Trim end and Add step.

**Libeccio's home screen (off: `LIBECCIO_UI=1`).** Four parts, four macros. The part you are playing on top: its number and colour, its sound, the
kind of sound and its engine, and EDIT or its MIDI channel. ALGORITHM picks the part (1..4); **SELECT turns the
Library**, the sound changing as the knob rests, no confirming. The four knobs are the **macros**, the same four on
every sound, each moving several things at once: **TONE** (the filter), **BITE** (resonance and drive), **SHAPE**
(short pluck .. long swell: the envelope, PULSAR's decays) and **SPACE** (the reverb send, a longer release). They
start at 0 (the sound as made) on every new sound, never change the sound itself, and glide. Under them the MIDI
channels in use, each lit as the KO II plays it. (MENU > HOME SELECT gives SELECT back to the tempo or anything else.)

**MASSIVE reverb.** A huge modulated reverb in the shared FX rack (FX > SHARED: pick Massive in a slot, then raise
each track's SEND). MIX, SIZE (about a second to about a minute, nearly endless at the top), MODE and TONE:
HALL, NAVE (a cathedral: stone, a long predelay, dark), SPACE (huge, wide), ECHO (sparse repeats smearing into a
cloud), CLOUD (a slow, endless bloom), DEEP (dark and wobbling, underwater), RISE (a shimmer: the tail climbs an octave
at a time, after the NTS-1's RISER) and DIVE (it sinks, after its SUBMARINE). Eight modulated delay lines at half
rate, 32 KB while it is on; one at a time. A new song starts with it (HALL) in the first slot and the four tracks
already sending to it.

**GRAIN.** GR!MM's granular cloud in the shared FX rack (pick Grain in a slot, raise the tracks' SEND): what you play
is recorded into a half-second ring and up to eight grains are read back from it, each at its own place and pan. MIX, SIZE
(a grain, 10 .. 390 ms), MODE and TONE: DUST (sparse, scattered), CLOUD (GR!MM's cloud), SWARM (dense, wide), UP and
DOWN (the cloud an octave up or down), BACK (grains backwards) and FREEZE (the ring holds what it has; the grains go on
from it). Put a MASSIVE after it for GR!MM's grain-into-SPACE.

**Level matching.** Every factory sound of every engine (Melodee's too) plays at one loudness: a gain per sound,
measured on the host (tools/measure_levels.py, tools/gen_level_trim.py: level_trim.h), at most 12 dB either way and
never into clipping. Switching sounds or channels no longer jumps in volume; the kits sit 2 dB above the synths.

**Knobs.** Melodee's own feel (its acceleration; MENU > KNOB ACCEL OFF: one step a detent). With `LIBECCIO_UI=1`
every knob instead crosses its whole range in about 24 detents. The engines glide between the steps either way.

**MIDI slots.** The selected track is the sound you are working on. Hold **SCL** and:

- tap a white key (1..16): this sound goes to that MIDI channel, at once (EDIT held undoes)
- hold a white key 0.5 s: that channel's sound comes back to work on it
- hold a white key 2 s: the channel is cleared

While SCL is held, the keys of the channels in use are lit and blink as MIDI plays them. Up to three channels (the
sound you are editing is the fourth track); channels without a slot play the sound you are editing. Projects keep
the channels. ROOT, SCALE and the chord keys stay on SCL's knobs.

## Install

In Chrome or Edge: **https://stickmanfpv.github.io/libeccio/**, the Melodee web installer carrying the latest build of
`main`. Melodee's editor and manual work with Libeccio too.

## Build

Every push to `main` builds the package and publishes it to the web installer. A push of a version tag (`v0.1.0`) builds, attests and releases the package with the shared FM-1 builder
([zvenson/fm1-build](https://github.com/zvenson/fm1-build)): download `libeccio-<version>.fwsc` from the release.
Locally: [BUILDING.md](BUILDING.md) (the JieLi toolchain and SDK). The host tests run without them:
`tests/run_tests.sh` after generating the headers.

## Licence

GPL-3.0-only, as Melodee and Felucca. Bundled fonts and ported DSP keep their own licences ([LICENSES/](LICENSES),
[LICENSING.md](LICENSING.md)). Credits: Melodee (Kerem Kilic), Felucca (Leo Kuroshita, Hügelton Instruments),
Caravel (bonszaimusic: SEM, HADES), FMini-1 (Guilherme Ruppert: the ladder filter and contour), GR!MM (VOICE), and everyone credited
in [docs/MELODEE_README.md](docs/MELODEE_README.md).
