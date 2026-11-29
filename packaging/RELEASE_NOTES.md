# Donald D500 0.4.0

A ROM-free LA (Linear Arithmetic) synthesizer: PCM attack transients plus
band-limited synth partials, the seven classic structures with a continuous
ring-modulation mix, Upper and Lower tones (Whole / Dual / Split), a TVF and
TVA per partial, 2x oversampling, and an output chain with an 80s-DAC stage,
chorus / ensemble / dimension / rotary, 4-band EQ and an FDN reverb.

## New in 0.4.0

- **Real plucked basses:** six new factory samples -- fingered, picked,
  fretless, slap, pop and upright bass as long one-shots (1.6-2 s, cut at
  A1 / E1), so the whole pluck and decay of the string is heard instead of
  a 0.2 s snippet. 105 samples; new samples are appended, so existing
  projects keep their sample assignments.
- **101 factory presets:** Fingered LA Bass, Slap Synth Bass, Upright Bass
  and both bass splits use the new samples, with the synth partial only
  adding colour; new are Picked LA Bass, Fretless Glide and Pop Bass. MIDI
  program numbers after the Bass category move up by three.
- **Reproducible random LFOs:** a random LFO now starts over when the
  plugin is prepared, so a preset sounds the same whatever was played
  before it. Wind Chimes and Crystal Rain are re-levelled.

## Notes

- Formats: VST3, AU (macOS), CLAP, Standalone.
- Your own WAV / AIFF / FLAC files go into ~/Music/Donald D500/Samples.
- The binaries are not code-signed yet: on macOS, allow them in System
  Settings > Privacy & Security after the first launch.
