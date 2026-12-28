#!/bin/bash
# Run under Tools/PlayerPerformance/serial.sh from the project root.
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
(cd "$build"; shasum -a 256 SimCore/*) >"$out/current.sha256"
cp "$ref/before/rosters.txt" "$build/"
cmp "$archive/rosters.txt" "$build/rosters.txt"
clang++ -std=c++20 -Wall -Wextra -Wshadow -O2 -I"$archive" -DYF_TRANSITION_REVIEW \
    "$t/transition_review.cpp" "$archive/SimCore/SimMatchCore.cpp" -o "$build/replay"
"$build/replay" "$build/rosters.txt" "$ref/before/checks/forecast.csv" main "$out/long.csv" "$out/tracks.csv" >"$out/paired.csv"
"$build/replay" "$build/rosters.txt" "$ref/base/hold.csv" holdout "$out/long_hold.csv" >"$out/paired_hold.csv"
YF_REPORT="$out/after" YF_AI_INPUT="$build" bash "$t/verify.sh" forecast
clang++ -std=c++20 -O2 -I"$build" "$t/forecast.cpp" "$build/SimCore/SimMatchCore.cpp" -o "$build/forecast"
"$build/forecast" "$build/rosters.txt" 24 holdout >"$out/after/hold.csv"
python3 "$t/transition_report.py" "$out"

# Independently replay the actual live reads using the current time base.
# The branch must reproduce its own first call and its exact settled winner
# and tick, even when changed play produces a different number of windows.
clang++ -std=c++20 -Wall -Wextra -Wshadow -O2 -I"$build" -DYF_TRANSITION_REVIEW \
    "$t/transition_review.cpp" "$build/SimCore/SimMatchCore.cpp" -o "$build/current"
"$build/current" "$build/rosters.txt" "$out/after/checks/forecast.csv" live "$out/after/long.csv" >"$out/after/windows.csv"
"$build/current" "$build/rosters.txt" "$out/after/hold.csv" live-holdout "$out/after/long_hold.csv" >"$out/after/windows_hold.csv"
python3 - "$out/after" <<'PY_LIVE'
import csv, json, sys
from pathlib import Path
root = Path(sys.argv[1])
def rows(file):
    with (root / file).open() as stream:
        yield from csv.DictReader(stream)
for tag, file in (("", "checks/forecast.csv"), ("_hold", "hold.csv")):
    expected = {(r['seed'],r['signal']):(int(r['closed'])-int(r['signal']),r['call'],r['winner'])
                for r in rows(file) if r['kind']=='ground' and '-1' not in (r['call'],r['winner'])}
    assert expected
    short = list(rows(f"windows{tag}.csv"))
    long = list(rows(f"long{tag}.csv"))
    seen = {}
    for r in short + long:
        key = r['key'],r['signal']
        assert key not in seen
        seen[key] = (int(r['delay']),r.get('adjusted',r.get('call')),r['refWinner'])
        if 'winner' in r:
            assert r['winner']==r['refWinner'] and int(r['delay'])<15
        else:
            assert r['original']==r['adjusted'] and int(r['delay'])>=15
    assert expected == seen
    record = dict(short=len(short),long=len(long),aligned=len(seen),
                  shortHits=sum(r['call']==r['winner'] for r in short),
                  shortBack=sum(int(r['back'])>=3 for r in short),
                  fixedTurn=sum(int(r['fixedTurn'])>0 for r in short))
    print("Current ground events",file,record)
    (root/f"alignment{tag}.json").write_text(json.dumps(record,indent=2)+"\n")
PY_LIVE
