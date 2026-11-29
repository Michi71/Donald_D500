# Donald D500

A ROM-free LA (Linear Arithmetic) synthesizer as a VST3 / AU / Standalone
plugin, built with JUCE 8. It keeps the LA signal flow -- PCM attack +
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

## Build

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

JUCE 8.0.4 and Catch2 3.7.1 are downloaded by CMake (FetchContent).

## Layout

| Path | Content |
|---|---|
| `engine/` | LA engine, plain C++20, no JUCE dependency |
| `plugin/` | JUCE `AudioProcessor`, parameters, editor |
| `tests/` | Catch2 tests for the engine |
| `tools/` | `check_provenance.sh`, later the sample-extraction scripts |
| `assets/samples/` | free samples plus `manifest.json` (source, license, root, loop) |
| `docs/PROVENANCE.md` | where every table and sample comes from |

## Provenance

No ROM data, firmware tables or captures of third-party software are
allowed in this repository. See [docs/PROVENANCE.md](docs/PROVENANCE.md);
`tools/check_provenance.sh` enforces this in CI.

## License

AGPL-3.0-or-later (follows from JUCE's free license). A switch to a
commercial JUCE license is still open.
