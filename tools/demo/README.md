# Demo walkthrough

`DonaldD500-Demo.mid` is a five-minute tour of the factory bank: 26 presets,
each selected by program change and given a phrase that shows what it is
for -- a PCM attack over a synth body, Dual layers, ring modulation, filter
envelopes, splits, the mod wheel on vibrato and on the rotary speaker, the
drum kit. A marker at the start of every section reads
`<preset> -- <what to listen for>`, so a DAW shows the tour on its timeline.

Format 0, one channel (MIDI channel 1), 120 BPM. Load it into a track that
plays Donald D500 (the plugin follows program changes) or into the
standalone app.

## Regenerating

```bash
python3 tools/demo/dd500_demo_midi.py tools/demo/DonaldD500-Demo.mid
```

The setlist, the phrases (pad, arpeggio, bells, stabs, lead, organ, bass,
split, drums) and the options per section are in `dd500_demo_midi.py`.
Program numbers are read from `assets/presets` in the plugin's own order
(Init first, then category and name), so adding a preset can shift them;
CI regenerates the file and fails if it differs.

## Checking

```bash
cmake --build Builds --target dd500_play
./Builds/dd500_play tools/demo/DonaldD500-Demo.mid demo-render
```

`dd500_play` plays the file through the real processor at 48 kHz, applying
program changes between blocks the way a host does, and prints per section:
RMS, sample peak, 4x-oversampled true peak and the number of notes. It flags

- a program change that lands on a different preset than the marker names,
- a section that is silent although it has notes,
- clipped samples, or a true peak above -0.5 dBTP,
- notes that are never released, and a tail that is still above -70 dBFS
  four seconds after the end.

It writes `demo-render/demo.wav` (24 bit) and `demo-render/report.json` and
exits non-zero on any finding. CI runs it on Linux.

Leads and single bell lines measure a few dB below the pads: the bank is
levelled on a held chord, and a single note is quieter than four.
