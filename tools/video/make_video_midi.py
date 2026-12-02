#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""make_video_midi.py -- the score of the feature video, from one timeline.

Writes three files next to OUT.mid:
  OUT.mid              notes, the mod wheel and program changes
  OUT.automation.txt   control moves and editor pages ("seconds id value";
                       the id "page" shows an editor page)
  OUT.cues.json        captions, the controls to mark, the end card

The phrases come from the demo walkthrough (tools/demo/dd500_demo_midi.py);
program numbers are the presets' fixed numbers.

  make_video_midi.py video/score.mid
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "demo"))
import dd500_demo_midi as demo  # noqa: E402

FPS = 30
PERFORMANCE, UPPER_TONE, UPPER_P1 = 0, 1, 2   # editor pages (UPPER_P1: its WG tab)
EFFECTS, EFFECTS_2 = 17, 18                   # FX 1 (chorus, EQ, DAC), FX 2 (reverb, delay)


class Score:
    def __init__(self) -> None:
        self.song = demo.Song()
        self.programs = demo.program_numbers()
        self.automation: list[tuple[float, str, float]] = []
        self.captions: list[dict] = []
        self.highlights: list[dict] = []

    def preset(self, t: float, name: str, page: int) -> None:
        self.song.marker(t, name)
        self.song.cc(t, 1, 0)
        self.song.program(t, self.programs[name])
        self.set(t, "page", page)

    def set(self, t: float, pid: str, value: float) -> None:
        self.automation.append((t, pid, value))

    def ramp(self, t0: float, t1: float, pid: str, v0: float, v1: float) -> None:
        steps = max(1, round((t1 - t0) * FPS))
        for k in range(steps + 1):
            self.set(t0 + (t1 - t0) * k / steps, pid, v0 + (v1 - v0) * k / steps)
        self.highlight(pid, t0 - 0.3, t1 + 0.6)

    def caption(self, t0: float, t1: float, title: str, text: str) -> None:
        self.captions.append({"start": t0 + 0.15, "end": t1 - 0.15, "title": title, "text": text})

    def highlight(self, pid: str, t0: float, t1: float) -> None:
        self.highlights.append({"id": pid, "start": t0, "end": t1})


def main(argv: list[str]) -> int:
    out = Path(argv[0] if argv else "score.mid")
    out.parent.mkdir(parents=True, exist_ok=True)
    s = Score()

    # 1. The idea: a sampled attack over a synthesized body (the editor flies in).
    t = 0.3
    s.preset(t, "Glass Horizon", UPPER_P1)
    demo.st_pad(s.song, t + 0.2, 10.4, {"prog": demo.P_OPEN, "vel": 84})
    s.caption(3.3, 10.6, "Linear Arithmetic synthesis",
              "A sampled attack over a synthesized body -- no ROMs, every table computed")
    s.highlight("u_p1_sample", 4.0, 7.0)

    # 2. Structures and the continuous ring mix, swept while the bells ring.
    t = 11.0
    s.preset(t, "Tubular Space", UPPER_TONE)
    demo.st_bells(s.song, t + 0.25, 10.0, {"line": [67, 72, 74, 79, 76, 72], "oct": -1})
    s.ramp(t + 2.0, t + 8.0, "u_ringMix", 15.0, 95.0)
    s.caption(t + 0.3, t + 10.0, "Seven structures, a continuous ring mix",
              "From a plain mix to metallic ring modulation, while it plays")

    # 3. The 80s DAC on a brass stab.
    t = 21.5
    s.preset(t, "Digital Brass 80s", EFFECTS)
    demo.st_stabs(s.song, t + 0.25, 9.5, {})
    s.ramp(t + 2.0, t + 7.5, "lofiBits", 16.0, 6.0)
    s.set(t + 9.4, "lofiBits", 12.0)
    s.caption(t + 0.3, t + 9.5, "The 80s DAC", "Bits and sample rate, from studio-clean to crunchy")

    # 4. The rotary speaker on the mod wheel.
    t = 31.5
    s.preset(t, "Rock Organ Rotary", EFFECTS)
    demo.st_organ(s.song, t + 0.25, 10.0, {"prog": demo.P_DARK})
    s.highlight("rotarySpeed", t + 3.0, t + 8.5)
    s.caption(t + 0.3, t + 10.0, "Rotary speaker", "The mod wheel spins horn and drum up -- each at its own pace")

    # 5. A real plucked bass.
    t = 42.0
    s.preset(t, "Fingered LA Bass", UPPER_P1)
    demo.st_bass(s.song, t + 0.25, 8.5, {})
    s.highlight("u_p1_sample", t + 1.0, t + 4.5)
    s.caption(t + 0.3, t + 8.5, "Real plucked basses", "Long one-shots from free, MIT-licensed SoundFonts")

    # 6. The delay: ping-pong echoes on a sparse mallet line.
    t = 51.0
    s.preset(t, "Wooden Rain", EFFECTS_2)
    demo.st_arp(s.song, t + 0.25, 9.0, {"prog": demo.P_JAZZ, "oct": 1, "rate": demo.BEAT})
    s.ramp(t + 2.0, t + 6.5, "delayFeedback", 0.25, 0.6)
    s.highlight("delayMix", t + 0.5, t + 2.0)
    s.caption(t + 0.3, t + 9.0, "Delay, synced or free", "Ping-pong echoes, a little darker every time")

    # 7. A big pad; the band settings.
    t = 60.5
    s.preset(t, "Dark Matter", PERFORMANCE)
    demo.st_pad(s.song, t + 0.25, 9.0, {"prog": demo.P_DARK, "vel": 76})
    s.highlight("transpose", t + 2.0, t + 7.5)
    s.highlight("tune", t + 2.0, t + 7.5)
    s.caption(t + 0.3, t + 8.8, "101 presets, ready for the band",
              "Transpose and Master Tune -- presets leave them alone")

    end = t + 9.5
    s.song.cc(end, 1, 0)
    s.song.marker(end, "end")
    demo.write_smf(s.song, out, "Donald D500 -- feature video")
    stem = out.with_suffix("")
    with open(f"{stem}.automation.txt", "w") as f:
        f.write("# seconds id value (written by tools/video/make_video_midi.py)\n")
        for sec, pid, value in sorted(s.automation, key=lambda a: a[0]):
            f.write(f"{sec:.4f} {pid} {value:.4f}\n")
    cues = {"fps": FPS, "length": end + 3.0, "end_card": end - 0.6,
            "captions": s.captions, "highlights": s.highlights}
    Path(f"{stem}.cues.json").write_text(json.dumps(cues, indent=1) + "\n")
    print(f"wrote {out}, {stem}.automation.txt, {stem}.cues.json: {end + 3.0:.1f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
