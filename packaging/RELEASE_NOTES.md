# Donald D500 0.2.0

A ROM-free LA (Linear Arithmetic) synthesizer: PCM attack transients plus
band-limited synth partials, the seven classic structures with a continuous
ring-modulation mix, Upper and Lower tones (Whole / Dual / Split), a TVF and
TVA per partial, 2x oversampling, and an output chain with an 80s-DAC stage,
chorus / ensemble / dimension / rotary, 4-band EQ and an FDN reverb.

## New in 0.2.0

- **99 factory samples** (was 47): a drum kit, plucked, struck and noise
  transients, and wind, brass, string, organ, synth and pad loops -- all MIT
  (MuseScore_General.sf2). New samples are appended, so automation in
  existing projects keeps its values.
- **98 factory presets** in 14 categories (was 66 in 11): new Atmos layers
  (attack on Upper, pad on Lower), Winds and Percussion splits, plus new
  mallets, plucks, keys, basses and textures. "Horn Section" is now called
  "Brass Choir".
- **Correct sample tuning:** the extractor now applies the SoundFont's
  coarse / fine tune. The Drawbar Organ no longer plays two octaves too high;
  the grand piano moves by 5 cents.
- **True-peak levelling:** every factory preset stays below -1 dBTP,
  inter-sample peaks included (checked against ffmpeg's EBU R128 meter).

## Notes

- Formats: VST3, AU (macOS), CLAP, Standalone.
- Your own WAV / AIFF / FLAC files go into ~/Music/Donald D500/Samples.
- The binaries are not code-signed yet: on macOS, allow them in System
  Settings > Privacy & Security after the first launch.
