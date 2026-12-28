#!/bin/bash
# Run under PlayerPerformance/serial.sh from the project root.
set -euo pipefail
out=${1:?provide a new report directory}
test ! -e "$out" || { echo "Report already exists: $out" >&2; exit 2; }
t=YFootball2027Unreal/Tools/MatchAI
s=YFootball2027Unreal/Source/YFootball2027Unreal
ref=model/studio/reports/ai_transition48
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
mkdir -p "$out"
# Chapter 49/50 timestamps belong to a specific clock, whistle and contact model.
# Never apply them to the current match. Verify archived input separately.
archive=model/studio/reports/ai_match54/before
(cd "$archive"; shasum -a 256 -c source.sha256) >"$out/archive.log"
cp "$archive/source.sha256" "$out/archive.sha256"
cp -R "$s/SimCore" "$build/"
cp "$ref/before/rosters.txt" "$out/"
(cd "$build"; shasum -a 256 SimCore/*) >"$out/source.sha256"
for tag in paired current; do
    flags=(-O2)
    input=$build
    if [ "$tag" = paired ]; then
        flags+=(-DYF_BUILDOUT_REVIEW)
        # Only the archived tick-indexed exercise depends on the old clock.
        # Controlled style scenarios and both natural series still run live.
        if [ "${2:-}" != styles ]; then input=$archive; fi
    fi
    clang++ -std=c++20 -Wall -Wextra -Wshadow -I"$input" "${flags[@]}" \
        "$t/buildout50.cpp" "$input/SimCore/SimMatchCore.cpp" -o "$build/probe"
    if [ "${2:-}" = styles ]; then
        "$build/probe" "$out/rosters.txt" styles 1 >"$build/sample.csv"
        test -s "$build/sample.csv"
        "$build/probe" "$out/rosters.txt" styles >"$out/$tag.csv"
        continue
    fi
    if [ "$tag" = paired ]; then
        python3 "$t/buildout_report.py" "$out" --select
        "$build/probe" "$out/rosters.txt" legacy 0 "$out/added.txt" >"$out/added.csv"
    fi
    for group in main hold; do
        suffix=""
        if [ "$group" = hold ]; then suffix="_hold"; fi
        if [ "$tag" = current ]; then
            YF_COACH_TRACE="$out/$group-trace.csv" "$build/probe" "$out/rosters.txt" "$group" >"$out/$tag$suffix.csv"
        else
            "$build/probe" "$out/rosters.txt" "$group" >"$out/$tag$suffix.csv"
        fi
    done
done
python3 "$t/buildout_report.py" "$out" "${2:-}"

if [ "${2:-}" != styles ]; then python3 "$t/coach_trace.py" "$out"; fi
