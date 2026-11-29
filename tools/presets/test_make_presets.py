# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
"""Tests for the fixed program numbers in make_presets.py.

Run: python3 -m unittest discover -s tools/presets
"""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_presets as mp  # noqa: E402


class ProgramNumbers(unittest.TestCase):
    def test_new_presets_are_appended(self) -> None:
        self.assertEqual(mp.assign_programs(["Init", "B", "New", "A"], ["Init", "A", "B"]),
                         ["Init", "A", "B", "New"])

    def test_a_missing_preset_is_an_error(self) -> None:
        with self.assertRaises(mp.ProgramError):
            mp.assign_programs(["Init", "A"], ["Init", "A", "B"])

    def test_check_accepts_growth_rejects_moves(self) -> None:
        self.assertEqual(mp.check_programs(["Init", "A"], ["Init", "A", "B"]), [])
        self.assertTrue(mp.check_programs(["Init", "A", "B"], ["Init", "B", "A"]))
        self.assertTrue(mp.check_programs(["Init", "A", "B"], ["Init", "A"]))

    def test_duplicates_in_the_list_are_an_error(self) -> None:
        with self.assertRaises(mp.ProgramError):
            mp.assign_programs(["Init", "A"], ["Init", "A", "A"])

    def test_a_recorded_rename_keeps_the_number(self) -> None:
        self.assertEqual(mp.check_programs(["Init", "Old"], ["Init", "New"], {"Old": "New"}), [])
        self.assertTrue(mp.check_programs(["Init", "Old"], ["Init", "New"]))

    def test_legacy_order_numbers_old_releases(self) -> None:
        with tempfile.TemporaryDirectory() as d:
            for name, cat in [("Zeta", "Bass"), ("Init", "Init"), ("Alpha", "Pads"), ("Beta", "Bass")]:
                (Path(d) / f"{name}.json").write_text(json.dumps({"name": name, "category": cat}))
            self.assertEqual(mp.legacy_order(Path(d)), ["Init", "Beta", "Zeta", "Alpha"])

    def test_the_bank_matches_programs_json(self) -> None:
        fixed = json.loads(mp.PROGRAMS_FILE.read_text())
        names = [name for _, name, _ in mp.PRESETS]
        self.assertEqual(fixed[0], "Init")
        self.assertEqual(len(fixed), len(set(fixed)))
        self.assertEqual(mp.assign_programs(names, fixed), fixed, "run make_presets.py")


if __name__ == "__main__":
    unittest.main()
