#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""make_song.py -- "Attack and Afterglow", the demo song of the website, all Donald D500.

Every track is a factory preset, played through the real processor by
dd500_play as in make_short.py. This script sets the levels and the panorama,
sums the tracks, brings the sum to the loudness target and limits it; there is
no other instrument and no other effect.

  python3 tools/demo/make_song.py clips/song

writes OUT/mix.wav and OUT/notes.json, the notes and the parts for the
picture on the website (the tracks stay in OUT/work). Needs Builds/dd500_play,
numpy and ffmpeg. Built locally only: `clips/` is ignored by git.
"""
from __future__ import annotations

import json
import random
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

import dd500_demo_midi as demo
from make_short import PLAY, RATE, active_rms, db, loudness, read_wav

BPM = 104.0
B = 60.0 / BPM            # seconds per beat (the MIDI files are written in seconds)
BAR = 4 * B
START = 0.5               # seconds before the first bar
RING = 9.0                # seconds kept after the last chord begins
LUFS = -15.0
LIMIT = -1.5              # dBFS ceiling of the limiter; the MP3 overshoots a little

# first bars of the parts; the last chorus is a tone higher
INTRO, PULSE, THEME, CHORUS, BRIDGE, HIGH, OUTRO, FINAL = 0, 8, 16, 32, 40, 48, 64, 70
PARTS = [(INTRO, "intro"), (PULSE, "pulse"), (THEME, "theme"), (CHORUS, "chorus"),
         (BRIDGE, "bridge"), (HIGH, "high"), (OUTRO, "outro")]

# (bass, voicing)
DM, BB, F, C = (38, [57, 60, 64, 65]), (34, [57, 58, 62, 65]), (41, [57, 60, 65, 67]), (36, [55, 60, 62, 64])
GM, A = (43, [58, 62, 65, 69]), (45, [57, 61, 64, 67])
FA, EB, AM, G = (45, [57, 60, 65, 69]), (39, [58, 62, 63, 67]), (45, [55, 60, 64, 67]), (43, [55, 59, 62, 67])


def up(chord: tuple, by: int = 2) -> tuple:
    return chord[0] + by, [n + by for n in chord[1]]


VERSE = [DM, BB, F, C, DM, BB, GM, A]
REFRAIN = [BB, C, DM, FA, BB, C, GM, A]
CHORDS = (VERSE + VERSE + VERSE + VERSE + REFRAIN + [EB, BB, GM, DM, EB, BB, AM, G]
          + [up(c) for c in REFRAIN + REFRAIN]
          + [up(c) for c in (DM, BB, F, C, DM, BB)] + [up(DM)])
assert len(CHORDS) == FINAL + 1

# (beat, length in beats, note) per bar
MELODY = [
    [(0, 1.5, 69), (1.5, .5, 74), (2, 2, 76)],
    [(0, 1, 77), (1, .5, 76), (1.5, 1, 74), (2.5, 1.5, 69)],
    [(0, 1.5, 72), (1.5, .5, 69), (2, 1.5, 67), (3.5, .5, 69)],
    [(0, 3, 67)],
    [(0, 1.5, 69), (1.5, .5, 74), (2, 1.5, 76), (3.5, .5, 79)],
    [(0, 1, 81), (1, .5, 79), (1.5, 1, 77), (2.5, 1.5, 74)],
    [(0, 1.5, 70), (1.5, .5, 74), (2, 1, 77), (3, 1, 76)],
    [(0, 2, 76), (2, 1.5, 73)],
]
HOOK = [
    [(0, 1.5, 77), (1.5, .5, 74), (2, 1, 77), (3, 1, 81)],
    [(0, 1.5, 79), (1.5, .5, 76), (2, 2, 72)],
    [(0, 1.5, 74), (1.5, .5, 77), (2, 1, 81), (3, .5, 84), (3.5, .5, 81)],
    [(0, 1.5, 81), (1.5, .5, 79), (2, 2, 77)],
    [(0, 1.5, 77), (1.5, .5, 74), (2, 1, 77), (3, 1, 82)],
    [(0, 1, 84), (1, 1, 79), (2, 1, 76), (3, 1, 79)],
    [(0, 1.5, 82), (1.5, .5, 81), (2, 1, 79), (3, 1, 74)],
    [(0, 2, 76), (2, 1.5, 73)],
]
BREATH = [
    [(0, 3, 79), (3, 1, 77)], [(0, 3.5, 74)], [(0, 1, 70), (1, 1, 74), (2, 2, 77)], [(0, 3, 76), (3, 1, 74)],
    [(0, 2, 79), (2, 2, 82)], [(0, 1, 81), (1, 1, 77), (2, 2, 74)], [(0, 2, 76), (2, 2, 72)], [(0, 2, 74), (2, 1.5, 71)],
]


def at(bar: int, beat: float = 0.0) -> float:
    return START + bar * BAR + beat * B


class Track(demo.Song):
    """A song that also remembers its notes, for the picture."""

    def __init__(self, seed: int) -> None:
        super().__init__()
        self.rng, self.played = random.Random(seed), []

    def play(self, bar: int, beat: float, beats: float, note: int, vel: float, loose: float = 0.0) -> None:
        t = at(bar, beat) + self.rng.uniform(0, loose)
        v = max(1, min(127, round(vel + self.rng.uniform(-4, 4))))
        self.note(t, beats * B, note, v)
        self.played.append((round(t, 3), round(beats * B, 3), note, v))

    def tune(self, first: int, phrases: list, vel: float, shift: int = 0) -> None:
        for k, phrase in enumerate(phrases):
            for beat, length, n in phrase:
                self.play(first + k, beat, length * 0.95, n + shift, vel)


# ------------------------------------------------------------- the tracks ---
def horizon(s: Track) -> None:                     # the pad of the quiet parts
    for bar in [*range(INTRO, THEME), *range(BRIDGE, HIGH), *range(OUTRO, FINAL)]:
        for n in CHORDS[bar][1][:3]:
            s.play(bar, 0, 3.95, n, 66)
    for n in CHORDS[FINAL][1]:
        s.play(FINAL, 0, 9, n, 66)


def bells(s: Track) -> None:                       # the theme, seen from far away
    for first, shift in ((INTRO, 0), (INTRO + 4, 12), (OUTRO, 2)):
        for k, n in enumerate((69, 74, 76, 77, 72, 69, 67)):
            s.play(first + k // 2, (k % 2) * 2, 1.9, n + shift, 78)
    s.play(OUTRO + 4, 0, 1.9, 71, 74)
    s.play(OUTRO + 4, 2, 1.9, 76, 72)
    s.play(OUTRO + 5, 0, 3.5, 78, 70)
    s.play(FINAL, 1, 7, 83, 66)


def pluck(s: Track) -> None:                       # the sixteenths
    for bar in [*range(PULSE, BRIDGE), *range(HIGH, OUTRO + 4)]:
        a, b, c, d = CHORDS[bar][1]
        line = (a, c, d, b + 12, d, c, a + 12, d, b, d, c + 12, a + 12, d, b + 12, c, d)
        grow = min(1.0, 0.55 + 0.45 * (bar - PULSE) / 8)
        fade = 1.0 if bar < OUTRO else 0.85 - 0.15 * (bar - OUTRO)
        for k, n in enumerate(line):
            s.play(bar, k * 0.25, 0.22, n, (92 if k % 4 == 0 else 72) * grow * fade, 0.004)


def bass(s: Track) -> None:
    for bar in range(PULSE + 4, THEME):
        s.play(bar, 0, 3.8, CHORDS[bar][0], 82)
    for bar in [*range(THEME, BRIDGE), *range(HIGH, OUTRO)]:
        root, full = CHORDS[bar][0], bar >= CHORUS
        steps = ((0, .7, 0), (.75, .6, 0), (1.5, .4, 12), (2, .45, 0), (2.5, .4, 7), (3, .4, 12), (3.5, .4, 7)) if full \
            else ((0, 1.2, 0), (1.5, .4, 0), (2.5, .9, 7), (3.5, .4, 12))
        for beat, length, step in steps:
            s.play(bar, beat, length, root + step, 104 if beat == 0 else 90)
    s.play(OUTRO, 0, 3.8, CHORDS[OUTRO][0], 92)


def keys(s: Track) -> None:                        # chords against the beat
    for bar in [*range(THEME, BRIDGE), *range(HIGH, OUTRO)]:
        for beat, length in ((0, 1.3), (1.5, .8), (2.75, 1.1)):
            for n in CHORDS[bar][1]:
                s.play(bar, beat, length, n, 76 if beat == 0 else 66, 0.008)


def strings(s: Track) -> None:
    for bar in [*range(THEME + 8, BRIDGE), *range(HIGH, OUTRO)]:
        for n in CHORDS[bar][1][1:]:
            s.play(bar, 0, 3.95, n, 78 if bar >= CHORUS else 62)
        if bar >= CHORUS:
            s.play(bar, 0, 3.95, CHORDS[bar][1][0] + 12, 74)


def brass(s: Track) -> None:
    for first in (CHORUS, HIGH, HIGH + 8):
        for bar in range(first, first + 8):
            for beat, length in ((0, .6), (1.5, .35)) if bar % 2 == 0 else ((2.5, .35), (3, .6)):
                for n in CHORDS[bar][1][1:]:
                    s.play(bar, beat, length, n + 12, 100)
    for n in CHORDS[OUTRO][1]:
        s.play(OUTRO, 0, 2.5, n, 98)


def flute(s: Track) -> None:                       # the theme
    s.tune(THEME, MELODY, 88)
    s.tune(THEME + 8, MELODY, 94)


def lead(s: Track) -> None:                        # the chorus
    s.tune(CHORUS, HOOK, 98)
    s.tune(HIGH, HOOK, 100, 2)
    s.tune(HIGH + 8, HOOK, 106, 2)


def breath(s: Track) -> None:
    s.tune(BRIDGE, BREATH, 88)


def harp(s: Track) -> None:
    for bar in range(BRIDGE, HIGH):
        root, v = CHORDS[bar][0] + 12, CHORDS[bar][1]
        for k, n in enumerate((root, v[0], v[1], v[2], v[3], v[1] + 12, v[3], v[2])):
            s.play(bar, k * 0.5, 0.45, n, 84 if k == 0 else 68, 0.01)


def choir(s: Track) -> None:
    for bar in [*range(BRIDGE + 4, HIGH), *range(HIGH + 8, OUTRO)]:
        for n in CHORDS[bar][1][1:]:
            s.play(bar, 0, 3.95, n, 74)


def kick_snare(s: Track) -> None:
    kick, snare = 48, 72
    for bar in [*range(THEME, BRIDGE), *range(HIGH, OUTRO)]:
        for beat in (0, 1.75, 2.5) if bar % 2 == 0 else (0, 2, 2.5):
            s.play(bar, beat, 0.2, kick, 112 if beat == 0 else 100)
        for beat in (1, 3):
            s.play(bar, beat, 0.2, snare, 104)
        if bar in (THEME + 7, CHORUS - 1, HIGH + 7, OUTRO - 1):
            for k, vel in enumerate((66, 80, 94)):
                s.play(bar, 3.25 + k * 0.25, 0.15, snare, vel)
    for k in range(8):                             # out of the bridge
        s.play(HIGH - 1, 2 + k * 0.25, 0.15, snare, 50 + 8 * k)
    s.play(OUTRO, 0, 0.3, kick, 114)


def hats(s: Track) -> None:
    closed, opened = 48, 72
    for bar in [*range(THEME - 4, BRIDGE), *range(HIGH, OUTRO)]:
        quiet = 0.6 if bar < THEME else 1.0
        for k in range(16):
            s.play(bar, k * 0.25, 0.12, closed, (92, 52, 78, 56)[k % 4] * quiet)
        if bar >= CHORUS:
            s.play(bar, 3.5, 0.4, opened, 78)
    for bar in (THEME, CHORUS, HIGH, HIGH + 8, OUTRO):
        s.play(bar, 0, 3, opened, 108)


def thunder(s: Track) -> None:
    for bar in (CHORUS, HIGH, HIGH + 8, OUTRO):
        for k in range(4):
            s.play(bar - 1, 3 + k * 0.25, 0.2, CHORDS[bar][0], 62 + 12 * k)
        s.play(bar, 0, 2, CHORDS[bar][0], 110)


# (track, preset, writer, level in dBFS, measured on the peak?, pan -1..1)
TRACKS = [
    ("horizon", "Glass Horizon", horizon, -25.0, False, 0.0),
    ("bells", "Tubular Space", bells, -25.0, False, 0.2),
    ("pluck", "Digital Pluck", pluck, -28.0, False, -0.3),
    ("bass", "Picked LA Bass", bass, -21.5, False, 0.0),
    ("keys", "Glass EP", keys, -26.5, False, 0.25),
    ("strings", "LA Strings", strings, -28.0, False, -0.1),
    ("brass", "Digital Brass 80s", brass, -25.5, False, 0.3),
    ("flute", "Flute Lead", flute, -21.5, False, 0.0),
    ("lead", "Square Lead", lead, -22.0, False, 0.0),
    ("breath", "Shakuhachi Breath", breath, -21.0, False, 0.0),
    ("harp", "Harp Glow", harp, -25.0, False, -0.3),
    ("choir", "Choir Aah", choir, -28.0, False, 0.0),
    ("kick_snare", "Kick / Snare", kick_snare, -8.0, True, 0.0),
    ("hats", "Hats / Cymbals", hats, -18.0, True, 0.15),
    ("thunder", "Timpani Thunder", thunder, -13.0, True, 0.0),
]


def render(row: tuple, work: Path, program: int) -> tuple[np.ndarray, list, str]:
    stem, preset, writer, level, by_peak, pan = row
    s = Track(program)
    s.marker(0.2, f"{preset} -- {stem}")
    s.cc(0.2, 1, 0)
    s.program(0.2, program)
    writer(s)
    demo.write_smf(s, work / f"{stem}.mid", f"Donald D500 song -- {stem}")
    wav = work / stem / "demo.wav"
    wav.unlink(missing_ok=True)                    # never mix an older render
    done = subprocess.run([str(PLAY), str(work / f"{stem}.mid"), str(work / stem)], capture_output=True, text=True)
    if not wav.exists():
        raise RuntimeError(f"{stem}: dd500_play wrote nothing:\n{done.stdout}{done.stderr}")
    x = read_wav(wav)
    have = db(float(np.abs(x).max())) if by_peak else active_rms(x)
    found = "; ".join(ln.strip() for ln in done.stdout.splitlines() if "<--" in ln)
    x = x * 10 ** ((level - have) / 20) * np.array([min(1.0, 1.0 - pan), min(1.0, 1.0 + pan)])
    return x, s.played, f"{stem:11s} {preset:20s} {have:6.1f} dB -> {level:6.1f} dB  {len(s.played):4d} notes  {found}"


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print("usage: make_song.py OUT_DIR", file=sys.stderr)
        return 2
    if not PLAY.exists():
        print(f"error: {PLAY} not built (cmake --build Builds --target dd500_play)", file=sys.stderr)
        return 1
    out = Path(argv[0])
    work = out / "work"
    work.mkdir(parents=True, exist_ok=True)
    programs = demo.program_numbers()
    length = int((at(FINAL) + RING) * RATE)
    mix, notes = np.zeros((length, 2)), []
    with ThreadPoolExecutor(4) as pool:
        for k, (x, played, line) in enumerate(pool.map(lambda r: render(r, work, programs[r[1]]), TRACKS)):
            print(line)
            x = x[:length]
            mix[:len(x)] += x
            notes += [(*n, k) for n in played]

    fade = int(4 * RATE)
    mix[-fade:] *= np.linspace(1.0, 0.0, fade)[:, None] ** 1.5
    for first, name in PARTS:
        last = min([b for b, _ in PARTS if b > first], default=FINAL)
        print(f"  {name:7s} from {at(first):6.1f} s  {active_rms(mix[int(at(first) * RATE):int(at(last) * RATE)]):6.1f} dB")
    mix.astype("<f4").tofile(work / "sum.f32")
    dry, wav = work / "sum.wav", out / "mix.wav"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(RATE), "-ac", "2",
                    "-i", str(work / "sum.f32"), "-c:a", "pcm_f32le", str(dry)], check=True)
    lufs, peak = loudness(dry)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(dry), "-af",
                    f"volume={LUFS - lufs:.2f}dB,alimiter=limit={10 ** (LIMIT / 20):.4f}:attack=3:release=80:level=false,"
                    f"aresample={RATE}", "-c:a", "pcm_s16le", str(wav)], check=True)
    (out / "notes.json").write_text(json.dumps({
        "length": round(length / RATE, 2),
        "parts": [[round(at(bar), 1), name] for bar, name in PARTS],
        "tracks": [[stem, preset] for stem, preset, *_ in TRACKS],
        "notes": sorted(notes)}))
    final, top = loudness(wav)
    print(f"sum {lufs:.1f} LUFS, peak {peak:.1f} dBFS -> {final:.1f} LUFS, {top:.1f} dBTP; {length / RATE:.1f} s, {len(notes)} notes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
