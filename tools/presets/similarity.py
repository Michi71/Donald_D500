#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""Finds factory presets that sound nearly alike.

Reads the WAV previews `dd500_render OUT_DIR --wav` writes and compares
every pair on three views of the sound, built from a band spectrum in 40
log-spaced bands from 50 Hz to 16 kHz, in dB relative to its own peak:

  spec   the average spectrum while the phrase plays
  env    the level over time (4096-sample frames, hop 1024)
  evol   the spectrum at three moments: attack, body, release

The score is (spec + evol) / 2 + env / 2, each an RMS difference in dB;
lower is more alike. A pair scoring below the threshold is reported as a
near-duplicate and fails the run.

  similarity.py RENDER_DIR [--threshold 5.0] [--top 10]

Needs numpy (the WAVs are read with the standard library).
"""
from __future__ import annotations

import argparse
import itertools
import sys
import wave
from pathlib import Path

import numpy as np

EDGES = np.geomspace(50.0, 16000.0, 41)
FFT, HOP = 4096, 1024
MIN_SECONDS = 2.0   # the feature windows reach to 1.7 s


class RenderError(Exception):
    pass


def read_wav(path: Path) -> tuple[int, np.ndarray]:
    """Mono float samples of a 16/24/32-bit PCM WAV."""
    try:
        with wave.open(str(path), "rb") as w:
            sr, ch, width, n = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()
            raw = w.readframes(n)
    except (wave.Error, EOFError, OSError) as e:
        raise RenderError(f"{path.name}: not a PCM WAV ({e})") from e
    if width not in (2, 3, 4):
        raise RenderError(f"{path.name}: {8 * width}-bit samples are not supported")
    if width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        x = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        x = np.where(x >= 1 << 23, x - (1 << 24), x).astype(np.float64)
    else:
        x = np.frombuffer(raw, dtype={2: np.int16, 4: np.int32}[width]).astype(np.float64)
    return sr, x.reshape(-1, ch).mean(axis=1)


def rel_db(v: np.ndarray) -> np.ndarray:
    d = 10.0 * np.log10(v + 1e-12)
    return np.maximum(d - d.max(), -60.0)


def features(path: Path) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    sr, x = read_wav(path)
    if len(x) < MIN_SECONDS * sr:
        raise RenderError(f"{path.name}: {len(x) / sr:.2f} s, shorter than {MIN_SECONDS} s")
    x = x / (np.abs(x).max() + 1e-12)
    frames = np.lib.stride_tricks.sliding_window_view(x, FFT)[::HOP] * np.hanning(FFT)
    power = np.abs(np.fft.rfft(frames)) ** 2
    freqs = np.fft.rfftfreq(FFT, 1.0 / sr)
    bands = np.stack([power[:, (freqs >= lo) & (freqs < hi)].sum(1) for lo, hi in zip(EDGES[:-1], EDGES[1:])], 1)
    held = bands[int(0.05 * sr / HOP):int(1.5 * sr / HOP)].mean(0)
    env = rel_db(power.sum(1))
    moments = [min(len(bands) - 1, int(t * sr / HOP)) for t in (0.03, 0.6, 1.7)]
    evol = np.concatenate([rel_db(bands[i]) for i in moments])
    return rel_db(held), env, evol


def _rms(u: np.ndarray, v: np.ndarray) -> float:
    n = min(len(u), len(v))
    return float(np.sqrt(np.mean((u[:n] - v[:n]) ** 2)))


def score(a, b) -> tuple[float, float, float, float]:
    ds, de, dv = _rms(a[0], b[0]), _rms(a[1], b[1]), _rms(a[2], b[2])
    return (ds + dv) / 2 + de / 2, ds, de, dv


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("render_dir", type=Path)
    ap.add_argument("--threshold", type=float, default=5.0)
    ap.add_argument("--top", type=int, default=10)
    a = ap.parse_args(argv)

    try:
        feats = {p.stem: features(p) for p in sorted(a.render_dir.glob("*.wav"))}
    except RenderError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    feats.pop("Init", None)
    if len(feats) < 2:
        print(f"error: fewer than two WAVs in {a.render_dir}", file=sys.stderr)
        return 2
    rows = sorted((score(feats[x], feats[y]), x, y) for x, y in itertools.combinations(feats, 2))
    broken = [(x, y) for (s, *_), x, y in rows if not np.isfinite(s)]
    if broken:   # a NaN would never fall below the threshold
        print(f"error: no score for {broken[:3]}", file=sys.stderr)
        return 2
    print(f"{len(feats)} presets, {len(rows)} pairs; most alike (score = (spec + evol) / 2 + env / 2):")
    for (s, ds, de, dv), x, y in rows[:a.top]:
        flag = "   <-- near-duplicate" if s < a.threshold else ""
        print(f"  {s:5.1f}  spec {ds:4.1f}  env {de:4.1f}  evol {dv:4.1f}  {x} <-> {y}{flag}")
    dupes = [r for r in rows if r[0][0] < a.threshold]
    print(f"{len(dupes)} pair(s) below {a.threshold}")
    return 1 if dupes else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
