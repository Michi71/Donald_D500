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
| **C** | Copied or derived from a Roland ROM, EPROM or firmware disassembly | **No** |
| **D** | Calibrated against captures of Roland's D-50 software plug-in | **No** |
| **E** | Public documentation: the published D-50 Owner's Manual, used for structure and parameter *behaviour*, never for data tables | Yes, as a functional description only |

## Origin of the engine

Donald D500 is a new engine, not a port. It keeps the LA *signal flow*
(class E). Every control law, envelope, modulation range and effect tuning
was written for it (class A).

An earlier engine by the same author was reviewed before the work began.
Most of its laws do not meet classes A, B or E, so they were not taken over.
Only its generic, self-written building blocks were cleared for reuse:
runtime-generated sine and exponential functions, the biquad, the delay-line
primitives, and the state-machine shape of envelopes and LFOs, without their
timing or level values.

munt (LGPL-2.1-or-later) was considered and not used. Donald D500 has its own
PolyBLEP oscillators and ZDF filters, so it needs no munt attribution.

### Structure topology (class E)

The 7 structures (S/P combinations, ring or mix) are described in the
published Owner's Manual (Advanced Course, p. 22). Donald D500 implements them
from that description in `engine/include/la/structure.h`.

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
- the output of any ROM extraction tool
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
