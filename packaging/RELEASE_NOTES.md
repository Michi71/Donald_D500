# Donald D500 0.5.0

A ROM-free LA (Linear Arithmetic) synthesizer: PCM attack transients plus
band-limited synth partials, the seven classic structures with a continuous
ring-modulation mix, Upper and Lower tones (Whole / Dual / Split), a TVF and
TVA per partial, 2x oversampling, and an output chain with an 80s-DAC stage,
chorus / ensemble / dimension / rotary, 4-band EQ and an FDN reverb.

## New in 0.5.0

- **Transpose and Tune** in the title bar, for playing in a band: Transpose
  shifts the keys by up to an octave (the split stays on the keys, held
  notes keep their pitch), Tune moves the whole instrument in cents. Both
  are yours: presets and program changes leave them alone, your host
  project keeps them.
- **Delay:** a stereo echo between EQ and reverb -- free time or synced to
  the host tempo (1/4 to 1/16, dotted, triplet), damped feedback,
  ping-pong. Wooden Rain and a reworked Starlit Layer use it.
- **Safety limiter** after Master (on by default): even the hardest playing
  stays below -1 dBFS; below that it changes nothing. The reported latency
  grows by 1.5 ms (72 samples at 48 kHz) and no longer changes.
- **Patch Level:** every preset now carries its own level; Master is yours
  and starts at 0 dB. Projects from earlier versions keep their Master
  value and sound the same.
- **Levelling by loudness:** the bank is levelled to -17 LUFS with a phrase
  that suits each preset (a chord, a line for basses and leads, a groove
  for the kits). Basses, leads and drums are no longer 4-8 dB quieter than
  the pads.
- **Fixed MIDI program numbers:** they stay what they are in this release
  for good (tools/presets/programs.json); new presets are added at the
  end. The numbers are the same as in 0.4.0.
- **Bank select:** CC 0 = 1 (or CC 32 = 1) plus program change loads your
  user presets, in file-name order.
- New checks: a similarity test against near-duplicate presets, and a test
  that the factory presets stay below -0.3 dBTP played as hard as they get.

## Notes

- Formats: VST3, AU (macOS), CLAP, Standalone.
- Your own WAV / AIFF / FLAC files go into ~/Music/Donald D500/Samples.
- The binaries are not code-signed yet: on macOS, allow them in System
  Settings > Privacy & Security after the first launch.
- Verify a download: `SHA256SUMS.txt` lists the zips,
  `SHA256SUMS-contents.txt` every file inside them, and
  `gh attestation verify <file> -R Michi71/Donald_D500` proves that a zip
  or an executable in it was built by this repository's CI from this tag.
