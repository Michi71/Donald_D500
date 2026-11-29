# Donald D500 0.3.0

A ROM-free LA (Linear Arithmetic) synthesizer: PCM attack transients plus
band-limited synth partials, the seven classic structures with a continuous
ring-modulation mix, Upper and Lower tones (Whole / Dual / Split), a TVF and
TVA per partial, 2x oversampling, and an output chain with an 80s-DAC stage,
chorus / ensemble / dimension / rotary, 4-band EQ and an FDN reverb.

## New in 0.3.0

- **MIDI program change** selects a factory preset (order as in the preset
  menu: Init, then by category and name); the preset bar follows changes
  from MIDI and the host.
- **Demo walkthrough:** `tools/demo/DonaldD500-Demo.mid` is a five-minute
  tour of 26 presets with a marker per section -- load it into your DAW or a
  MIDI player in front of the plugin or the standalone app. `dd500_play`
  renders it and checks every section; CI runs it.
- **App and plugin icon.**
- **Wooden Rain** reworked into a dry, hollow knock; it no longer sounds
  like Glass Marimba.

## Notes

- Formats: VST3, AU (macOS), CLAP, Standalone.
- Your own WAV / AIFF / FLAC files go into ~/Music/Donald D500/Samples.
- The binaries are not code-signed yet: on macOS, allow them in System
  Settings > Privacy & Security after the first launch.
