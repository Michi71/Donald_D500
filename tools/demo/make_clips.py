#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""make_clips.py -- short MP3 demos of the factory bank, rendered by the plugin.

One clip per preset (about 15 s): a phrase that suits it, from the demo
walkthrough (dd500_demo_midi.py) -- the split patches with a left and a right
hand, the drum kits with a groove on both halves, the Dual layers with chords.
Each clip is played through the real processor by dd500_play, brought to the
same loudness with one gain for the whole clip (no compression, the true peak
kept under -1.5 dBTP so the MP3 stays under -1) and faded out. Built locally only: write them to clips/ (git ignores
it). Needs Builds/dd500_play and ffmpeg with libmp3lame.

  python3 tools/demo/make_clips.py clips            # all clips
  python3 tools/demo/make_clips.py clips split      # only names containing "split"
"""
from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

import dd500_demo_midi as demo

ROOT = Path(__file__).resolve().parents[2]
PLAY = ROOT / "Builds" / "dd500_play"
LUFS = -16.0      # integrated loudness of every clip
PEAK = -1.5       # true peak the gain may not exceed, dBTP (MP3 adds up to ~0.5 dB)
LENGTH = 15.0     # seconds of music
RING = 3.0        # seconds kept after the music, then faded

# (file name, preset, style, options)
CLIPS = [
    ("01 Glass Horizon (LA layer)", "Glass Horizon", "pad", {"prog": demo.P_OPEN}),
    ("02 LA Piano", "LA Piano", "arp", {"prog": demo.P_CINE, "rate": demo.BEAT, "vel": 90}),
    ("03 Digital Brass 80s", "Digital Brass 80s", "stabs", {}),
    ("04 Tubular Space (ring)", "Tubular Space", "bells", {"line": [67, 72, 74, 79, 76, 72, 74, 67], "oct": -1}),
    ("05 Dark Matter", "Dark Matter", "pad", {"prog": demo.P_DARK, "vel": 72}),
    ("06 Square Lead", "Square Lead", "lead", {"wheel": True, "legato": True}),
    ("07 Rock Organ Rotary", "Rock Organ Rotary", "organ", {"prog": demo.P_DARK}),
    ("08 Fingered LA Bass", "Fingered LA Bass", "bass", {}),
    ("09 Picked LA Bass", "Picked LA Bass", "bass", {"roots": [40, 43, 45, 38]}),
    ("10 Wooden Rain (delay)", "Wooden Rain", "arp", {"prog": demo.P_JAZZ, "oct": 1, "rate": demo.BEAT}),
    ("11 Starlit Layer (delay)", "Starlit Layer", "pad", {"prog": demo.P_OPEN}),
    ("12 Split - Bass + Piano", "Bass / Piano Split", "split", {"split": 53}),
    ("13 Split - Bass + Strings", "Bass / Strings Split", "split", {"split": 55, "prog": demo.P_DARK}),
    ("14 Split - Cello + Violin", "Cello / Violin Split", "split", {"split": 57, "prog": demo.P_CINE}),
    ("15 Split kit - Kick + Snare", "Kick / Snare", "drums",
     {"low_beats": [0, 1.5, 2, 3.5], "high_beats": [1, 3]}),
    ("16 Split kit - Latin Hands", "Latin Hands", "drums",
     {"low_beats": [0, 0.75, 1.5, 2.5, 3.25], "high_beats": [0, 1, 2, 3]}),
    ("17 Split kit - Hats + Cymbals", "Hats / Cymbals", "drums",
     {"low_beats": [0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5], "high_beats": [0]}),
    ("18 Dual - Choir + Marimba", "Choir + Marimba", "pad", {"prog": demo.P_JAZZ}),
    ("19 Dual - Pad + Bell Layer", "Pad + Bell Layer", "pad", {"prog": demo.P_OPEN}),
]


def write_midi(path: Path, preset: str, style: str, options: dict, programs: dict[str, int]) -> float:
    """The clip's MIDI file; returns where the music ends (seconds)."""
    s = demo.Song()
    s.marker(0.2, f"{preset} -- clip")
    s.cc(0.2, 1, 0)
    s.program(0.2, programs[preset])
    start = 0.5
    demo.STYLES[style](s, start, LENGTH, options)
    end = start + LENGTH
    s.cc(end, 1, 0)
    s.marker(end, "end")
    demo.write_smf(s, path, f"Donald D500 -- {preset}")
    return end


def loudness(wav: Path) -> tuple[float, float]:
    """Integrated loudness (LUFS) and true peak (dBTP), from ffmpeg's EBU R128 meter."""
    out = subprocess.run(["ffmpeg", "-nostats", "-i", str(wav), "-af", "ebur128=peak=true", "-f", "null", "-"],
                         capture_output=True, text=True).stderr
    summary = out[out.rfind("Summary:"):]
    lufs = float(re.search(r"I:\s+(-?[\d.]+) LUFS", summary).group(1))
    peak = float(re.search(r"Peak:\s+(-?[\d.]+) dBFS", summary).group(1))
    return lufs, peak


def main(argv: list[str]) -> int:
    if not argv:
        print("usage: make_clips.py OUT_DIR [name filter]", file=sys.stderr)
        return 2
    out_dir = Path(argv[0])
    only = argv[1].lower() if len(argv) > 1 else ""
    out_dir.mkdir(parents=True, exist_ok=True)
    work = out_dir / "work"
    work.mkdir(exist_ok=True)
    if not PLAY.exists():
        print(f"error: {PLAY} not built (cmake --build Builds --target dd500_play)", file=sys.stderr)
        return 1
    programs = demo.program_numbers()

    made = 0
    for name, preset, style, options in CLIPS:
        if only and only not in name.lower():
            continue
        stem = re.sub(r"[^A-Za-z0-9+]+", "_", name).strip("_")
        mid, render = work / f"{stem}.mid", work / stem
        end = write_midi(mid, preset, style, options, programs)
        play = subprocess.run([str(PLAY), str(mid), str(render)], capture_output=True, text=True)
        if play.returncode != 0:
            print(f"error: {name}: dd500_play found problems:\n{play.stdout}", file=sys.stderr)
            return 1
        report = json.loads((render / "report.json").read_text())
        assert any(s["preset"] == preset for s in report["sections"]), f"{name}: preset not selected"

        # Cut to the music plus its ring-out, then one gain towards the
        # loudness target, held under the true-peak ceiling.
        cut = work / f"{stem}.wav"
        length = end + RING
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(render / "demo.wav"), "-t", f"{length:.2f}",
                        "-c:a", "pcm_s24le", str(cut)], check=True)
        lufs, peak = loudness(cut)
        gain = min(LUFS - lufs, PEAK - peak)
        mp3 = out_dir / f"Donald D500 - {name}.mp3"
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(cut), "-af",
                        f"volume={gain:.2f}dB,afade=t=in:d=0.02,afade=t=out:st={length - 1.5:.2f}:d=1.5",
                        "-c:a", "libmp3lame", "-b:a", "256k", "-metadata", f"title=Donald D500 - {name.split(' ', 1)[1]}",
                        "-metadata", "artist=Donald D500 factory presets", "-metadata", f"comment=Preset: {preset}",
                        str(mp3)], check=True)
        final_lufs, final_peak = loudness(mp3)
        print(f"{name:34s} {preset:22s} gain {gain:+5.1f} dB  ->  {final_lufs:6.1f} LUFS  {final_peak:5.1f} dBTP")
        made += 1
    print(f"{made} clips in {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
