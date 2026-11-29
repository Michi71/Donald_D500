#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
# check_provenance.sh -- fails if ROM-derived material or Roland captures
# could have entered the tree. Policy: docs/PROVENANCE.md.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
fail=0

scan_dirs=()
for d in engine plugin tests tools assets presets; do [ -d "$d" ] && scan_dirs+=("$d"); done

# 1. Comments or code that cite ROM / firmware / Roland's plug-in as a source.
pattern='IC2[59]|IC30|EPROM|mask ROM|uPD78312|BQ3|D-05 firmware|D-50 VST|Roland.s (D-50 )?VST|kEnvLaw|kPortaRate|kPModCurve|kTvaBiasCurve|kLfoRateInc'
if hits=$(grep -rnIE "$pattern" "${scan_dirs[@]}" --exclude=check_provenance.sh 2>/dev/null); [ -n "$hits" ]; then
    echo "FAIL: ROM / firmware / plug-in references found:"
    echo "$hits"
    fail=1
fi

# 2. Forbidden file types and known ROM / capture file names, tracked or not.
# Build output and the third-party submodules (JUCE, Pamplejuce helpers, CLAP) are not ours.
if files=$(find . \( -path ./build -o -path ./Builds -o -path './build-*' -o -path ./.git \
                   -o -path ./JUCE -o -path ./cmake -o -path ./modules \) -prune -o \
        \( -iname '*.bin' -o -iname '*.syx' -o -iname 'ab_*_ref.wav' -o -iname '*d50*pcm*' \
           -o -iname 'Roland*' -o -iname 'PND50*' \) -print); [ -n "$files" ]; then
    echo "FAIL: forbidden files present:"
    echo "$files"
    fail=1
fi

# 3. Every shipped sample is listed, with license and attribution, in the
#    manifest.json of its own folder.
if [ -d assets/samples ]; then
    if ! out=$(python3 -I - assets/samples <<'PY'
import json, pathlib, sys
root = pathlib.Path(sys.argv[1])
bad = []
audio = {".wav", ".flac", ".aif", ".aiff"}
for d in sorted({f.parent for f in root.rglob("*") if f.suffix.lower() in audio}):
    m = d / "manifest.json"
    if not m.is_file():
        bad.append(f"{d}: no manifest.json")
        continue
    entries = json.loads(m.read_text()).get("samples", [])
    listed = {e.get("file") for e in entries}
    for e in entries:
        src = e.get("source", {})
        if not src.get("license") or not src.get("attribution"):
            bad.append(f"{m}: '{e.get('id')}' lacks license or attribution")
    for f in sorted(d.iterdir()):
        if f.suffix.lower() in audio and f.name not in listed:
            bad.append(f"{f}: not in manifest")
print("\n".join(bad))
sys.exit(1 if bad else 0)
PY
    ); then
        echo "FAIL: sample provenance:"
        echo "$out"
        fail=1
    fi
fi

[ $fail -eq 0 ] && echo "provenance: ok"
exit $fail
