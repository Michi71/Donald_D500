#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""dd500_demo_midi.py -- a five-minute tour of the Donald D500 factory bank.

Selects presets over program change and plays each a phrase that suits it,
chosen so that between them they show what LA synthesis does: a PCM attack
over a synthesized body, layered Upper / Lower tones, ring modulation, filter
envelopes, splits, the mod wheel on vibrato and on the rotary speaker, and
the drum kit. Every section starts with a marker "<preset> -- <why>".

Program numbers follow the plugin's own order (Init first, then category and
name -- PresetManager::factoryPresets), read from assets/presets/*.json.
Written at a fixed 120 BPM / 480 ppq (960 ticks per second), composed in
seconds.

  dd500_demo_midi.py OUT.mid
"""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

PPQ = 480
TPS = PPQ * 2          # ticks per second at 120 BPM
CH = 0                 # MIDI channel 1
BEAT = 0.5             # seconds per beat at 120 BPM
PRESETS = Path(__file__).resolve().parents[2] / "assets" / "presets"


def program_numbers() -> dict[str, int]:
    """Preset name -> program number, in the plugin's order."""
    items = []
    for f in PRESETS.glob("*.json"):
        j = json.loads(f.read_text())
        items.append((j["name"] != "Init", j.get("category", ""), j["name"]))
    items.sort()
    return {name: i for i, (_, _, name) in enumerate(items)}


# ---------------------------------------------------------------- harmony ----
QUAL = {"maj": (0, 4, 7), "min": (0, 3, 7), "maj7": (0, 4, 7, 11), "min7": (0, 3, 7, 10),
        "dom7": (0, 4, 7, 10), "sus4": (0, 5, 7), "add9": (0, 4, 7, 14), "5": (0, 7)}


def chord(root: int, qual: str, drop: bool = True) -> list[int]:
    ns = [root + i for i in QUAL[qual]]
    if drop and len(ns) > 2:
        ns = [ns[0] - 12] + ns[1:]
    return ns


P_CINE = [(57, "min"), (53, "maj"), (48, "maj"), (55, "maj")]        # Am F C G
P_OPEN = [(48, "maj7"), (57, "min7"), (53, "maj7"), (55, "add9")]    # Cmaj7 Am7 Fmaj7 G
P_JAZZ = [(50, "min7"), (55, "dom7"), (48, "maj7"), (57, "min7")]    # Dm7 G7 Cmaj7 Am7
P_DARK = [(52, "min"), (48, "maj7"), (55, "maj"), (50, "min")]       # Em Cmaj7 G Dm
A_MINOR = [57, 59, 60, 62, 64, 65, 67, 69, 71, 72, 74, 76]


# ------------------------------------------------------------------ events ---
class Song:
    def __init__(self) -> None:
        self.ev: list[tuple[int, int, int, bytes]] = []
        self.seq = 0

    def _add(self, t: float, prio: int, data: bytes) -> None:
        self.seq += 1
        self.ev.append((max(0, int(round(t * TPS))), prio, self.seq, data))

    def note(self, t: float, dur: float, n: int, vel: int = 90) -> None:
        if not 0 <= n <= 127:
            raise ValueError(f"note out of range: {n}")
        self._add(t, 2, bytes([0x90 | CH, n, max(1, min(127, vel))]))
        self._add(t + dur, 1, bytes([0x80 | CH, n, 64]))

    def cc(self, t: float, num: int, val: float) -> None:
        self._add(t, 0, bytes([0xB0 | CH, num, max(0, min(127, int(val)))]))

    def program(self, t: float, number: int) -> None:
        self._add(t, 0, bytes([0xC0 | CH, number]))

    def marker(self, t: float, text: str) -> None:
        b = text.encode("ascii", "replace")
        self._add(t, 0, b"\xff\x06" + vlq(len(b)) + b)

    def ramp(self, t0: float, t1: float, num: int, v0: float, v1: float, steps: int = 24) -> None:
        for k in range(steps + 1):
            f = k / steps
            self.cc(t0 + (t1 - t0) * f, num, v0 + (v1 - v0) * f)


def vlq(n: int) -> bytes:
    out = bytearray([n & 0x7F])
    n >>= 7
    while n:
        out.insert(0, (n & 0x7F) | 0x80)
        n >>= 7
    return bytes(out)


def write_smf(song: Song, path: Path, title: str) -> float:
    trk = bytearray()
    tb = title.encode("ascii", "replace")
    trk += b"\x00\xff\x03" + vlq(len(tb)) + tb
    trk += b"\x00\xff\x51\x03" + struct.pack(">I", 500000)[1:]   # 120 BPM
    trk += b"\x00\xff\x58\x04\x04\x02\x18\x08"                   # 4/4
    last = 0
    for tick, _prio, _seq, data in sorted(song.ev, key=lambda e: (e[0], e[1], e[2])):
        trk += vlq(tick - last) + data
        last = tick
    trk += vlq(0) + b"\xff\x2f\x00"
    path.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ) + b"MTrk" + struct.pack(">I", len(trk)) + bytes(trk))
    return last / TPS


# ------------------------------------------------------------------ styles ---
# A style gets (song, t0, length, options) and leaves the last ~1.2 s free of
# new attacks, so the release is heard before the next preset is selected.

def st_pad(s: Song, t0: float, L: float, o: dict) -> None:
    prog, vel = o.get("prog", P_CINE), o.get("vel", 80)
    step = (L - 1.2) / len(prog)
    for k, (r, q) in enumerate(prog):
        for n in chord(r + 12 * o.get("oct", 0), q):
            s.note(t0 + k * step, step * 0.96, n, vel)


def st_arp(s: Song, t0: float, L: float, o: dict) -> None:
    prog, vel, rate = o.get("prog", P_OPEN), o.get("vel", 85), o.get("rate", BEAT / 2)
    step = (L - 1.2) / len(prog)
    for k, (r, q) in enumerate(prog):
        notes = [n + 12 * o.get("oct", 0) for n in chord(r, q, drop=False)]
        pattern = notes + [notes[0] + 12] + notes[::-1][1:-1]
        t = t0 + k * step
        i = 0
        while t < t0 + (k + 1) * step - 0.05:
            s.note(t, rate * 0.9, pattern[i % len(pattern)], vel - 10 * (i % 2))
            t += rate
            i += 1


def st_bells(s: Song, t0: float, L: float, o: dict) -> None:
    line, vel = o.get("line", [72, 76, 79, 74, 72, 67]), o.get("vel", 90)
    step = (L - 2.5) / len(line)
    for k, n in enumerate(line):
        s.note(t0 + k * step, step * 0.9, n + 12 * o.get("oct", 0), vel)
    s.note(t0 + len(line) * step, 1.0, line[0] - 12 + 12 * o.get("oct", 0), vel - 10)


def st_stabs(s: Song, t0: float, L: float, o: dict) -> None:
    prog, vel = o.get("prog", P_JAZZ), o.get("vel", 105)
    rhythm = [0, 1.5, 3, 3.5]          # beats within a bar
    bar = 4 * BEAT
    bars = int((L - 1.2) // bar)
    for b in range(bars):
        r, q = prog[b % len(prog)]
        for beat in rhythm:
            for n in chord(r + 12, q):
                s.note(t0 + b * bar + beat * BEAT, 0.22 if beat != 3.5 else 0.45, n, vel)


def st_lead(s: Song, t0: float, L: float, o: dict) -> None:
    """A phrase, its answer, then a long held note that fills the section;
    the wheel swells on the held note, so the vibrato is heard."""
    motif = o.get("motif", [(0, 1.0), (2, 0.5), (4, 0.5), (7, 1.5), (5, 0.5), (4, 1.0), (2, 1.0)])
    answer = o.get("answer", [(4, 1.0), (5, 0.5), (7, 0.5), (9, 1.0), (7, 0.5), (5, 0.5), (4, 1.0), (2, 1.0)])
    base, vel, oct_ = o.get("base", 0), o.get("vel", 92), o.get("oct", 0)

    def pitch(degree: int) -> int:
        idx = base + degree
        return A_MINOR[idx % len(A_MINOR)] + 12 * (idx // len(A_MINOR) + oct_)

    t = t0
    for degree, beats in motif + answer:
        dur = beats * BEAT
        s.note(t, dur * (1.04 if o.get("legato") else 0.9), pitch(degree), vel)
        t += dur
    held_end = t0 + L - 1.2
    s.note(t, held_end - t, pitch(0), vel)
    if o.get("wheel"):
        s.ramp(t + 0.5, t + 0.5 + 0.5 * (held_end - t), 1, 0, 100, 16)
        s.ramp(held_end - 0.6, held_end, 1, 100, 0, 6)


def st_organ(s: Song, t0: float, L: float, o: dict) -> None:
    """Held chords; the wheel switches the rotary to fast and back."""
    st_pad(s, t0, L, {"prog": o.get("prog", P_OPEN), "vel": 95})
    s.cc(t0, 1, 0)
    s.cc(t0 + 0.35 * L, 1, 127)
    s.cc(t0 + 0.75 * L, 1, 0)


def st_bass(s: Song, t0: float, L: float, o: dict) -> None:
    roots, vel = o.get("roots", [45, 41, 36, 43]), o.get("vel", 100)
    groove = [0, 1, 1.5, 2.5, 3]       # beats
    bar = 4 * BEAT
    bars = int((L - 1.2) // bar)
    for b in range(bars):
        r = roots[b % len(roots)]
        for i, beat in enumerate(groove):
            n = r + (12 if i == 3 else 0)
            s.note(t0 + b * bar + beat * BEAT, 0.3, n, vel - 8 * (i % 2))


def st_split(s: Song, t0: float, L: float, o: dict) -> None:
    """Bass in the left hand under the split point, chords in the right."""
    prog = o.get("prog", P_CINE)
    split = o.get("split", 55)
    step = (L - 1.2) / len(prog)
    for k, (r, q) in enumerate(prog):
        t = t0 + k * step
        bass = r - 12
        while bass >= split:
            bass -= 12
        for beat in (0, 1.5, 2):
            s.note(t + beat * BEAT, 0.4, bass, 100)
        for n in chord(r + 12, q, drop=False):
            while n < split:
                n += 12
            s.note(t, step * 0.95, n, 78)


def st_drums(s: Song, t0: float, L: float, o: dict) -> None:
    """Split kits: the left half plays one sound, the right half the other."""
    low, high, vel = o.get("low", 48), o.get("high", 72), o.get("vel", 110)
    low_beats, high_beats = o.get("low_beats", [0, 1.5, 2]), o.get("high_beats", [1, 3])
    bar = 4 * BEAT
    bars = int((L - 0.6) // bar)
    for b in range(bars):
        for beat in low_beats:
            s.note(t0 + b * bar + beat * BEAT, 0.2, low, vel)
        for beat in high_beats:
            s.note(t0 + b * bar + beat * BEAT, 0.2, high, vel - 10)


STYLES = {"pad": st_pad, "arp": st_arp, "bells": st_bells, "stabs": st_stabs, "lead": st_lead,
          "organ": st_organ, "bass": st_bass, "split": st_split, "drums": st_drums}

# ----------------------------------------------------------------- setlist ---
# (preset, style, seconds, options, why)
SETLIST = [
    ("Glass Horizon", "pad", 14, {"prog": P_OPEN}, "the LA idea: a bell attack over a filtered pad"),
    ("LA Piano", "arp", 12, {"prog": P_CINE, "rate": BEAT, "vel": 90}, "a sampled hammer under a synth tine"),
    ("Ring Bells", "bells", 12, {}, "ring modulation of two sines"),
    ("Tubular Space", "bells", 12, {"line": [67, 72, 74, 79, 76, 72], "oct": -1}, "a bell sample ringing against a sine"),
    ("Warm Analog Pad", "pad", 12, {"prog": P_DARK}, "two detuned saws through a slow filter sweep"),
    ("Digital Brass 80s", "stabs", 11, {}, "filter envelope, pitch scoop and the 80s DAC"),
    ("Synth Brass Stab", "stabs", 10, {"prog": P_CINE}, "velocity opens the filter"),
    ("Glass Marimba", "arp", 11, {"oct": 1}, "a marimba sample with a sine above it"),
    ("Wooden Rain", "arp", 10, {"prog": P_JAZZ, "oct": 1}, "a staccato mallet texture"),
    ("Breath Pad", "pad", 12, {"prog": P_OPEN}, "Dual: a breathy attack layered over a pad"),
    ("Frozen Breath", "pad", 12, {"prog": P_CINE}, "breath noise, a thin pulse and voices"),
    ("Square Lead", "lead", 12, {"wheel": True, "legato": True}, "mono with portamento, vibrato on the wheel"),
    ("Flute Lead", "lead", 11, {"base": 2, "wheel": True}, "a flute chiff in front of a sine"),
    ("Blues Harp", "lead", 10, {"base": 0, "oct": -1, "wheel": True}, "a harmonica loop with delayed vibrato"),
    ("Drawbar Organ", "organ", 14, {}, "the rotary speaker: the wheel switches it to fast and back"),
    ("Rock Organ Rotary", "organ", 12, {"prog": P_DARK}, "the horn speeds up quickly, the drum takes longer"),
    ("Bass / Piano Split", "split", 12, {"split": 53}, "split keyboard: bass left, piano right"),
    ("Bass / Strings Split", "split", 12, {"split": 55, "prog": P_DARK}, "split keyboard: bass left, strings right"),
    ("Fingered LA Bass", "bass", 10, {}, "a bass pluck sample with a saw underneath"),
    ("Pulse Bass", "bass", 10, {"roots": [40, 43, 45, 38]}, "a filtered pulse with a sampled attack"),
    ("Kick / Snare", "drums", 9, {}, "the drum kit: kick left, snare right"),
    ("Latin Hands", "drums", 9, {"low_beats": [0, 0.75, 1.5, 2.5, 3.25], "high_beats": [0, 1, 2, 3]},
     "hand percussion left and right"),
    ("Choir + Marimba", "pad", 12, {"prog": P_JAZZ}, "Dual: mallets over voices"),
    ("Crystal Canopy", "pad", 12, {"prog": P_OPEN}, "ring-modulated bells over strings and voices"),
    ("Dark Matter", "pad", 14, {"prog": P_DARK, "vel": 70}, "a saw ring-modulated with a sine, slowly opening"),
    ("Clock Tower", "bells", 12, {"line": [64, 60, 62, 55, 55, 62, 64, 60]}, "two bell samples ring-modulated"),
]


def build(programs: dict[str, int]) -> Song:
    s = Song()
    t = 0.5
    for name, style, length, options, why in SETLIST:
        s.marker(t, f"{name} -- {why}")
        s.cc(t, 1, 0)            # wheel home
        s.program(t, programs[name])
        STYLES[style](s, t + 0.25, length - 0.25, options)
        t += length
    s.cc(t, 1, 0)
    s.marker(t, "end")
    return s


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print("usage: dd500_demo_midi.py OUT.mid", file=sys.stderr)
        return 2
    programs = program_numbers()
    missing = [name for name, *_ in SETLIST if name not in programs]
    if missing:
        print(f"error: presets not in the bank: {missing}", file=sys.stderr)
        return 1
    seconds = write_smf(build(programs), Path(argv[0]), "Donald D500 -- a tour of the factory bank")
    print(f"wrote {argv[0]}: {len(SETLIST)} presets, {seconds / 60:.1f} min")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
