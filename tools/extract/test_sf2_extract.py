# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""Tests for sf2_extract.py against a synthetic SoundFont built here.

Run: python3 -m unittest discover -s tools/extract
"""
from __future__ import annotations

import json
import math
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sf2_extract as sx  # noqa: E402

RATE = 32000


def _chunk(cid: bytes, body: bytes) -> bytes:
    return cid + struct.pack("<I", len(body)) + body + (b"\0" if len(body) & 1 else b"")


def _list(kind: bytes, *chunks: bytes) -> bytes:
    return _chunk(b"LIST", kind + b"".join(chunks))


def build_sf2(path: Path, pitch_correction: int = 0, coarse: int = 0, fine: int = 0) -> dict:
    """One preset (bank 0, program 5) -> one instrument -> one looped sample:
    200 frames of silence, then a 1 kHz sine with a loop over 50 periods."""
    silence = [0] * 200
    body = [int(20000 * math.sin(2 * math.pi * 1000 * i / RATE)) for i in range(3200)]
    data = silence + body
    smpl = struct.pack(f"<{len(data)}h", *data) + b"\0" * 92   # 46 zero frames tail
    loop_start, loop_end = 200 + 1600, 200 + 3200

    phdr = struct.pack("<20sHHHIII", b"TestPreset", 5, 0, 0, 0, 0, 0) + \
        struct.pack("<20sHHHIII", b"EOP", 0, 0, 1, 0, 0, 0)
    pbag = struct.pack("<HH", 0, 0) + struct.pack("<HH", 1, 0)
    pgen = struct.pack("<HH", sx.GEN_INSTRUMENT, 0) + struct.pack("<HH", 0, 0)
    inst = struct.pack("<20sH", b"TestInst", 0) + struct.pack("<20sH", b"EOI", 1)
    tune = struct.pack("<Hh", sx.GEN_COARSE_TUNE, coarse) + struct.pack("<Hh", sx.GEN_FINE_TUNE, fine)
    ibag = struct.pack("<HH", 0, 0) + struct.pack("<HH", 5, 0)
    igen = struct.pack("<HH", sx.GEN_KEY_RANGE, 0 | (127 << 8)) + \
        struct.pack("<HH", sx.GEN_SAMPLE_MODES, 1) + tune + \
        struct.pack("<HH", sx.GEN_SAMPLE_ID, 0) + struct.pack("<HH", 0, 0)
    shdr = struct.pack("<20sIIIIIBbHH", b"Sine1k", 0, len(data), loop_start, loop_end,
                       RATE, 83, pitch_correction, 0, 1) + \
        struct.pack("<20sIIIIIBbHH", b"EOS", 0, 0, 0, 0, 0, 0, 0, 0, 0)
    pdta = _list(b"pdta", _chunk(b"phdr", phdr), _chunk(b"pbag", pbag),
                 _chunk(b"pmod", b"\0" * 10), _chunk(b"pgen", pgen), _chunk(b"inst", inst),
                 _chunk(b"ibag", ibag), _chunk(b"imod", b"\0" * 10), _chunk(b"igen", igen),
                 _chunk(b"shdr", shdr))
    riff = b"sfbk" + _list(b"INFO", _chunk(b"ifil", struct.pack("<HH", 2, 1))) + \
        _list(b"sdta", _chunk(b"smpl", smpl)) + pdta
    path.write_bytes(b"RIFF" + struct.pack("<I", len(riff)) + riff)
    return {"loop_start": loop_start, "loop_end": loop_end, "onset": 200}


def read_wav(path: Path) -> dict:
    data = path.read_bytes()
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE"
    out: dict = {}
    off = 12
    while off + 8 <= len(data):
        cid, size = struct.unpack_from("<4sI", data, off)
        body = data[off + 8:off + 8 + size]
        if cid == b"fmt ":
            out["fmt"] = struct.unpack_from("<HHIIHH", body)
        elif cid == b"smpl":
            head = struct.unpack_from("<IIIIIIIII", body)
            out["unity"], out["fraction"], out["nloops"] = head[3], head[4], head[7]
            if head[7]:
                lp = struct.unpack_from("<IIIIII", body, 36)
                out["loop"] = (lp[2], lp[3])
        elif cid == b"data":
            out["frames"] = [int.from_bytes(body[i:i + 3], "little", signed=True)
                             for i in range(0, len(body), 3)]
        off += 8 + size + (size & 1)
    return out


class ExtractTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def job(self, samples: list[dict], **font) -> Path:
        f = {"path": "test.sf2", "license": "CC0-1.0", "attribution": "synthetic test font"}
        f.update(font)
        p = self.dir / "job.json"
        p.write_text(json.dumps({"fonts": {"t": f}, "samples": samples}))
        return p

    def test_parse_and_resolve(self) -> None:
        build_sf2(self.dir / "test.sf2")
        sf = sx.parse_sf2(self.dir / "test.sf2")
        self.assertEqual(len(sf.presets), 1)
        r = sx.resolve(sf, 0, 5, 60)
        self.assertEqual(r.sample.name, "Sine1k")
        self.assertEqual(r.root_key, 83)
        self.assertTrue(r.looped)
        with self.assertRaises(sx.Sf2Error):
            sx.resolve(sf, 0, 6, 60)

    def test_loop_extraction(self) -> None:
        info = build_sf2(self.dir / "test.sf2")
        m = sx.run(self.job([{"id": "l", "font": "t", "program": 5, "key": 60, "category": "loop"}]),
                   self.dir / "out")
        e = m["samples"][0]
        self.assertEqual(e["source"]["license"], "CC0-1.0")
        self.assertEqual(e["root_note"], 83)
        onset = e["extraction"]["onset_frame"]
        self.assertTrue(info["onset"] - 10 <= onset <= info["onset"])
        self.assertEqual(e["loop"], {"start": info["loop_start"] - onset, "end": info["loop_end"] - onset})
        w = read_wav(self.dir / "out" / "l.wav")
        self.assertEqual(w["fmt"], (1, 1, RATE, RATE * 3, 3, 24))
        self.assertEqual(w["unity"], 83)
        self.assertEqual(w["loop"], (e["loop"]["start"], e["loop"]["end"] - 1))
        self.assertEqual(len(w["frames"]), e["frames"])
        self.assertEqual(w["frames"][e["loop"]["start"]] >> 8,
                         int(20000 * math.sin(2 * math.pi * 1000 * (info["loop_start"] - 200) / RATE)))

    def test_attack_extraction_fades_out(self) -> None:
        build_sf2(self.dir / "test.sf2")
        m = sx.run(self.job([{"id": "a", "font": "t", "program": 5, "key": 60, "category": "attack",
                              "length_ms": 50, "fade_ms": 10}]), self.dir / "out")
        e = m["samples"][0]
        self.assertIsNone(e["loop"])
        w = read_wav(self.dir / "out" / "a.wav")
        self.assertNotIn("loop", w)
        n = len(w["frames"])
        self.assertTrue(int(0.050 * RATE) <= n <= int(0.050 * RATE) + 40)
        self.assertLessEqual(abs(w["frames"][-1]), 256)       # faded to silence
        self.assertGreater(max(abs(v) for v in w["frames"][:n // 2]), 19000 * 256)

    def test_pitch_correction_moves_the_root(self) -> None:
        build_sf2(self.dir / "test.sf2", pitch_correction=25)
        m = sx.run(self.job([{"id": "c", "font": "t", "program": 5, "key": 60, "category": "loop"}]),
                   self.dir / "out")
        self.assertAlmostEqual(m["samples"][0]["root_note"], 82.75)
        w = read_wav(self.dir / "out" / "c.wav")
        self.assertEqual(w["unity"], 82)
        self.assertAlmostEqual(w["fraction"] / 2 ** 32, 0.75, places=6)

    def test_coarse_and_fine_tune_move_the_root(self) -> None:
        # The zone plays the sample 24 semitones lower and 30 cents higher, so
        # the key the recording belongs to sits 23.7 semitones above the root.
        build_sf2(self.dir / "test.sf2", coarse=-24, fine=30)
        m = sx.run(self.job([{"id": "t", "font": "t", "program": 5, "key": 60, "category": "loop"}]),
                   self.dir / "out")
        self.assertAlmostEqual(m["samples"][0]["root_note"], 83 + 24 - 0.30)

    def test_license_is_mandatory(self) -> None:
        build_sf2(self.dir / "test.sf2")
        with self.assertRaises(sx.Sf2Error):
            sx.run(self.job([], license=""), self.dir / "out")


if __name__ == "__main__":
    unittest.main()
