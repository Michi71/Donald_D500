# Donald D500 0.8.0

A ROM-free LA (Linear Arithmetic) synthesizer: PCM attack transients plus
band-limited synth partials, the seven classic structures with a continuous
ring-modulation mix, Upper and Lower tones (Whole / Dual / Split), a TVF and
TVA per partial, 2x oversampling, and an output chain with an 80s-DAC stage,
chorus / ensemble / dimension / rotary, 4-band EQ and an FDN reverb.

## New in 0.8.0

- **Preset browser:** **PATCH** or a click on the LCD opens it in place of the
  faders; it replaces the nested menu. Search by name or category ("brass 80s"),
  pick a category, and play through the list: a click or the up / down keys load
  a sound at once, and the browser stays open.
- **Favorites:** the star in front of a preset keeps it under Favorites, in
  every project.
- **Undo and redo:** they step back and forth through what you did in the
  editor, up to 100 steps, loading a preset included. An edited sound is not
  lost any more when another preset goes over it.
- **A/B:** two versions of a sound to compare. B starts as a copy of A, and
  **COPY** puts the sound you hear into the other one. The project saves the
  sound you hear, not the other one and not the undo steps.
- **The joystick** sits in the panel instead of lying on it.
- **Saving a preset:** the display keeps its name when the window is closed and
  opened again, and a file that cannot be written gives a message.
- **Keyboard:** the plugin window now takes key presses, for the search field.
  While the cursor is in it, the space bar types a space instead of starting
  the host.
- The sound, the presets, the parameters and the program numbers are those of
  0.7.0.

## New in 0.7.0

- **Reverb Character** (FX 2): *Modern* is the reverb as it was. *Vintage*
  is closer to a reverb unit of the late 80s: the tail drifts slowly, six early
  reflections come before it, and the reverb is limited to 160 Hz - 9 kHz. Both
  are equally loud.
- **Warmth** (FX 1): a soft, slightly asymmetric saturation of all voices
  together. Quiet notes keep their level, loud playing is rounded off.
- **Factory presets:** 20 presets with a body in the middle (pianos, pads,
  strings, choirs, brass, leads) now use the vintage reverb, and 15 use Warmth
  (brass, analog pads, basses, leads, organs, the clavinet). Those 27 presets
  sound different from 0.6.6 and are levelled again; the other 74 are
  unchanged, and so are all program numbers.
- **Your projects and presets sound as before:** both controls are off unless
  you or a factory preset turn them on. A project keeps the sound it saved; only
  a program change to one of the 27 presets brings the new version.
- **Linux:** the zip contains `install.sh`, which copies the plugins to
  `~/.vst3` and `~/.clap` without root.
- **Website:** downloads, installation steps and answers to common questions
  are at https://d500.michi71.com.

## Changed in 0.6.6

- **The full name:** the front panel, the about box and the icon read
  "Donald D500" instead of "D500".
- Nothing else changed: the sound, the presets and the program numbers are those of 0.6.5.

## Changed in 0.6.5

- **macOS, signed and notarized:** the plugins and the standalone app are now
  signed with a Developer ID and notarized by Apple. macOS opens them without a
  warning, and nothing has to be allowed under System Settings > Privacy &
  Security any more.
- Nothing else changed: the sound, the presets and the program numbers are those of 0.6.4.

## Fixed in 0.6.4

- **macOS, "damaged" VST3:** macOS could refuse the downloaded VST3 as a
  damaged file. Its signature was made before the last file was added to the
  bundle, and so was not valid. All macOS bundles are now signed when they are
  complete, and every build checks the signatures. They are signed ad hoc, not
  notarized by Apple: macOS may still ask you to allow them once under System
  Settings > Privacy & Security.
- Nothing else changed: the sound, the presets and the program numbers are those of 0.6.3.

## Fixed in 0.6.3

- **macOS 10.15 Catalina:** the plugins are now built for macOS 10.15 and
  later. Until now they required macOS 11 Big Sur, and on Catalina they did
  not load reliably ([issue #1 of Donald SH1010](https://github.com/Michi71/Donald_SH1010/issues/1)).
- Nothing else changed: the sound, the presets and the program numbers are those of 0.6.2.

## Fixed in 0.6.2

- **GarageBand:** a preset can be chosen from the list of the LCD. The
  list used to come up late or only on a second click, and no click on a
  preset name did anything; only the arrows changed the preset. All menus
  (the preset list, the lists of the choices, the MIDI learn menu) now
  open inside the plugin window instead of in windows of their own. A menu
  no longer reaches beyond the plugin window; a long list scrolls.
- No changes to the sound, the presets or the program numbers.

## New in 0.6.1

- **About box:** a click on the **Donald D500** name shows the version, the
  licence and the credits.
- No changes to the sound, the presets or the program numbers.

## New in 0.6.0

- **A new editor:** a hardware front panel. A joystick balances the
  partials and the tones, the LCD shows the preset, **UPPER** / **LOWER**
  and **P 1** / **P 2** with the tabs **TONE**, **LFO**, **WG**, **TVF**,
  **TVA**, **FX 1**, **FX 2** and **PERFORM** choose what the bank of
  faders shows, the structure of the tone is a small signal map, and a
  meter in the top rail shows the output level. The panel scales with the
  window, and the session remembers the size.
- **MIDI learn:** right-click a fader, knob or lamp button, choose **MIDI
  learn** and move a controller. The assignments are kept with the host's
  session.
- **Its own fonts** (Roboto Condensed, Roboto Mono), compiled in, so the
  panel looks the same on macOS, Windows and Linux.
- No changes to the sound, the presets or the program numbers: projects
  and presets from 0.5 load and sound the same.

## New in 0.5.2

- **No standalone app in the Windows release for now.** A generic
  heuristic of Bitdefender's engine (Gen:Variant.Giant.Lazy), also used by
  ALYac, Arcabit, Emsisoft, eScan, GData and VIPRE, flagged the Windows
  standalone .exe of 0.5.0 and 0.5.1. Bitdefender has analysed it and
  confirmed it is a false positive; the VST3 and CLAP, built from the same
  code, were clean on every scanner. The standalone comes back once the
  detection is gone or the binaries are signed; until then, build it
  yourself with `-DDD500_STANDALONE=ON`. macOS and Linux keep it.
- **Code signing policy** in the README: the binaries are not signed yet;
  the signed build attestations show where every file comes from.
- No changes to the sound, the presets or the program numbers.

## New in 0.5.1

- **Verifiable downloads:** every release now carries `SHA256SUMS.txt` for
  the zips, `SHA256SUMS-contents.txt` for every file inside them, and a
  signed GitHub build attestation for each zip and each executable
  (Standalone, VST3, CLAP, AU). `gh attestation verify <file> -R
  Michi71/Donald_D500` proves that a download -- or an installed plugin --
  was built by this repository's CI from this tag.
- **Version info:** the binaries now carry a copyright and the project
  website (LegalCopyright in the Windows version resource, the copyright
  line on macOS).
- **Windows virus-scanner warning:** some scanners based on Bitdefender's
  engine flagged the 0.5.0 standalone .exe with a generic heuristic
  (Gen:Variant.Giant.Lazy). Bitdefender has analysed it and confirmed the
  file is clean; the detection is being removed from their signatures.
- No changes to the sound, the presets or the program numbers: projects
  and presets from 0.5.0 load and sound the same.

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

- Formats: VST3, AU (macOS), CLAP, Standalone (macOS and Linux; the
  Windows release has no standalone app for now, see the README).
- Your own WAV / AIFF / FLAC files go into ~/Music/Donald D500/Samples.
- The macOS binaries are signed with a Developer ID and notarized by Apple.
  The Windows binaries are not code-signed.
- Verify a download: `SHA256SUMS.txt` lists the zips,
  `SHA256SUMS-contents.txt` every file inside them, and
  `gh attestation verify <file> -R Michi71/Donald_D500` proves that a zip
  or an executable in it was built by this repository's CI from this tag.
- Code signing policy:
  https://github.com/Michi71/Donald_D500#code-signing-policy
