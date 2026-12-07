#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""make_short.py -- a 50-second synth-pop piece for a short video, all Donald D500.

Eight tracks, each a factory preset: two split drum kits, a bass, a string
pad, a plucked arpeggio, brass stabs, a lead and an orchestra hit. Every
track is written to its own MIDI file and played through the real processor
by dd500_play; this script then sets the levels and the panorama, sums the
stems, brings the sum to the loudness target and limits it. Nothing else is
added: no samples, no other instrument, no effect outside the plugin except
the limiter on the sum.

  python3 tools/demo/make_short.py clips/short

writes OUT/DonaldD500-Short.wav and .mp3 (the stems stay in OUT/work). Needs
Builds/dd500_play, numpy and ffmpeg. Built locally only: `clips/` is ignored
by git.
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

import numpy as np

import dd500_demo_midi as demo

ROOT = Path(__file__).resolve().parents[2]
PLAY = ROOT / "Builds" / "dd500_play"
RATE = 48000
BPM = 118.0
B = 60.0 / BPM            # seconds per beat (the MIDI files are written in seconds)
BAR = 4 * B
START = 0.5               # seconds before the first bar
BARS = 24
RING = 3.5                # seconds kept after the last bar starts ringing out
LUFS = -14.0
LIMIT = -1.0              # dBFS ceiling of the limiter

# bar numbers (0-based) of the parts
INTRO, VERSE, CHORUS, OUTRO, FINAL = 0, 4, 12, 20, 23

# chord per bar: (bass root, pad voicing)
AM = (33, [57, 60, 64])
F = (29, [57, 60, 65])
C = (36, [55, 60, 64])
G = (31, [55, 59, 62])
EM = (28, [55, 59, 64])
E = (28, [56, 59, 64])
CHORDS = ([AM, F, C, G]                                # intro
          + [AM, F, C, G] * 2                          # verse
          + [F, G, EM, AM, F, G, C, E]                 # chorus
          + [AM, F, G, AM])                            # outro
assert len(CHORDS) == BARS

# (beat, length in beats, note) per bar
LEAD_CHORUS = [
    [(0, 1.5, 69), (1.5, .5, 72), (2, 1, 77), (3, .5, 76), (3.5, .5, 74)],
    [(0, 1.5, 74), (1.5, .5, 71), (2, 2, 67)],
    [(0, 1.5, 67), (1.5, .5, 71), (2, 1, 76), (3, .5, 74), (3.5, .5, 71)],
    [(0, 3, 72), (3, .5, 69), (3.5, .5, 72)],
    [(0, 1.5, 77), (1.5, .5, 76), (2, 1, 72), (3, .5, 74), (3.5, .5, 76)],
    [(0, 1.5, 79), (1.5, .5, 74), (2, 2, 71)],
    [(0, 1, 76), (1, .5, 74), (1.5, .5, 72), (2, 1, 79), (3, 1, 76)],
    [(0, 3, 80), (3, .5, 76), (3.5, .5, 80)],
]
LEAD_OUTRO = [
    [(0, 2, 81), (2, 1, 76), (3, 1, 72)],
    [(0, 2, 77), (2, 2, 72)],
    [(0, 1, 74), (1, 1, 71), (2, 1, 74), (3, 1, 79)],
    [(0, 3, 81)],
]


def at(bar: int, beat: float = 0.0) -> float:
    return START + bar * BAR + beat * B


# ------------------------------------------------------------- the tracks ---
def kick_snare(s: demo.Song) -> None:
    kick, snare = 48, 72
    for bar in range(2, FINAL):
        for beat in range(4):
            s.note(at(bar, beat), 0.15, kick, 112 if beat == 0 else 104)
        if bar >= VERSE:
            for beat in (1, 3):
                s.note(at(bar, beat), 0.15, snare, 108)
        if bar in (VERSE - 1, CHORUS - 1, OUTRO - 1, FINAL - 1):       # a fill into the next part
            for k, vel in enumerate((70, 82, 96, 110)):
                s.note(at(bar, 3 + k * 0.25), 0.1, snare, vel)
    s.note(at(FINAL), 0.2, kick, 118)
    s.note(at(FINAL), 0.2, snare, 112)


def hats(s: demo.Song) -> None:
    closed, opened = 48, 72
    for bar in range(2, FINAL):
        chorus = CHORUS <= bar < OUTRO
        for k in range(16):
            beat = k * 0.25
            if chorus and k % 4 == 2:                                  # the off-beats open up
                s.note(at(bar, beat), 0.2, opened, 84)
            else:
                s.note(at(bar, beat), 0.08, closed, (96, 58, 80, 58)[k % 4])
    for bar in (CHORUS, OUTRO, FINAL):
        s.note(at(bar), 1.5, opened, 112)                              # a crash on the new part


def bass(s: demo.Song) -> None:
    for bar in range(VERSE, FINAL):
        root = CHORDS[bar][0]
        for k, up in enumerate((0, 0, 12, 0, 0, 12, 0, 12)):
            s.note(at(bar, k * 0.5), 0.4 * B, root + up, 108 if k % 2 == 0 else 96)
    s.note(at(FINAL), 3 * B, CHORDS[FINAL][0], 110)


def pad(s: demo.Song) -> None:
    for bar in range(BARS):
        length = 3 * B if bar == FINAL else BAR * 0.97
        for n in CHORDS[bar][1]:
            s.note(at(bar), length, n, 78)
        if CHORUS <= bar < OUTRO:
            s.note(at(bar), length, CHORDS[bar][1][0] + 12, 74)        # an octave on top


def arp(s: demo.Song) -> None:
    for bar in range(FINAL):
        lo, mid, hi = CHORDS[bar][1]
        pattern = (lo, hi, lo + 12, hi, mid + 12, hi, lo + 12, hi)
        for k in range(16):
            s.note(at(bar, k * 0.25), 0.2 * B, pattern[k % 8], 88 if k % 4 == 0 else 72)
    s.note(at(FINAL), 2 * B, CHORDS[FINAL][1][0] + 12, 90)


def brass(s: demo.Song) -> None:
    for bar in range(VERSE + 4, FINAL):
        beats = (0, 1.5) if CHORUS <= bar < OUTRO else (2.5, 3)
        for beat in beats:
            for n in CHORDS[bar][1]:
                s.note(at(bar, beat), 0.35 * B, n + 12, 104)
    for n in CHORDS[FINAL][1]:
        s.note(at(FINAL), 2.5 * B, n + 12, 108)


def lead(s: demo.Song) -> None:
    for first, phrases in ((CHORUS, LEAD_CHORUS), (OUTRO, LEAD_OUTRO)):
        for k, phrase in enumerate(phrases):
            for beat, length, n in phrase:
                s.note(at(first + k, beat), length * B * 0.95, n, 100)


def hit(s: demo.Song) -> None:
    for bar in (CHORUS, CHORUS + 4, OUTRO, FINAL):
        s.note(at(bar), 1.5 * B, CHORDS[bar][1][0], 115)


# (stem, preset, writer, level in dBFS, measured on the peak?, pan -1..1)
TRACKS = [
    ("kick_snare", "Kick / Snare", kick_snare, -7.0, True, 0.0),
    ("hats", "Hats / Cymbals", hats, -17.0, True, 0.15),
    ("bass", "Pulse Bass", bass, -21.0, False, 0.0),
    ("pad", "Synth Strings 80s", pad, -27.0, False, 0.0),
    ("arp", "Digital Pluck", arp, -27.0, False, -0.35),
    ("brass", "Digital Brass 80s", brass, -25.0, False, 0.3),
    ("lead", "Square Lead", lead, -21.0, False, 0.0),
    ("hit", "Orchestra Hit 80s", hit, -10.0, True, 0.0),
]


# ---------------------------------------------------------------- the mix ---
def read_wav(path: Path) -> np.ndarray:
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", str(path), "-f", "f32le", "-ac", "2",
                          "-ar", str(RATE), "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype="<f4").reshape(-1, 2).astype(np.float64)


def db(x: float) -> float:
    return 20 * np.log10(max(x, 1e-12))


def active_rms(x: np.ndarray) -> float:
    """RMS over the 50 ms frames that are not silent, in dBFS."""
    n = RATE // 20
    frames = x[: len(x) // n * n].reshape(-1, n * 2)
    rms = np.sqrt((frames ** 2).mean(axis=1))
    loud = rms[rms > 10 ** (-50 / 20)]
    return db(float(np.sqrt((loud ** 2).mean()))) if len(loud) else -120.0


def loudness(path: Path) -> tuple[float, float]:
    out = subprocess.run(["ffmpeg", "-nostats", "-i", str(path), "-af", "ebur128=peak=true", "-f", "null", "-"],
                         capture_output=True, text=True).stderr
    summary = out[out.rfind("Summary:"):]
    return (float(re.search(r"I:\s+(-?[\d.]+) LUFS", summary).group(1)),
            float(re.search(r"Peak:\s+(-?[\d.]+) dBFS", summary).group(1)))


def main(argv: list[str]) -> int:
    if not argv:
        print("usage: make_short.py OUT_DIR", file=sys.stderr)
        return 2
    out_dir = Path(argv[0])
    work = out_dir / "work"
    work.mkdir(parents=True, exist_ok=True)
    if not PLAY.exists():
        print(f"error: {PLAY} not built (cmake --build Builds --target dd500_play)", file=sys.stderr)
        return 1
    programs = demo.program_numbers()
    length = int((at(FINAL) + RING) * RATE)
    mix = np.zeros((length, 2))

    for stem, preset, writer, level, by_peak, pan in TRACKS:
        s = demo.Song()
        s.marker(0.2, f"{preset} -- {stem}")
        s.cc(0.2, 1, 0)
        s.program(0.2, programs[preset])
        writer(s)
        mid, render = work / f"{stem}.mid", work / stem
        demo.write_smf(s, mid, f"Donald D500 short -- {stem}")
        play = subprocess.run([str(PLAY), str(mid), str(render)], capture_output=True, text=True)
        wav = render / "demo.wav"
        if not wav.exists():
            print(f"error: {stem}: dd500_play wrote nothing:\n{play.stdout}{play.stderr}", file=sys.stderr)
            return 1
        notes = [ln.strip() for ln in play.stdout.splitlines() if "<--" in ln]
        x = read_wav(wav)[:length]
        x = np.vstack([x, np.zeros((length - len(x), 2))])
        have = db(float(np.abs(x).max())) if by_peak else active_rms(x)
        gain = 10 ** ((level - have) / 20)
        left, right = min(1.0, 1.0 - pan), min(1.0, 1.0 + pan)
        mix += x * gain * np.array([left, right])
        print(f"{stem:11s} {preset:20s} {have:6.1f} dB -> {level:6.1f} dB  pan {pan:+.2f}"
              + (f"   dd500_play: {'; '.join(notes)}" if notes else ""))

    fade = int(1.5 * RATE)
    mix[-fade:] *= np.linspace(1.0, 0.0, fade)[:, None]
    raw = work / "sum.f32"
    mix.astype("<f4").tofile(raw)
    source = ["-f", "f32le", "-ar", str(RATE), "-ac", "2", "-i", str(raw)]
    dry = work / "sum.wav"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *source, "-c:a", "pcm_f32le", str(dry)], check=True)
    lufs, peak = loudness(dry)
    gain = LUFS - lufs
    chain = (f"volume={gain:.2f}dB,alimiter=limit={10 ** (LIMIT / 20):.4f}:attack=3:release=60:level=false,"
             f"aresample={RATE}")
    wav, mp3 = out_dir / "DonaldD500-Short.wav", out_dir / "DonaldD500-Short.mp3"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(dry), "-af", chain, "-c:a", "pcm_s24le",
                    str(wav)], check=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(wav), "-c:a", "libmp3lame", "-b:a", "256k",
                    "-metadata", "title=Donald D500 - Short", "-metadata", "artist=Donald D500 factory presets",
                    str(mp3)], check=True)
    final_lufs, final_peak = loudness(wav)
    print(f"sum {lufs:.1f} LUFS, peak {peak:.1f} dBFS; gain {gain:+.1f} dB, limited at {LIMIT} dBFS")
    print(f"{wav}: {length / RATE:.1f} s, {final_lufs:.1f} LUFS, {final_peak:.1f} dBTP")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
