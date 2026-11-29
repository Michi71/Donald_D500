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
if files=$(find . -path ./build -prune -o -path ./.git -prune -o -path './build-*' -prune -o \
        \( -iname '*.bin' -o -iname '*.syx' -o -iname 'ab_*_ref.wav' -o -iname '*d50*pcm*' \
           -o -iname 'Roland*' -o -iname 'PND50*' \) -print); [ -n "$files" ]; then
    echo "FAIL: forbidden files present:"
    echo "$files"
    fail=1
fi

# 3. Every shipped sample needs a manifest.
if find assets/samples -type f \( -iname '*.wav' -o -iname '*.flac' -o -iname '*.aif*' \) 2>/dev/null | grep -q .; then
    if [ ! -f assets/samples/manifest.json ]; then
        echo "FAIL: samples present but assets/samples/manifest.json is missing"
        fail=1
    fi
fi

[ $fail -eq 0 ] && echo "provenance: ok"
exit $fail
