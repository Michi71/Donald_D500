# Donald D500

A ROM-free LA (Linear Arithmetic) synthesizer as a VST3 / AU / Standalone
plugin, built with JUCE. It keeps the LA signal flow -- PCM attack +
synth waveform + ring modulation + built-in effects -- and replaces every
proprietary part with its own: free 24-bit samples, newly calculated curves,
aliasing-free oscillators and modern filters and effects.

Donald D500 is an independent project. It is not affiliated with or endorsed
by Roland Corporation. "D-50" is mentioned only to describe the inspiration.

## Status

Phase 2 (engine core): envelopes, LFOs, pitch envelope, partials, the 7
structures with a continuous ring mix, Upper/Lower tones with Whole / Dual /
Split, portamento, sustain pedal and up to 32 voices.

Phase 3 (oscillators + TVF): PolyBLEP saw and pulse with PWM, ZDF
state-variable lowpass with keyfollow, bias, velocity, envelope and LFO.

Phase 4 (oversampling): all voices -- oscillators, ring modulation, TVF and
TVA -- run at 2x; one 95-tap halfband FIR decimates the voice sum (aliases
of a high saw about 21 dB lower, 23.5 samples latency, reported to the
host). Switchable with the "Oversampling" parameter.

Phase 5 (samples): 99 factory attack transients (including a drum kit) and
loops from the
MIT-licensed MuseScore_General.sf2, cut by `tools/extract/sf2_extract.py`
(own SF2 parser, 24-bit WAV with root key and loop, manifest with license
per sample) and compiled into the plugin. P partials play them with
4-point interpolation and crossfaded loops. Own samples: put WAV / AIFF /
FLAC files into `~/Music/Donald D500/Samples` (root key from the file's
metadata or a note name at the end of the file name, e.g. `Bell_C5.wav`).

Phase 6 (effects): Lo-Fi "80s DAC" (sample-rate and bit reduction) ->
Chorus / Ensemble / Dimension -> 4-band parametric EQ -> 8-line FDN reverb
with damping and pre-delay; all own designs, 23 parameters, reverb tail
reported to the host.

Phase 7 (parameters + presets): 294 automatable parameters, defined once in
`plugin/Parameters.cpp` together with their mapping onto the engine --
patch (key mode, split, balance, bender, portamento, vibrato), per tone
(structure, ring mode/mix, balance, level, key shift, 3 LFOs, pitch
envelope) and per partial (source, sample, pitch, TVF with envelope / bias /
LFO, TVA with envelope / LFO), plus the effects. Times read in ms / s,
frequencies in Hz. Turning a knob changes held notes too (levels, TVF, pulse
width, modulation depths, ring mix, balances); envelope times apply per
note. Stolen voices fade over 3 ms. Presets are JSON (`.d500`, samples stored
by name; see `plugin/PresetManager.h`); the factory presets in
`assets/presets/` are the host's programs, user presets live in
`~/Music/Donald D500/Presets`, and the plugin state uses the same format.

Phase 8 (editor): own dark UI. An architecture strip shows the instrument
at a glance -- Upper and Lower, each with its Tone and P1 / P2 (synth or PCM,
on / off, + or x for mix or ring) -- and is the navigation. Pages: Performance
(keys, effects, output), Tone (structure picker with the seven circuit
diagrams, LFOs, pitch envelope) and Partial (source, pitch, TVF, TVA, each
envelope as a graph over a row of times and a row of levels), in three fixed
columns without scrolling at the default size. Controls that do nothing in
the current context (a waveform on a PCM partial, ring mix in Classic mode,
the filter when the TVF is off, ...) are dimmed. Upper is amber, Lower teal;
the on-screen keyboard folds away.

Phase 9 (factory bank): 98 presets in 14 categories (Keys, Bells, Pads,
Strings, Brass, Winds, Leads, Bass, Plucks, Organs, Textures, Atmos,
Percussion, Splits), written as recipes in `tools/presets/make_presets.py`;
no name matches a Roland factory patch. `dd500_render OUT_DIR --wav` plays
every preset through the real processor (chord, release, tail) and writes a
loudness report (RMS, sample and true peak) plus WAV previews;
`make_presets.py --levels report.json` levels the bank towards -18 dBFS RMS
under a -1.5 dBTP true-peak ceiling (`tools/presets/levels.json`). A test
keeps every preset levelled, below -1 dBTP and releasing; CI checks that the
JSON matches the generator.

## Build

Pamplejuce layout (as in ToneWerk): JUCE, the Pamplejuce cmake helpers and
clap-juce-extensions are git submodules.

```bash
git clone --recursive <repo-url>      # or: git submodule update --init --recursive
cmake -B Builds -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Builds
ctest --test-dir Builds --output-on-failure
```

Formats: VST3, AU (macOS), CLAP, Standalone -- in
`Builds/DonaldD500_artefacts/Release/`. `-DDD500_LTO=OFF` speeds up
development builds. `Builds/dd500_render OUT_DIR --wav` renders every
factory preset (loudness report + WAV previews).

CI (`.github/workflows/build.yml`) checks provenance, the sample extractor
and the preset generator, then builds and tests on macOS, Windows and Linux,
validates the VST3 with pluginval (strictness 10) and zips the binaries with
the licence files. A tag `v*` publishes a GitHub release.

## Layout

| Path | Content |
|---|---|
| `engine/` | LA engine, plain C++20, no JUCE dependency |
| `plugin/` | JUCE processor, parameters, presets, samples, editor |
| `tests/` | Catch2 tests (one `Tests` target via `pamplejuce_add_tests`) |
| `tools/` | provenance check, SoundFont extractor, preset generator, render tool |
| `assets/samples/` | free samples, one folder per source, each with `manifest.json` and its licence |
| `assets/presets/` | factory presets (generated by `tools/presets/make_presets.py`) |
| `packaging/` | credits and release notes shipped with the binaries |
| `JUCE/`, `cmake/`, `modules/` | submodules: JUCE, Pamplejuce helpers, clap-juce-extensions |
| `docs/PROVENANCE.md` | where every table and sample comes from |

## Provenance

No ROM data, firmware tables or captures of third-party software are
allowed in this repository. See [docs/PROVENANCE.md](docs/PROVENANCE.md);
`tools/check_provenance.sh` enforces this in CI.

## License

GNU Affero General Public License v3.0 or later -- see [LICENSE](LICENSE).
JUCE is used under its AGPLv3 option. The factory samples are MIT-licensed
(MuseScore_General.sf2); their notices are in
[THIRD_PARTY.md](THIRD_PARTY.md) and ship with every binary.
