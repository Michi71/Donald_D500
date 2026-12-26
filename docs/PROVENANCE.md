# Provenance

Donald D500 ships with **no ROM data, no firmware-derived tables and no
measurements taken from third-party software**. This file records where every
table, constant and sample in this repository comes from. A file or value
that is not listed here does not belong in the repository.

## Classes

| Class | Meaning | Allowed in Donald D500? |
|---|---|---|
| **A** | Our own math: generated at build or run time from a formula written here | Yes |
| **B** | Taken from an open-source project under a compatible license | Yes, with attribution in `THIRD_PARTY.md` |
| **C** | Copied or derived from a Roland ROM, EPROM or firmware disassembly (D-50 IC25/IC29/IC30, D-05 BQ3) | **No** |
| **D** | Calibrated against captures of Roland's D-50 software plug-in | **No** |
| **E** | Public documentation: the published D-50 Owner's Manual, used for structure and parameter *behaviour*, never for data tables | Yes, as a functional description only |

## Audit of the PicoFaceD5 engine (`PicoVintageSynthCollection/instruments/PicoFaceD5/include/d5_engine`)

Audit date: 2026-11-29. The audit checked every `k*` table and every
`D5_*` macro, plus every comment that cites ROM addresses, firmware, the
plug-in or munt.

**Result:** apart from generic DSP building blocks, the engine's laws come
from class C or D. So Donald D500 is **not a code port**. It is a new engine
that keeps the LA *signal flow* (class E) and reuses only class-A building
blocks.

### Reusable (class A, written by the same author)

| Item | Source | Decision |
|---|---|---|
| `kSin` / `kExp2` LUTs, `fast_sin`, `fast_exp2`, `fast_exp_map` | `d5_fastmath.h` | Port. Generated at runtime |
| `Biquad` | `d5_effects.h:~48` | Port, or replace with `juce::dsp` / an own TPT filter |
| `ReverbLine`, `ReverbAllpass`, `ReverbComb` (generic delay primitives) | `d5_effects.h:388-441` | The primitives may be ported. Their tuning values (`kReverbTypes`) may not |
| `Env5` / `Lfo` / `PitchEnv` state-machine *shape* (segments, sustain, release) | `d5_env.h`, `d5_lfo.h` | Re-implement. Timing and level curves come from new class-A formulas |

### Structure topology (class E)

The 7 structures (S/P combinations, ring or mix) are described in the
published Owner's Manual (Advanced Course, p. 22). Donald D500 implements them
from that description in `engine/include/la/structure.h`.

### Must be replaced (class C: ROM / firmware)

| Table / constant | Location | Replacement in Donald D500 |
|---|---|---|
| `kEnvLaw[102]` (IC25 0x008C) | `d5_env.h:66` | Exponential time law `t = t_min * (t_max/t_min)^(x/100)` |
| `kTvaBiasCurve[13]` (IC25 0x0AB2) | `d5_env.h:136` | Own dB-per-octave bias slope |
| `D5_RAMP_CLOCK`, chip-level arithmetic | `d5_env.h:105ff` | Float envelope in seconds and dB |
| `kLfoRateInc[101]` (IC25 0x0213) | `d5_lfo.h:56` | Exponential rate map, 0.05–30 Hz |
| `kLfoFadeStep[13]` (IC25 0x1859) | `d5_lfo.h:70` | Linear or exponential fade-in in seconds |
| `kPEnvLevel[51]`, `kPEnvTicks[51]` (IC25 0x14D5 / 0x14A2) | `d5_lfo.h:220-230` | Own power curve, own time law |
| `kTickHz` (firmware timer) | `d5_lfo.h:46` | None: modulation runs per sample, with smoothing |
| `kDepthCurve[101]` (D-05 BQ3 firmware) | `d5_patch_map.h:53` | Own curve, documented in `engine/include/la/tables` |
| `kAmountCurve[101]` | `d5_patch_map.h:100` | Own curve |
| `kPModCurve[101]` (IC25 0x17F4) | `d5_patch_map.h:137` | Own cents curve |
| `kKeyfollow[17]` incl. s1/s2 stretch (IC25 0x01F1) | `d5_patch_map.h:183` | Own ratios. Stretch tunings re-derived as cents offsets we choose |
| `kBiasMag[15]` (0x08EC) | `d5_patch_map.h:339` | Own slope curve |
| `kPortaRate[101]` (IC25 0x18E3) | `d5_voice.h:99` | Exponential glide time, 0–5 s |
| `D5_COARSE_NEUTRAL`, 1/256-semitone pitch words | `d5_patch_map.h:244` | Float semitones |
| `kPcmPitchRefHz` (f/250 Hz rule, no root per sample) | `d5_pcm_voice.h:57` | Real root key per sample in `assets/samples/manifest.json` |
| TVF base cutoff, cutoff ceiling (`D5_CUTOFF_CEILING`, IC25 0x0809-0x08EB) | `d5_synth_voice.h:145ff, 449` | ZDF SVF with own Hz mapping |
| Pulse-width register law (IC25 0x07E6-0x0805) | `d5_synth_voice.h:272-305` | Own PW mapping (the duty-halving *behaviour* may be re-specified from scratch) |
| Tone balance curve (EPROM 0xB450), output-mode mixer rows (0xB4C5), reverb crossfade (0xB64C) | `d5_voice.h:534`, `d5_patch.h:332`, `d5_effects.h:660` | Equal-power crossfades |
| Voice allocation details (0xC330 queue, 0x2DA1, ...) | `d5_patch.h:74-80` | Standard voice stealing in JUCE |
| PCM sample data and region table (`d5_pcm_table.h`, generated from IC29/IC30 dumps) | build output | Free samples (see below) |

### Must be replaced (class D: calibrated on Roland's plug-in)

| Item | Location | Replacement |
|---|---|---|
| `D5_TVA_LFO_DB`, `D5_TVF_LFO_UNITS`, `D5_PW_LFO_SWING` | `d5_voice.h:59-79` | Own modulation ranges |
| AT lane scales 0.65 / 0.85, TVA AT attenuation | `d5_voice.h:152-154, 435-456` | Own ranges |
| `kChorusTypes[8]` (incl. "measured" types) | `d5_effects.h:163` | New ensemble / dimension chorus |
| `kReverbTypes[32]` decay anchors, `D5_REV_EARLY/TAIL`, gate threshold | `d5_effects.h:346-699` | New FDN reverb |
| Low/High EQ shelf order and freq/Q tables (`kLowEqFreq`, `kHighEqFreq`, `kHighEqQ`) | `d5_effects.h:43-98` | Parametric EQ with continuous controls |
| Output-mode gains, lower-tone 128-sample lag (`kLowerLag`) | `d5_patch.h:467-486, 600-608` | Own design (no lag by default) |
| Key modes "as the VST plays them" | `d5_patch_map.h:469-477` | Whole / Dual / Split from the Owner's Manual (class E) |
| Narrow-pulse level compensation `pw_gain_` | `d5_synth_voice.h:304, 458` | Own loudness compensation |

### Class B (munt, LGPL-2.1-or-later)

`d5_synth_voice.h` follows munt's LA32 wave-generator and TVF model
(`LA32FloatWaveGenerator.cpp`, `TVF.cpp`). munt models the MT-32 from the
same chip family, and its values partly come from the MT-32 control ROM.
**Decision:** do not port. Donald D500 uses its own PolyBLEP oscillators and
ZDF filters, so it needs no munt attribution.

## Donald D500's own laws (class A)

| Module | Content |
|---|---|
| `engine/include/la/curves.h` | Panel → seconds / Hz / cents / semitones / dB, velocity, time keyfollow, balance: closed-form formulas, no tables |
| `engine/include/la/envelope.h` | 5-time envelope, float, per-sample, rising linear / falling dB-linear |
| `engine/include/la/lfo.h` | LFO shapes, delay + fade, free / key sync; pitch envelope on the same envelope core |
| `engine/include/la/osc.h` | PolyBLEP saw / pulse (textbook method, Välimäki et al.) |
| `engine/include/la/filter.h` | ZDF / TPT state-variable filter (published by A. Simper, Cytomic) |
| `engine/include/la/resampler.h` | 2:1 halfband FIR decimator, taps computed at runtime (windowed sinc, Kaiser) |
| `engine/include/la/sample.h` | Sample bank (baked equal-power loop crossfade) and 4-point Hermite player |
| `engine/include/la/delay.h`, `chorus.h` | Delay line; chorus / ensemble / dimension, own tap and modulation design |
| `engine/include/la/eq.h` | Shelves and peaks from the published RBJ Audio EQ Cookbook formulas |
| `engine/include/la/reverb.h` | 8-line FDN, Hadamard matrix, own delay lengths, T60-derived gains |
| `engine/include/la/lofi.h` | Sample-and-hold rate reduction, bit reduction, one-pole output stage |
| `engine/include/la/partial.h`, `tone.h`, `voice.h`, `engine.h` | Signal flow, key modes (Whole / Dual / Split), voice allocation |

## Files never allowed in this repository

- `*.bin` ROM images, `*.syx` Roland factory banks
- anything from `PicoVintageSynthCollection/tools/d5_extract/out/`
- `ab_*_ref.wav` and other captures of Roland software
- comments that cite ROM or EPROM addresses as the source of a value

`tools/check_provenance.sh` enforces this in CI.

## Samples

Each shipped sample is listed in the `manifest.json` of its folder with:
source font, license, attribution, preset (bank/program/key), source sample
name, root note (pitch correction folded in), sample rate, frames, loop
points and the extraction settings. `tools/check_provenance.sh` fails if an
audio file is missing from its manifest or an entry lacks license or
attribution.

| Folder | Source | License | Status |
|---|---|---|---|
| `assets/samples/musescore_general/` | MuseScore_General.sf2 v0.2 (FluidR3 lineage) | MIT; piano, trumpet and synth bass 2 public domain; marching cymbals CC0 / MIT | 105 samples shipped (68 attacks incl. a drum kit, 37 loops), see `THIRD_PARTY.md` |

Sources checked and not used yet:

| Source | License | Why not (yet) |
|---|---|---|
| GeneralUser GS | own permissive license | the author states he cannot be sure of every sample's origin and flags this for commercial products |
| FluidR3_GM | MIT | its material is already contained in MuseScore General |
| VSCO-2 Community Edition | CC0 | candidate for orchestral loops |
| University of Iowa MIS | free use | candidate; terms to be confirmed |
