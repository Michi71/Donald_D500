#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""Factory presets for Donald D500, written as recipes.

Every preset is a sparse parameter map (unset = default, see
plugin/Parameters.cpp). The helpers below speak in musical terms -- an
amplitude shape, a filter sweep, a sample partial -- and expand to the
panel values (0..100 / -50..+50) the plugin stores.

  make_presets.py OUT_DIR                     write the presets, levelled by
                                              tools/presets/levels.json
  make_presets.py OUT_DIR --levels REPORT     first re-level from a loudness
                                              report (dd500_render) and update
                                              levels.json
  make_presets.py --check-programs OLD        fail unless every program number
                                              of an earlier release is kept; OLD
                                              is its programs.json, or (releases
                                              before 0.5.0) its assets/presets
                                              folder, numbered by the old rule

Program numbers are fixed: tools/presets/programs.json lists the presets in
program order, a new preset is appended, and a preset that is in the list
may not disappear -- a song that selects it by program change would get a
different sound. A preset may be renamed: rename it in programs.json, too,
and record the old name in tools/presets/renames.json ({"old": "new"}), so
the release check knows the number still selects the same sound.

Panel reminders: time 0..100 = 0, 1 ms .. 20 s geometric (50 ~ 140 ms,
70 ~ 1 s, 80 ~ 2.8 s); cutoff 0..100 = 20 Hz .. 20 kHz (one octave per
10 steps, 60 ~ 1.3 kHz); env depth +-50 = +-8 octaves; pitch env +-50 =
+-24 semitones (power 1.5); LFO rate 70 ~ 4.4 Hz.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

LEVELS_FILE = Path(__file__).resolve().parent / "levels.json"
PROGRAMS_FILE = Path(__file__).resolve().parent / "programs.json"
RENAMES_FILE = Path(__file__).resolve().parent / "renames.json"
# Integrated loudness (BS.1770) of the phrase dd500_render plays for the
# preset -- a chord, a line of single notes or alternating hits -- so a
# pluck is judged by how loud it sounds, not by the RMS of its decay.
TARGET_LUFS = -17.0
PEAK_CEILING_DB = -1.5
LEVEL_MIN, LEVEL_MAX = -24.0, 24.0   # the Patch Level parameter's range

# ------------------------------------------------------------ helpers


def shape(a: float, d: float, s: float, r: float, peak: float = 100.0) -> dict:
    """A five-time envelope from attack / decay / sustain / release panel values.
    L2 and L3 sit on the way down so the decay curves like a natural one."""
    return {
        "T1": a, "L1": peak,
        "T2": d * 0.85, "L2": s + (peak - s) * 0.45,
        "T3": d, "L3": s + (peak - s) * 0.15,
        "T4": d, "Sus": s,
        "T5": r,
    }


PLUCK = dict(a=4, d=62, s=0, r=55)
PERC = dict(a=2, d=55, s=0, r=50)
PAD = dict(a=68, d=72, s=82, r=72)
SWELL = dict(a=74, d=70, s=90, r=74)
ORGAN = dict(a=10, d=40, s=100, r=36)
BRASS = dict(a=30, d=58, s=78, r=52)
LEAD = dict(a=12, d=55, s=85, r=48)


def tva(t: str, n: int, a, d, s, r, peak=100.0) -> dict:
    e = shape(a, d, s, r, peak)
    return {f"{t}_p{n}_tva{k}": v for k, v in e.items()}


def tvf(t: str, n: int, a, d, s, r, depth: float, end: float = 0.0) -> dict:
    e = shape(a, d, s, r)
    out = {f"{t}_p{n}_tvf{k}": v for k, v in e.items()}
    out[f"{t}_p{n}_tvfEnd"] = end
    out[f"{t}_p{n}_envDepth"] = depth
    return out


def synth(t: str, n: int, wave: str, *, amp: dict, cutoff=70.0, reso=10.0, filt: dict | None = None,
          depth=0.0, coarse=0, fine=0.0, level=100.0, pw=None, velo=25.0, tvf_on=True, **extra) -> dict:
    p = f"{t}_p{n}_"
    out = {p + "wave": wave, p + "cutoff": cutoff, p + "reso": reso, p + "tvfOn": tvf_on,
           p + "coarse": coarse, p + "fine": fine, p + "level": level, p + "velo": velo}
    if pw is not None:
        out[p + "pw"] = pw
    out |= tva(t, n, **amp)
    if filt is not None:
        out |= tvf(t, n, **filt, depth=depth)
    else:
        out[p + "envDepth"] = depth
    out |= {p + k: v for k, v in extra.items()}
    return out


def pcm(t: str, n: int, sample: str, *, amp: dict, coarse=0, fine=0.0, level=100.0, velo=25.0,
        cutoff=None, **extra) -> dict:
    p = f"{t}_p{n}_"
    out = {p + "sample": sample, p + "coarse": coarse, p + "fine": fine, p + "level": level,
           p + "velo": velo, p + "tvfOn": cutoff is not None, p + "envDepth": 0}
    if cutoff is not None:
        out[p + "cutoff"] = cutoff
    out |= tva(t, n, **amp)
    out |= {p + k: v for k, v in extra.items()}
    return out


def tone(t: str, structure: int, **kw) -> dict:
    return {f"{t}_structure": structure} | {f"{t}_{k}": v for k, v in kw.items()}


def fx(chorus="Chorus", cmix=0.35, crate=0.6, cdepth=2.5, rev=0.22, decay=2.2, size=0.7,
       damp=5500.0, predelay=15.0, lofi=None, **eq) -> dict:
    out = {"chorusMode": chorus, "chorusMix": cmix, "chorusRate": crate, "chorusDepth": cdepth,
           "reverbMix": rev, "reverbDecay": decay, "reverbSize": size, "reverbDamping": damp,
           "reverbPredelay": predelay}
    if lofi:
        out |= {"lofiOn": True, "lofiBits": lofi[0], "lofiRate": lofi[1], "lofiTone": lofi[2]}
    out |= eq
    return out


def vibrato(t: str, n: int, depth=12.0, lfo="LFO 1") -> dict:
    return {f"{t}_p{n}_pitchLfo": lfo, f"{t}_p{n}_pitchLfoDepth": depth}


PRESETS: list[tuple[str, str, dict]] = []

# Room policy. The reverb mix is send-style (the dry signal stays at full
# level up to 0.5), and LA sounds live from a present, dry core: the recipes
# state an intent, the policy scales it and caps mix and decay per category.
ROOM_SCALE = 0.55
ROOM_CAPS = {                        # category: (max mix, max decay in s)
    "Bass": (0.05, 1.2),
    "Keys": (0.14, 2.4), "Leads": (0.14, 2.4), "Brass": (0.14, 2.4),
    "Plucks": (0.14, 2.4), "Strings": (0.14, 2.4), "Organs": (0.14, 2.4),
    "Pads": (0.20, 3.5), "Bells": (0.20, 3.5), "Splits": (0.20, 3.5),
    "Textures": (0.28, 6.0),
    "Atmos": (0.22, 4.0), "Winds": (0.14, 2.4), "Percussion": (0.06, 1.2),
}
AMBIENT = {"Dark Matter", "Shimmer Air", "Clock Tower", "Church Organ", "Tubular Space"}


def room(category: str, name: str, params: dict) -> None:
    if "reverbMix" not in params:
        return
    max_mix, max_decay = ROOM_CAPS["Textures"] if name in AMBIENT else ROOM_CAPS.get(category, (0.14, 2.4))
    params["reverbMix"] = round(min(params["reverbMix"] * ROOM_SCALE, max_mix), 3)
    params["reverbDecay"] = round(min(params.get("reverbDecay", 2.2), max_decay), 2)


# Character policy (0.7.0). The vintage reverb is band-limited and drifts: it
# suits the 80s sounds with a body in the middle, not the bells and chimes
# whose room lives from the highs. Warmth rounds off what was analog or brass
# in the originals; the number is the fader (0..1).
VINTAGE = {"LA Piano", "Tine Dream", "Glass EP", "Digital Grand Layer", "Breath Pad", "Warm Analog Pad",
           "Starlit Layer", "Sweep Pad", "LA Strings", "Choir Aah", "Voices Ooh", "Orchestra Hit 80s",
           "Synth Strings 80s", "Digital Brass 80s", "Synth Brass Stab", "Brass Swell", "Square Lead",
           "Mono Saw Lead", "Digital Pluck", "DAC Choir"}
WARMTH = {"Digital Brass 80s": 0.4, "Synth Brass Stab": 0.4, "Brass Choir": 0.3, "Brass Swell": 0.3,
          "Warm Analog Pad": 0.4, "Sweep Pad": 0.3, "Synth Strings 80s": 0.3, "Saw Bass": 0.5,
          "Slap Synth Bass": 0.4, "Pulse Bass": 0.4, "Mono Saw Lead": 0.4, "Square Lead": 0.3,
          "Rock Organ Rotary": 0.5, "Drawbar Organ": 0.3, "Clavi Funk": 0.4}


def preset(category: str, name: str, *parts: dict) -> None:
    params: dict = {}
    for p in parts:
        params |= p
    room(category, name, params)
    if name in VINTAGE:
        params["reverbCharacter"] = "Vintage"
    if name in WARMTH:
        params["warmth"] = WARMTH[name]
    PRESETS.append((category, name, params))


# ------------------------------------------------------------ the bank

preset("Init", "Init")

# Keys
preset("Keys", "LA Piano",
       tone("u", 3),
       pcm("u", 1, "atk_piano", amp=dict(a=0, d=78, s=12, r=60), velo=35, tvaTimeKf=30),
       synth("u", 2, "Sine", amp=dict(a=2, d=70, s=0, r=55), coarse=12, level=42, tvf_on=False),
       fx(cmix=0.25, rev=0.22))
preset("Keys", "Tine Dream",
       tone("u", 3),
       pcm("u", 1, "atk_tine_ep", amp=dict(a=0, d=76, s=20, r=60), velo=40),
       synth("u", 2, "Sine", amp=dict(a=3, d=80, s=25, r=62), level=70, tvf_on=False, velo=30),
       fx(cmix=0.45, crate=0.9, rev=0.2))
preset("Keys", "Glass EP",
       tone("u", 2, ringMode="Continuous", ringMix=35),
       synth("u", 1, "Sine", amp=dict(a=2, d=76, s=15, r=60), tvf_on=False, velo=35),
       synth("u", 2, "Sine", amp=dict(a=0, d=60, s=0, r=50), coarse=14, tvf_on=False, velo=45),
       fx(cmix=0.4, rev=0.25))
preset("Keys", "Clavi Funk",
       tone("u", 3),
       pcm("u", 1, "atk_clavinet", amp=dict(a=0, d=66, s=0, r=40), velo=40),
       synth("u", 2, "Square", pw=70, amp=dict(a=2, d=58, s=10, r=40), cutoff=55, depth=22,
             filt=dict(a=3, d=52, s=10, r=40), level=55),
       fx(chorus="Off", rev=0.1, eqMid2Gain=3.0))
preset("Keys", "Harpsi Glass",
       tone("u", 6),
       pcm("u", 1, "atk_harpsichord", amp=dict(a=0, d=70, s=0, r=50)),
       pcm("u", 2, "atk_celesta", amp=dict(a=0, d=72, s=0, r=55), coarse=12, level=45),
       fx(cmix=0.2, rev=0.25))
preset("Keys", "Digital Grand Layer",
       {"keyMode": "Dual", "toneBalance": 64},
       tone("u", 3),
       pcm("u", 1, "atk_piano", amp=dict(a=0, d=78, s=12, r=60), velo=35),
       synth("u", 2, "Sine", amp=dict(a=2, d=74, s=0, r=55), coarse=12, level=35, tvf_on=False),
       tone("l", 1),
       synth("l", 1, "Saw", amp=PAD, cutoff=45, filt=dict(a=70, d=70, s=60, r=70), depth=8, level=55),
       synth("l", 2, "Saw", amp=PAD, cutoff=45, filt=dict(a=70, d=70, s=60, r=70), depth=8, level=55, fine=9),
       fx(chorus="Ensemble", cmix=0.4, rev=0.3, decay=3.0))

# Bells & Mallets
preset("Bells", "Glass Marimba",
       tone("u", 3),
       pcm("u", 1, "atk_marimba", amp=dict(a=0, d=60, s=85, r=55)),
       synth("u", 2, "Sine", amp=dict(a=0, d=55, s=0, r=55), coarse=24, level=55, tvf_on=False, tvaTimeKf=40),
       fx(chorus="Ensemble", cmix=0.35, rev=0.3, decay=2.8))
preset("Bells", "Ring Bells",
       tone("u", 2),
       synth("u", 1, "Sine", amp=dict(a=0, d=72, s=0, r=70), tvf_on=False),
       synth("u", 2, "Sine", amp=dict(a=0, d=62, s=0, r=60), coarse=19, fine=14, tvf_on=False),
       fx(cmix=0.3, rev=0.38, decay=4.5, size=0.85))
preset("Bells", "Crystal Vibes",
       tone("u", 3, lfo2Rate=60),
       pcm("u", 1, "atk_vibraphone", amp=dict(a=0, d=70, s=60, r=62), tvaLfo="LFO 2", tvaLfoDepth=22),
       synth("u", 2, "Sine", amp=dict(a=0, d=66, s=0, r=60), coarse=24, level=32, tvf_on=False),
       fx(cmix=0.3, rev=0.32, decay=3.2))
preset("Bells", "Tubular Space",
       tone("u", 4, ringMode="Continuous", ringMix=55),
       pcm("u", 1, "atk_tubular_bell", amp=dict(a=0, d=80, s=40, r=74)),
       synth("u", 2, "Sine", amp=dict(a=0, d=80, s=50, r=74), coarse=7, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.3, rev=0.45, decay=6.0, size=0.95))
preset("Bells", "Kalimba Drops",
       tone("u", 3),
       pcm("u", 1, "atk_kalimba", amp=dict(a=0, d=66, s=70, r=55)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=12, level=45, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.25, rev=0.3, decay=2.6))
preset("Bells", "Steel Pan Island",
       tone("u", 3),
       pcm("u", 1, "atk_steel_drum", amp=dict(a=0, d=66, s=70, r=55)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=19, level=28, tvf_on=False),
       fx(cmix=0.3, rev=0.25))
preset("Bells", "Music Box Ring",
       tone("u", 7, ringMode="Continuous", ringMix=40),
       pcm("u", 1, "atk_music_box", amp=dict(a=0, d=66, s=70, r=60)),
       pcm("u", 2, "atk_glockenspiel", amp=dict(a=0, d=66, s=70, r=60), coarse=-12),
       fx(chorus="Ensemble", cmix=0.3, rev=0.4, decay=4.0))
preset("Bells", "Glocken Halo",
       tone("u", 3),
       pcm("u", 1, "atk_glockenspiel", amp=dict(a=0, d=60, s=80, r=60), coarse=-12),
       synth("u", 2, "Saw", amp=PAD, cutoff=40, filt=dict(a=75, d=70, s=70, r=70), depth=10, level=55),
       fx(chorus="Ensemble", cmix=0.45, rev=0.4, decay=4.5))

# Pads
preset("Pads", "Breath Pad",
       {"keyMode": "Dual", "toneBalance": 55},
       tone("u", 3),
       pcm("u", 1, "atk_flute_chiff", amp=dict(a=0, d=60, s=80, r=60), level=70),
       synth("u", 2, "Saw", amp=dict(a=55, d=70, s=85, r=65), cutoff=42, reso=25,
             filt=dict(a=60, d=70, s=60, r=65), depth=12),
       tone("l", 6),
       pcm("l", 1, "loop_strings_slow", amp=dict(a=55, d=70, s=90, r=65)),
       pcm("l", 2, "loop_choir_aah", amp=dict(a=60, d=70, s=90, r=68), fine=7),
       fx(chorus="Ensemble", cmix=0.5, rev=0.42, decay=5.5, size=0.9))
preset("Pads", "Warm Analog Pad",
       tone("u", 1),
       synth("u", 1, "Saw", amp=PAD, cutoff=44, reso=15, filt=dict(a=70, d=72, s=60, r=70), depth=10, fine=-8),
       synth("u", 2, "Saw", amp=PAD, cutoff=44, reso=15, filt=dict(a=70, d=72, s=60, r=70), depth=10, fine=8),
       fx(chorus="Ensemble", cmix=0.5, rev=0.35, decay=4.0))
preset("Pads", "Starlit Layer",
       # Twinkling: a music box ring-modulated with a sine a twelfth up, ping-
       # pong echoes, over a soft pulse pad that breathes with slow PWM.
       {"keyMode": "Dual", "toneBalance": 45},
       tone("u", 4, ringMode="Continuous", ringMix=35),
       pcm("u", 1, "atk_music_box", amp=dict(a=0, d=68, s=50, r=62)),
       synth("u", 2, "Sine", amp=dict(a=0, d=70, s=0, r=62), coarse=19, level=60, tvf_on=False),
       tone("l", 1, lfo2Rate=30),
       synth("l", 1, "Square", amp=PAD, pw=50, cutoff=40, filt=dict(a=75, d=70, s=55, r=70), depth=6, fine=-5,
             pwLfo="LFO 2", pwLfoDepth=30),
       synth("l", 2, "Sine", amp=PAD, coarse=-12, level=55, tvf_on=False),
       fx(chorus="Chorus", cmix=0.35, rev=0.45, decay=5.0, size=0.9,
          delayOn=True, delaySync="1/8 dotted", delayFeedback=0.45, delayDamping=4500.0, delayMix=0.25,
          delayPingPong=True))
preset("Pads", "Glass Choir Pad",
       tone("u", 6),
       pcm("u", 1, "loop_choir_aah", amp=PAD),
       pcm("u", 2, "loop_voice_ooh", amp=PAD, fine=6, level=80),
       fx(chorus="Ensemble", cmix=0.45, rev=0.45, decay=5.0))
preset("Pads", "Sweep Pad",
       tone("u", 1, lfo3Rate=22, lfo2Rate=35),
       synth("u", 1, "Saw", amp=PAD, cutoff=36, reso=45, filt=dict(a=70, d=70, s=60, r=70), depth=6,
             tvfLfo="LFO 3", tvfLfoDepth=35),
       synth("u", 2, "Square", amp=PAD, pw=30, cutoff=40, reso=30, fine=7, pwLfo="LFO 2", pwLfoDepth=20,
             tvfLfo="LFO 3", tvfLfoDepth=30),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=5.0))
preset("Pads", "Dark Matter",
       tone("u", 2, ringMode="Continuous", ringMix=45),
       synth("u", 1, "Saw", amp=SWELL, cutoff=38, reso=20, filt=dict(a=75, d=72, s=60, r=72), depth=8,
             coarse=-12),
       synth("u", 2, "Sine", amp=SWELL, coarse=7, tvf_on=False),
       fx(chorus="Dimension", cmix=0.5, rev=0.5, decay=8.0, size=1.0, damp=4000.0))
preset("Pads", "Shimmer Air",
       tone("u", 3),
       pcm("u", 1, "atk_pan_flute", amp=dict(a=20, d=66, s=70, r=66), level=75),
       synth("u", 2, "Square", amp=SWELL, pw=80, coarse=12, cutoff=62, level=60),
       fx(chorus="Ensemble", cmix=0.5, rev=0.5, decay=7.0, size=1.0, predelay=40.0))
preset("Pads", "Arctic Strings Pad",
       tone("u", 6),
       pcm("u", 1, "loop_strings_slow", amp=SWELL),
       pcm("u", 2, "loop_strings", amp=SWELL, fine=7, level=85),
       fx(chorus="Ensemble", cmix=0.4, rev=0.42, decay=4.5, damp=5000.0))

# Strings & Choir
preset("Strings", "LA Strings",
       tone("u", 3),
       pcm("u", 1, "atk_strings_bow", amp=dict(a=0, d=60, s=60, r=60), level=75),
       synth("u", 2, "Saw", amp=dict(a=45, d=66, s=90, r=62), cutoff=55, filt=dict(a=50, d=66, s=70, r=62),
             depth=6, fine=6),
       fx(chorus="Ensemble", cmix=0.45, rev=0.3, decay=3.0))
preset("Strings", "Pizz Ensemble",
       tone("u", 3),
       pcm("u", 1, "atk_pizzicato", amp=dict(a=0, d=60, s=80, r=50)),
       synth("u", 2, "Sine", amp=PLUCK, level=40, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.3, rev=0.3, decay=2.4))
preset("Strings", "Choir Aah",
       tone("u", 6),
       pcm("u", 1, "atk_choir", amp=dict(a=10, d=60, s=70, r=60), level=80),
       pcm("u", 2, "loop_choir_aah", amp=dict(a=40, d=66, s=95, r=64)),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=4.0))
preset("Strings", "Voices Ooh",
       tone("u", 3),
       pcm("u", 1, "loop_voice_ooh", amp=dict(a=40, d=66, s=95, r=64)),
       synth("u", 2, "Square", amp=PAD, pw=50, cutoff=45, level=45),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=4.0))
preset("Strings", "Cello / Violin Split",
       {"keyMode": "Split", "splitPoint": 57},
       tone("l", 6), pcm("l", 1, "loop_cello", amp=dict(a=30, d=66, s=95, r=58)),
       pcm("l", 2, "loop_cello", amp=dict(a=34, d=66, s=95, r=58), fine=6, level=70),
       tone("u", 6), pcm("u", 1, "loop_violin", amp=dict(a=30, d=66, s=95, r=58)),
       pcm("u", 2, "loop_violin", amp=dict(a=34, d=66, s=95, r=58), fine=-6, level=70),
       fx(chorus="Ensemble", cmix=0.3, rev=0.32, decay=3.0))
preset("Strings", "Orchestra Hit 80s",
       tone("u", 3),
       pcm("u", 1, "atk_orchestra_hit", amp=dict(a=0, d=62, s=60, r=45)),
       synth("u", 2, "Saw", amp=PERC, cutoff=60, filt=PERC, depth=15, level=55),
       fx(chorus="Off", rev=0.3, decay=2.0, lofi=(10.0, 22000.0, 9000.0)))

# Brass
preset("Brass", "Digital Brass 80s",
       tone("u", 1, penvL0=-6, penvT1=30),
       synth("u", 1, "Saw", amp=BRASS, cutoff=36, reso=15, filt=dict(a=28, d=55, s=55, r=50), depth=28, tvfVelo=40),
       synth("u", 2, "Saw", amp=BRASS, cutoff=38, filt=dict(a=30, d=55, s=50, r=50), depth=26, fine=10),
       fx(rev=0.18, lofi=(12.0, 32000.0, 11000.0)))
preset("Brass", "Synth Brass Stab",
       tone("u", 1, penvL0=-4, penvT1=25),
       synth("u", 1, "Saw", amp=dict(a=5, d=58, s=60, r=45), cutoff=32, reso=20,
             filt=dict(a=20, d=55, s=40, r=45), depth=30, tvfVelo=45),
       synth("u", 2, "Saw", amp=dict(a=5, d=58, s=60, r=45), cutoff=34, filt=dict(a=22, d=55, s=40, r=45),
             depth=28, fine=-10),
       fx(cmix=0.3, rev=0.2))
preset("Brass", "Brass Choir",
       tone("u", 6),
       pcm("u", 1, "atk_brass", amp=dict(a=0, d=60, s=50, r=50)),
       pcm("u", 2, "loop_brass", amp=BRASS, level=85),
       fx(cmix=0.25, rev=0.25))
preset("Brass", "Trumpet Lead",
       tone("u", 3, lfo1Delay=55),
       pcm("u", 1, "atk_trumpet", amp=dict(a=0, d=58, s=40, r=45)),
       synth("u", 2, "Saw", amp=LEAD, cutoff=45, filt=dict(a=25, d=55, s=60, r=45), depth=18, level=80),
       vibrato("u", 1, 12), vibrato("u", 2, 12),
       {"portamento": True, "portaTime": 30},
       fx(chorus="Chorus", cmix=0.2, rev=0.25))
preset("Brass", "Soft Horns",
       tone("u", 3),
       pcm("u", 1, "loop_brass", amp=dict(a=45, d=66, s=90, r=60)),
       synth("u", 2, "Saw", amp=dict(a=50, d=66, s=85, r=60), cutoff=40, filt=dict(a=55, d=66, s=60, r=60),
             depth=10, level=60),
       fx(chorus="Ensemble", cmix=0.35, rev=0.3, decay=3.0))
preset("Brass", "Brass Swell",
       tone("u", 1),
       synth("u", 1, "Saw", amp=SWELL, cutoff=30, reso=15, filt=dict(a=76, d=70, s=80, r=70), depth=24, fine=-7),
       synth("u", 2, "Saw", amp=SWELL, cutoff=30, filt=dict(a=76, d=70, s=80, r=70), depth=24, fine=7),
       fx(chorus="Ensemble", cmix=0.35, rev=0.35, decay=3.5))

# Leads
preset("Leads", "Square Lead",
       tone("u", 1, lfo1Delay=50),
       synth("u", 1, "Square", amp=LEAD, pw=45, cutoff=62, reso=15, filt=dict(a=10, d=55, s=70, r=45), depth=10),
       synth("u", 2, "Square", amp=LEAD, pw=20, coarse=12, cutoff=58, level=50),
       vibrato("u", 1, 14), vibrato("u", 2, 14),
       {"portamento": True, "portaTime": 28, "polyphony": 1},
       fx(chorus="Chorus", cmix=0.25, rev=0.22))
preset("Leads", "Ring Lead",
       tone("u", 2, ringMode="Continuous", ringMix=50),
       synth("u", 1, "Saw", amp=LEAD, cutoff=60, reso=40, filt=dict(a=10, d=55, s=60, r=45), depth=12),
       synth("u", 2, "Sine", amp=LEAD, coarse=7, tvf_on=False),
       {"polyphony": 2},
       fx(chorus="Chorus", cmix=0.25, rev=0.25))
preset("Leads", "Flute Lead",
       tone("u", 3, lfo1Delay=50),
       pcm("u", 1, "atk_flute_chiff", amp=dict(a=0, d=58, s=60, r=50), level=80),
       synth("u", 2, "Sine", amp=LEAD, tvf_on=False),
       vibrato("u", 2, 14),
       fx(chorus="Chorus", cmix=0.2, rev=0.3))
preset("Leads", "Shakuhachi Breath",
       tone("u", 6, lfo1Delay=55),
       pcm("u", 1, "atk_shakuhachi", amp=dict(a=0, d=62, s=60, r=55)),
       pcm("u", 2, "loop_flute", amp=dict(a=30, d=62, s=90, r=55), level=75),
       vibrato("u", 2, 10),
       fx(chorus="Off", rev=0.38, decay=3.5))
preset("Leads", "Mono Saw Lead",
       tone("u", 1),
       synth("u", 1, "Saw", amp=LEAD, cutoff=58, reso=35, filt=dict(a=8, d=58, s=55, r=45), depth=16, fine=-6),
       synth("u", 2, "Saw", amp=LEAD, cutoff=58, reso=35, filt=dict(a=8, d=58, s=55, r=45), depth=16, fine=6),
       {"portamento": True, "portaTime": 32, "polyphony": 1},
       fx(chorus="Chorus", cmix=0.2, rev=0.2))
preset("Leads", "Whistle",
       tone("u", 1, lfo1Delay=45),
       synth("u", 1, "Sine", amp=LEAD, tvf_on=False),
       synth("u", 2, "Sine", amp=LEAD, coarse=12, level=35, tvf_on=False),
       vibrato("u", 1, 13), vibrato("u", 2, 13),
       fx(chorus="Off", rev=0.3))

# Basses
preset("Bass", "Fingered LA Bass",
       tone("u", 3),
       pcm("u", 1, "atk_bass_fingered", amp=dict(a=0, d=70, s=80, r=40)),
       synth("u", 2, "Saw", amp=dict(a=2, d=62, s=50, r=40), cutoff=30, filt=dict(a=2, d=55, s=30, r=40), depth=18,
             level=40),
       fx(chorus="Off", rev=0.08))
preset("Bass", "Slap Synth Bass",
       tone("u", 3),
       pcm("u", 1, "atk_bass_slap", amp=dict(a=0, d=66, s=75, r=40)),
       synth("u", 2, "Square", amp=dict(a=2, d=60, s=50, r=40), pw=30, cutoff=36,
             filt=dict(a=2, d=52, s=25, r=40), depth=20, level=50),
       fx(chorus="Off", rev=0.06))
preset("Bass", "Saw Bass",
       tone("u", 1),
       synth("u", 1, "Saw", amp=dict(a=2, d=60, s=70, r=40), cutoff=38, reso=30, filt=dict(a=2, d=55, s=25, r=40),
             depth=22),
       synth("u", 2, "Square", amp=dict(a=2, d=60, s=70, r=40), coarse=-12, cutoff=34, level=70),
       {"polyphony": 4},
       fx(chorus="Off", rev=0.05))
preset("Bass", "Ring Bass",
       tone("u", 2, ringMode="Continuous", ringMix=40),
       synth("u", 1, "Sine", amp=dict(a=2, d=62, s=60, r=40), tvf_on=False),
       synth("u", 2, "Sine", amp=dict(a=2, d=55, s=20, r=40), coarse=19, tvf_on=False),
       fx(chorus="Off", rev=0.06))
preset("Bass", "Sub Pluck",
       tone("u", 1),
       synth("u", 1, "Sine", amp=dict(a=2, d=66, s=50, r=42), tvf_on=False),
       synth("u", 2, "Saw", amp=PLUCK, cutoff=40, filt=PLUCK, depth=25, level=55),
       fx(chorus="Off", rev=0.06))

# Plucks
preset("Plucks", "Nylon Pluck",
       tone("u", 3),
       pcm("u", 1, "atk_nylon_guitar", amp=dict(a=0, d=66, s=60, r=55)),
       synth("u", 2, "Sine", amp=PLUCK, level=45, tvf_on=False),
       fx(chorus="Chorus", cmix=0.25, rev=0.25))
preset("Plucks", "Steel Sparkle",
       tone("u", 3),
       pcm("u", 1, "atk_steel_guitar", amp=dict(a=0, d=66, s=60, r=55)),
       synth("u", 2, "Square", amp=PLUCK, pw=75, coarse=12, cutoff=65, level=40),
       fx(chorus="Ensemble", cmix=0.35, rev=0.3))
preset("Plucks", "Harp Glow",
       tone("u", 3),
       pcm("u", 1, "atk_harp", amp=dict(a=0, d=66, s=75, r=62)),
       synth("u", 2, "Sine", amp=dict(a=0, d=72, s=0, r=62), level=45, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.3, rev=0.38, decay=3.5))
preset("Plucks", "Koto Garden",
       tone("u", 3),
       pcm("u", 1, "atk_koto", amp=dict(a=0, d=66, s=70, r=60)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=12, level=35, tvf_on=False),
       fx(chorus="Off", rev=0.35, decay=3.0))
preset("Plucks", "Sitar Drone",
       tone("u", 3, lfo2Rate=30),
       pcm("u", 1, "atk_sitar", amp=dict(a=0, d=70, s=75, r=60)),
       synth("u", 2, "Saw", amp=PAD, cutoff=40, level=40, tvaLfo="LFO 2", tvaLfoDepth=18),
       fx(chorus="Off", rev=0.3, decay=3.0))
preset("Plucks", "Digital Pluck",
       tone("u", 1),
       synth("u", 1, "Saw", amp=PLUCK, cutoff=42, reso=30, filt=PLUCK, depth=26),
       synth("u", 2, "Square", amp=PLUCK, pw=40, cutoff=44, filt=PLUCK, depth=24, fine=9),
       fx(chorus="Chorus", cmix=0.3, rev=0.25))

# Organs
preset("Organs", "Drawbar Organ",
       tone("u", 3),
       pcm("u", 1, "loop_drawbar", amp=ORGAN),
       synth("u", 2, "Sine", amp=ORGAN, coarse=12, level=40, tvf_on=False),
       # Through the rotary speaker; the mod wheel switches slow / fast, so it
       # gives no vibrato here.
       fx(chorus="Rotary", cmix=0.9, cdepth=2.5, rev=0.15),
       {"rotarySpeed": "Wheel", "wheelVibrato": 0})
preset("Organs", "Church Organ",
       tone("u", 3),
       pcm("u", 1, "loop_church_organ", amp=dict(a=20, d=40, s=100, r=60)),
       synth("u", 2, "Saw", amp=dict(a=24, d=40, s=100, r=60), coarse=12, cutoff=50, level=30),
       fx(chorus="Off", rev=0.5, decay=6.0, size=1.0))
preset("Organs", "Accordion Musette",
       tone("u", 6),
       pcm("u", 1, "loop_accordion", amp=ORGAN),
       pcm("u", 2, "loop_accordion", amp=ORGAN, fine=12, level=85),
       fx(chorus="Off", rev=0.18))
preset("Organs", "Reed Organ",
       tone("u", 1),
       synth("u", 1, "Square", amp=ORGAN, pw=30, cutoff=56),
       synth("u", 2, "Square", amp=ORGAN, pw=10, coarse=12, cutoff=58, level=55),
       fx(chorus="Chorus", cmix=0.3, rev=0.25))

# Textures
preset("Textures", "Timpani Thunder",
       tone("u", 3),
       pcm("u", 1, "atk_timpani", amp=dict(a=0, d=72, s=70, r=66)),
       synth("u", 2, "Saw", amp=dict(a=0, d=76, s=0, r=66), coarse=-12, cutoff=30, level=55),
       fx(chorus="Off", rev=0.45, decay=5.0, size=1.0))
preset("Textures", "Woodblock Ring",
       tone("u", 4, ringMode="Continuous", ringMix=70),
       pcm("u", 1, "atk_woodblock", amp=dict(a=0, d=60, s=80, r=50)),
       synth("u", 2, "Sine", amp=PERC, coarse=19, tvf_on=False),
       fx(chorus="Off", rev=0.35, decay=2.5))
preset("Textures", "Agogo Metal",
       tone("u", 7, ringMode="Continuous", ringMix=60),
       pcm("u", 1, "atk_agogo", amp=dict(a=0, d=62, s=80, r=55)),
       pcm("u", 2, "atk_glockenspiel", amp=dict(a=0, d=62, s=80, r=55), coarse=-5),
       fx(chorus="Ensemble", cmix=0.3, rev=0.4, decay=3.5))
preset("Textures", "DAC Choir",
       tone("u", 6),
       pcm("u", 1, "loop_choir_aah", amp=PAD),
       pcm("u", 2, "loop_voice_ooh", amp=PAD, coarse=12, level=55),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=4.0, lofi=(8.0, 16000.0, 7000.0)))
preset("Textures", "Clock Tower",
       tone("u", 7, ringMode="Continuous", ringMix=45),
       pcm("u", 1, "atk_tubular_bell", amp=dict(a=0, d=80, s=50, r=76), coarse=-12),
       pcm("u", 2, "atk_agogo", amp=dict(a=0, d=70, s=70, r=70), coarse=-12),
       fx(chorus="Off", rev=0.5, decay=7.0, size=1.0))
preset("Textures", "Wind Chimes",
       tone("u", 3, lfo3Wave="Random", lfo3Rate=55),
       pcm("u", 1, "atk_glockenspiel", amp=dict(a=0, d=62, s=80, r=66), pitchLfo="LFO 3", pitchLfoDepth=18),
       synth("u", 2, "Sine", amp=PLUCK, coarse=24, level=30, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.35, rev=0.5, decay=5.0, predelay=30.0))

# Splits & Layers
preset("Splits", "Bass / Strings Split",
       {"keyMode": "Split", "splitPoint": 55},
       tone("l", 3), pcm("l", 1, "atk_bass_fingered", amp=dict(a=0, d=70, s=80, r=40)),
       synth("l", 2, "Saw", amp=dict(a=2, d=62, s=60, r=40), cutoff=30, filt=dict(a=2, d=55, s=30, r=40), depth=18,
             level=40),
       tone("u", 6), pcm("u", 1, "loop_strings", amp=dict(a=40, d=66, s=95, r=62)),
       pcm("u", 2, "loop_strings_slow", amp=dict(a=45, d=66, s=95, r=62), fine=6),
       fx(chorus="Ensemble", cmix=0.35, rev=0.3, decay=3.0))
preset("Splits", "Bass / Piano Split",
       {"keyMode": "Split", "splitPoint": 53},
       tone("l", 3), pcm("l", 1, "atk_bass_fingered", amp=dict(a=0, d=70, s=80, r=40)),
       synth("l", 2, "Saw", amp=dict(a=2, d=62, s=60, r=40), cutoff=30, filt=dict(a=2, d=55, s=30, r=40), depth=18,
             level=38),
       tone("u", 3), pcm("u", 1, "atk_piano", amp=dict(a=0, d=78, s=12, r=60), velo=35),
       synth("u", 2, "Sine", amp=dict(a=2, d=70, s=0, r=55), coarse=12, level=40, tvf_on=False),
       fx(chorus="Chorus", cmix=0.25, rev=0.22))
preset("Splits", "Pad + Bell Layer",
       {"keyMode": "Dual", "toneBalance": 50},
       tone("u", 4, ringMode="Continuous", ringMix=30),
       pcm("u", 1, "atk_celesta", amp=dict(a=0, d=66, s=60, r=62)),
       synth("u", 2, "Sine", amp=dict(a=0, d=70, s=0, r=60), coarse=19, tvf_on=False),
       tone("l", 6),
       pcm("l", 1, "loop_strings_slow", amp=PAD), pcm("l", 2, "loop_choir_aah", amp=PAD, fine=6, level=80),
       fx(chorus="Ensemble", cmix=0.45, rev=0.42, decay=4.5))
preset("Splits", "Choir + Marimba",
       {"keyMode": "Dual", "toneBalance": 50},
       tone("u", 3),
       pcm("u", 1, "atk_marimba", amp=dict(a=0, d=60, s=85, r=55)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=24, level=40, tvf_on=False),
       tone("l", 6),
       pcm("l", 1, "loop_choir_aah", amp=PAD), pcm("l", 2, "loop_voice_ooh", amp=PAD, level=70),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=4.0))


# ------------------------------------------------------------ second bank (99-sample set)

DRUM = dict(a=0, d=60, s=100, r=40)   # let the drum sample decay by itself


def drum(t: str, n: int, sample: str, level=100.0) -> dict:
    """A drum sample that does not follow the keyboard's pitch."""
    return pcm(t, n, sample, amp=DRUM, level=level, velo=40.0, keyfollow=0.0)


# Atmos: an attack on the Upper, a pad on the Lower -- the classic LA layer
preset("Atmos", "Glass Horizon",
       {"keyMode": "Dual", "toneBalance": 50},
       tone("u", 3), pcm("u", 1, "atk_celesta", amp=dict(a=0, d=66, s=60, r=62)),
       synth("u", 2, "Sine", amp=dict(a=0, d=72, s=0, r=62), coarse=24, level=35, tvf_on=False),
       tone("l", 1),
       synth("l", 1, "Saw", amp=PAD, cutoff=44, filt=dict(a=72, d=70, s=60, r=70), depth=9, fine=-7),
       synth("l", 2, "Saw", amp=PAD, cutoff=44, filt=dict(a=72, d=70, s=60, r=70), depth=9, fine=7),
       fx(chorus="Ensemble", cmix=0.45, rev=0.4, decay=4.5, size=0.9))
preset("Atmos", "Frozen Breath",
       {"keyMode": "Dual", "toneBalance": 55},
       tone("u", 3), pcm("u", 1, "atk_breath", amp=dict(a=0, d=58, s=40, r=60), level=80),
       synth("u", 2, "Square", amp=SWELL, pw=80, coarse=12, cutoff=58, level=45),
       tone("l", 6), pcm("l", 1, "loop_synth_voice", amp=PAD),
       pcm("l", 2, "loop_choir_aah", amp=PAD, fine=8, level=80),
       fx(chorus="Ensemble", cmix=0.5, rev=0.45, decay=5.0, size=0.9))
preset("Atmos", "Night Ferry",
       {"keyMode": "Dual", "toneBalance": 50},
       tone("u", 3), pcm("u", 1, "atk_harp", amp=dict(a=0, d=66, s=70, r=62)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=12, level=35, tvf_on=False),
       tone("l", 6), pcm("l", 1, "loop_synth_strings", amp=SWELL, level=85),
       pcm("l", 2, "loop_seashore", amp=SWELL, level=35, keyfollow=0.0),
       fx(chorus="Ensemble", cmix=0.4, rev=0.42, decay=4.5))
preset("Atmos", "Crystal Canopy",
       {"keyMode": "Dual", "toneBalance": 50},
       tone("u", 7, ringMode="Continuous", ringMix=30),
       pcm("u", 1, "atk_fx_crystal", amp=dict(a=0, d=66, s=70, r=64)),
       pcm("u", 2, "atk_glockenspiel", amp=dict(a=0, d=66, s=70, r=64), coarse=-12),
       tone("l", 6), pcm("l", 1, "loop_synth_strings", amp=PAD),
       pcm("l", 2, "loop_voice_ooh", amp=PAD, fine=7, level=75),
       fx(chorus="Ensemble", cmix=0.45, rev=0.45, decay=5.0, size=0.95))
preset("Atmos", "Silk Road Dusk",
       {"keyMode": "Dual", "toneBalance": 45},
       tone("u", 3), pcm("u", 1, "atk_shamisen", amp=dict(a=0, d=64, s=70, r=58)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=12, level=35, tvf_on=False),
       tone("l", 1),
       synth("l", 1, "Saw", amp=PAD, cutoff=40, filt=dict(a=74, d=70, s=60, r=70), depth=8, fine=-6),
       synth("l", 2, "Square", amp=PAD, pw=40, cutoff=42, fine=6),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=4.0))
preset("Atmos", "Distant Voices",
       {"keyMode": "Dual", "toneBalance": 50},
       tone("u", 3), pcm("u", 1, "atk_choir", amp=dict(a=10, d=62, s=60, r=62), level=80),
       synth("u", 2, "Saw", amp=SWELL, cutoff=40, filt=dict(a=74, d=70, s=60, r=70), depth=8, level=55),
       tone("l", 6), pcm("l", 1, "loop_choir_aah", amp=SWELL),
       pcm("l", 2, "loop_synth_voice", amp=SWELL, fine=-8, level=80),
       fx(chorus="Ensemble", cmix=0.5, rev=0.45, decay=5.0, size=0.95))

# Mallets and staccato textures
preset("Bells", "Wooden Rain",
       # A dry, hollow knock: the marimba an octave down and muffled, ring-
       # modulated with a short resonant square plonk -- unlike the bright,
       # chorused Glass Marimba.
       tone("u", 4, ringMode="Continuous", ringMix=40),
       pcm("u", 1, "atk_marimba", amp=dict(a=0, d=50, s=0, r=42), coarse=-12, cutoff=52),
       synth("u", 2, "Square", amp=dict(a=0, d=46, s=0, r=40), coarse=7, cutoff=40, reso=30,
             filt=dict(a=0, d=44, s=0, r=35), depth=16, level=65),
       fx(chorus="Off", rev=0.22, decay=1.6, size=0.5, damp=3500.0,
          delayOn=True, delaySync="1/8 dotted", delayFeedback=0.4, delayDamping=3500.0, delayMix=0.22,
          delayPingPong=True))
preset("Bells", "Kalimba Ring",
       tone("u", 4, ringMode="Continuous", ringMix=25),
       pcm("u", 1, "atk_kalimba", amp=dict(a=0, d=64, s=75, r=55)),
       synth("u", 2, "Sine", amp=PLUCK, coarse=12, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.3, rev=0.32, decay=3.0))
preset("Bells", "Glass Staccato",
       tone("u", 3), pcm("u", 1, "atk_xylophone", amp=dict(a=0, d=55, s=70, r=45)),
       synth("u", 2, "Sine", amp=dict(a=0, d=52, s=0, r=45), coarse=24, level=40, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.35, rev=0.28, decay=2.4))
preset("Bells", "Tinkle Cascade",
       tone("u", 3), pcm("u", 1, "atk_tinkle_bell", amp=dict(a=0, d=66, s=80, r=64), coarse=-24),
       synth("u", 2, "Sine", amp=dict(a=0, d=74, s=0, r=66), coarse=12, level=40, tvf_on=False),
       fx(chorus="Chorus", cmix=0.3, rev=0.4, decay=4.0))

# Winds
preset("Winds", "Horn Valley",
       tone("u", 6), pcm("u", 1, "loop_french_horn", amp=BRASS),
       pcm("u", 2, "loop_trombone", amp=BRASS, fine=6, level=70),
       fx(chorus="Ensemble", cmix=0.25, rev=0.28, decay=2.6))
preset("Winds", "Reed Duo",
       tone("u", 6), pcm("u", 1, "loop_bassoon", amp=dict(a=18, d=60, s=95, r=48)),
       pcm("u", 2, "loop_english_horn", amp=dict(a=20, d=60, s=95, r=48), coarse=12, level=70),
       fx(chorus="Off", rev=0.25, decay=2.2))
preset("Winds", "Ocarina Lead",
       tone("u", 3, lfo1Delay=50),
       pcm("u", 1, "loop_ocarina", amp=LEAD),
       synth("u", 2, "Sine", amp=LEAD, level=40, tvf_on=False),
       vibrato("u", 1, 11), vibrato("u", 2, 11),
       fx(chorus="Off", rev=0.3, decay=2.6))
preset("Winds", "Recorder Consort",
       tone("u", 6), pcm("u", 1, "loop_recorder", amp=dict(a=14, d=60, s=95, r=46)),
       pcm("u", 2, "loop_pan_flute", amp=dict(a=18, d=60, s=95, r=46), fine=5, level=70),
       fx(chorus="Chorus", cmix=0.2, rev=0.28))
preset("Winds", "Highland Drone",
       tone("u", 6), pcm("u", 1, "loop_bagpipe", amp=ORGAN),
       pcm("u", 2, "loop_reed_organ", amp=ORGAN, coarse=-12, level=55),
       fx(chorus="Off", rev=0.3, decay=3.0))
preset("Winds", "Calliope Fair",
       tone("u", 6), pcm("u", 1, "loop_calliope", amp=ORGAN),
       pcm("u", 2, "loop_whistle", amp=ORGAN, coarse=-12, level=40),
       fx(chorus="Chorus", cmix=0.3, rev=0.2, lofi=(14.0, 36000.0, 12000.0)))

# Keys and plucks with the new transients
preset("Plucks", "Banjo Bright",
       tone("u", 3), pcm("u", 1, "atk_banjo", amp=dict(a=0, d=62, s=60, r=50)),
       synth("u", 2, "Square", amp=PLUCK, pw=60, coarse=12, cutoff=62, level=35),
       fx(chorus="Off", rev=0.2))
preset("Plucks", "Muted Funk Guitar",
       tone("u", 3), pcm("u", 1, "atk_muted_guitar", amp=dict(a=0, d=55, s=60, r=40)),
       synth("u", 2, "Saw", amp=PERC, cutoff=50, filt=PERC, depth=18, level=35),
       fx(chorus="Chorus", cmix=0.3, rev=0.12))
preset("Plucks", "Harmonic Glass",
       tone("u", 3), pcm("u", 1, "atk_guitar_harmonics", amp=dict(a=0, d=66, s=80, r=62), coarse=-12),
       synth("u", 2, "Sine", amp=dict(a=0, d=72, s=0, r=62), coarse=12, level=35, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.35, rev=0.38, decay=3.5))
preset("Organs", "Rock Organ Rotary",
       tone("u", 3), pcm("u", 1, "loop_rock_organ", amp=ORGAN),
       synth("u", 2, "Sine", amp=ORGAN, coarse=12, level=30, tvf_on=False),
       fx(chorus="Rotary", cmix=0.9, cdepth=2.5, rev=0.12),
       {"rotarySpeed": "Wheel", "wheelVibrato": 0})
preset("Leads", "Blues Harp",
       tone("u", 3, lfo1Delay=55),
       pcm("u", 1, "loop_harmonica", amp=LEAD),
       synth("u", 2, "Saw", amp=LEAD, cutoff=50, level=30),
       vibrato("u", 1, 10),
       fx(chorus="Off", rev=0.2))

# Bass
preset("Bass", "Upright Bass",
       tone("u", 6), pcm("u", 1, "atk_bass_upright", amp=dict(a=0, d=70, s=85, r=42)),
       pcm("u", 2, "loop_contrabass", amp=dict(a=6, d=62, s=60, r=40), level=28),
       fx(chorus="Off", rev=0.05))
preset("Bass", "Pulse Bass",
       tone("u", 3), pcm("u", 1, "atk_synth_bass", amp=dict(a=0, d=60, s=70, r=38)),
       synth("u", 2, "Square", amp=dict(a=2, d=60, s=60, r=38), pw=25, cutoff=38,
             filt=dict(a=2, d=52, s=25, r=38), depth=20, level=60),
       {"polyphony": 4},
       fx(chorus="Off", rev=0.04))
preset("Bass", "Taiko Bass",
       tone("u", 3), pcm("u", 1, "atk_taiko", amp=dict(a=0, d=62, s=80, r=45), keyfollow=0.5),
       synth("u", 2, "Sine", amp=dict(a=0, d=62, s=40, r=42), coarse=-12, tvf_on=False, level=80),
       fx(chorus="Off", rev=0.08))

preset("Bass", "Picked LA Bass",
       # A plectrum bass carries the sound; a filtered square adds weight.
       tone("u", 3), pcm("u", 1, "atk_bass_picked", amp=dict(a=0, d=70, s=80, r=40)),
       synth("u", 2, "Square", amp=dict(a=2, d=60, s=40, r=38), pw=50, coarse=-12, cutoff=28,
             filt=dict(a=2, d=50, s=20, r=38), depth=14, level=35),
       {"polyphony": 4},
       fx(chorus="Off", rev=0.05))
preset("Bass", "Fretless Glide",
       # Fretless with portamento and a sine underneath, a touch of chorus.
       tone("u", 3), pcm("u", 1, "atk_bass_fretless", amp=dict(a=0, d=72, s=85, r=45)),
       synth("u", 2, "Sine", amp=dict(a=8, d=66, s=60, r=42), tvf_on=False, level=35),
       {"portamento": True, "portaTime": 22, "polyphony": 1},
       fx(chorus="Chorus", cmix=0.25, rev=0.08))
preset("Bass", "Pop Bass",
       # A popped string over a ring-modulated pulse click.
       tone("u", 4, ringMode="Continuous", ringMix=20),
       pcm("u", 1, "atk_bass_pop", amp=dict(a=0, d=66, s=75, r=40)),
       synth("u", 2, "Square", amp=dict(a=0, d=48, s=0, r=36), pw=35, coarse=12, cutoff=45,
             filt=dict(a=0, d=45, s=0, r=36), depth=20, level=40),
       {"polyphony": 4},
       fx(chorus="Off", rev=0.05))

# Percussion: one sound per half of the keyboard, the pitch fixed
preset("Percussion", "Kick / Snare",
       {"keyMode": "Split", "splitPoint": 60},
       tone("l", 6), drum("l", 1, "atk_kick"), drum("l", 2, "atk_tom", level=40),
       tone("u", 6), drum("u", 1, "atk_snare"), drum("u", 2, "atk_clap", level=50),
       fx(chorus="Off", rev=0.1))
preset("Percussion", "Hats / Cymbals",
       {"keyMode": "Split", "splitPoint": 60},
       tone("l", 6), drum("l", 1, "atk_hihat_closed"), drum("l", 2, "atk_maracas", level=40),
       tone("u", 6), drum("u", 1, "atk_hihat_open"), drum("u", 2, "atk_ride", level=60),
       fx(chorus="Off", rev=0.1))
preset("Percussion", "Latin Hands",
       {"keyMode": "Split", "splitPoint": 60},
       tone("l", 6), drum("l", 1, "atk_conga"), drum("l", 2, "atk_claves", level=50),
       tone("u", 6), drum("u", 1, "atk_cowbell"), drum("u", 2, "atk_tambourine", level=60),
       fx(chorus="Off", rev=0.12))
preset("Percussion", "Metal Ring Kit",
       tone("u", 7, ringMode="Continuous", ringMix=50),
       pcm("u", 1, "atk_triangle", amp=DRUM, velo=40.0),
       pcm("u", 2, "atk_cowbell", amp=DRUM, velo=40.0, coarse=-12),
       fx(chorus="Off", rev=0.25, decay=2.5))

# Textures
preset("Textures", "Shoreline",
       tone("u", 6), pcm("u", 1, "loop_seashore", amp=SWELL, keyfollow=0.25),
       pcm("u", 2, "loop_synth_strings", amp=SWELL, level=45),
       fx(chorus="Ensemble", cmix=0.4, rev=0.4, decay=5.0, size=0.95))
preset("Textures", "Fret Ghosts",
       tone("u", 3), pcm("u", 1, "atk_fret_noise", amp=dict(a=0, d=60, s=80, r=60), keyfollow=0.5),
       synth("u", 2, "Saw", amp=SWELL, cutoff=36, filt=dict(a=76, d=70, s=60, r=70), depth=10, level=50),
       fx(chorus="Dimension", cmix=0.5, rev=0.45, decay=5.5))
preset("Textures", "Crystal Rain",
       tone("u", 3, lfo3Wave="Random", lfo3Rate=62),
       pcm("u", 1, "atk_fx_crystal", amp=dict(a=0, d=66, s=80, r=66), pitchLfo="LFO 3", pitchLfoDepth=14),
       synth("u", 2, "Sine", amp=PLUCK, coarse=24, level=30, tvf_on=False),
       fx(chorus="Ensemble", cmix=0.35, rev=0.45, decay=5.0, predelay=25.0))
preset("Strings", "Synth Strings 80s",
       tone("u", 6), pcm("u", 1, "loop_synth_strings", amp=dict(a=40, d=66, s=95, r=62)),
       pcm("u", 2, "loop_viola", amp=dict(a=45, d=66, s=95, r=62), fine=7, level=60),
       fx(chorus="Ensemble", cmix=0.5, rev=0.3, decay=3.0, lofi=(12.0, 30000.0, 10000.0)))


# ------------------------------------------------------------ output


def slug(name: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


class ProgramError(Exception):
    pass


def assign_programs(names: list[str], fixed: list[str]) -> list[str]:
    """Program order: the fixed list, then new presets in recipe order.
    A fixed preset that no longer exists is an error -- its number is taken."""
    twice = sorted({n for n in fixed if fixed.count(n) > 1})
    if twice:
        raise ProgramError(f"programs.json lists presets twice: {twice}")
    present = set(names)
    gone = [n for n in fixed if n not in present]
    if gone:
        raise ProgramError(f"presets with a fixed program number are missing: {gone}; "
                           "removing or renaming one changes what songs select (edit programs.json "
                           "deliberately if that is intended)")
    known = set(fixed)
    return list(fixed) + [n for n in names if n not in known]


def check_programs(old: list[str], new: list[str], renames: dict[str, str] | None = None) -> list[str]:
    """Problems if `new` does not keep every number of `old` (a recorded
    rename old -> new counts as the same preset)."""
    renames = renames or {}
    problems = []
    for i, o in enumerate(old):
        now = new[i] if i < len(new) else None
        if now != renames.get(o, o):
            problems.append(f"program {i}: was {o!r}, is {now!r}")
    return problems


def legacy_order(preset_dir: Path) -> list[str]:
    """Program order of releases before fixed numbers: Init, then category, then name."""
    items = []
    for f in preset_dir.glob("*.json"):
        j = json.loads(f.read_text())
        items.append((j["name"] != "Init", j.get("category", ""), j["name"]))
    if not items:
        raise ProgramError(f"no presets in {preset_dir}")
    return [name for *_, name in sorted(items)]


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("out_dir", type=Path, nargs="?")
    ap.add_argument("--levels", type=Path, help="loudness report from dd500_render")
    ap.add_argument("--check-programs", type=Path, metavar="OLD",
                    help="programs.json or assets/presets folder of an earlier release")
    a = ap.parse_args(argv)

    if a.check_programs:
        if a.out_dir is not None or a.levels:
            ap.error("--check-programs takes no OUT_DIR or --levels")
        try:
            old = legacy_order(a.check_programs) if a.check_programs.is_dir() else json.loads(a.check_programs.read_text())
        except (OSError, ValueError, ProgramError) as e:
            print(f"error: cannot read {a.check_programs}: {e}", file=sys.stderr)
            return 2
        renames = json.loads(RENAMES_FILE.read_text()) if RENAMES_FILE.exists() else {}
        problems = check_programs(old, json.loads(PROGRAMS_FILE.read_text()), renames)
        for p in problems:
            print(f"error: {p}", file=sys.stderr)
        print("program numbers: " + ("changed" if problems else "stable"))
        return 1 if problems else 0
    if a.out_dir is None:
        ap.error("OUT_DIR is required")

    names = [name for _, name, _ in PRESETS]
    if len(names) != len(set(names)):
        print("error: duplicate preset names", file=sys.stderr)
        return 1
    if unknown := sorted((VINTAGE | set(WARMTH)) - set(names)):
        print(f"error: character policy names no preset: {unknown}", file=sys.stderr)
        return 1

    fixed: list[str] = json.loads(PROGRAMS_FILE.read_text()) if PROGRAMS_FILE.exists() else []
    try:
        order = assign_programs(names, fixed)
    except ProgramError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    if order != fixed:
        PROGRAMS_FILE.write_text(json.dumps(order, indent=2) + "\n")
    program = {name: i for i, name in enumerate(order)}

    levels: dict[str, float] = json.loads(LEVELS_FILE.read_text()) if LEVELS_FILE.exists() else {}
    if a.levels:
        report = json.loads(a.levels.read_text())
        for e in report["presets"]:
            if e["name"] == "Init":
                continue
            # The report was rendered with the patch level the presets had then.
            # Move towards the loudness target, but never past the true-peak
            # ceiling: percussive sounds have a high crest factor.
            current = e.get("patch_level_db", 0.0)
            # The ceiling holds for the true (inter-sample) peak of typical
            # playing; harder playing is caught by the safety limiter.
            peak = max(e["peak_db"], e.get("true_peak_db", e["peak_db"]))
            gain = min(TARGET_LUFS - e["lufs"], PEAK_CEILING_DB - peak)
            levels[e["name"]] = round(max(LEVEL_MIN, min(LEVEL_MAX, current + gain)), 1)
        current = {name for _, name, _ in PRESETS}
        levels = {k: v for k, v in levels.items() if k in current}   # drop renamed / removed presets
        LEVELS_FILE.write_text(json.dumps(dict(sorted(levels.items())), indent=2) + "\n")

    a.out_dir.mkdir(parents=True, exist_ok=True)
    keep = set()
    for category, name, params in PRESETS:
        params = dict(params)
        if name in levels:
            params["patchLevel"] = levels[name]
        file = a.out_dir / f"{slug(name)}.json"
        keep.add(file.name)
        file.write_text(json.dumps({"format": "donald-d500-preset", "version": 1, "name": name,
                                    "category": category, "program": program[name], "params": params},
                                   indent=2) + "\n")
    for p in sorted(a.out_dir.glob("*.json")):
        if p.name not in keep:
            print(f"note: {p.name} is not generated by this script", file=sys.stderr)
    print(f"wrote {len(PRESETS)} presets to {a.out_dir}" + (" with levels" if levels else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
