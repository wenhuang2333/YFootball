#!/bin/bash
# From project root, under Tools/PlayerPerformance/serial.sh.
set -euo pipefail
out=${1:?provide a new output directory}
test ! -e "$out" || exit 2
t=YFootball2027Unreal/Tools/MatchAI
s=YFootball2027Unreal/Source/YFootball2027Unreal
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
mkdir -p "$out"
cp -R "$s/SimCore" "$build/"
cp model/studio/reports/ai_buildup51/verified/rosters.txt "$out/"
(cd "$build"; shasum -a 256 SimCore/*) > "$out/source.sha256"
clang++ -std=c++20 -O2 -Wall -Wextra -Wshadow -I"$build" "$t/coach52.cpp" "$build/SimCore/SimMatchCore.cpp" -o "$build/check"
"$build/check" "$out/rosters.txt" main 1 >"$out/sample.csv" 2>"$out/sample_events.csv"
for group in main hold; do
    count=108
    if [ "$group" = hold ]; then count=24; fi
    "$build/check" "$out/rosters.txt" "$group" "$count" replay "$out/arms_$group.csv" >"$out/$group.csv" 2>"$out/events_$group.csv"
    "$build/check" "$out/rosters.txt" "$group" "$count" bench >"$out/bench_$group.csv" 2>"$out/staff_$group.csv"
done
python3 "$t/coach_report.py" "$out"
