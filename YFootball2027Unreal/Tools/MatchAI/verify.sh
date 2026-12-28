#!/bin/bash
# From the project root. This script does not start UE, write a save or contact a server.
set -euo pipefail
tools=YFootball2027Unreal/Tools/MatchAI
src=YFootball2027Unreal/Source/YFootball2027Unreal
archive=model/studio/reports/match_ai44/initial
# Keep the signed-off standalone footage and its matched test records intact.
out=${YF_REPORT:-model/studio/reports/match_ai44_local}
mode=${1:-quick}
out=${out%/}
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
mkdir -p "$out/checks"
printf 'MatchAI %s  %s\n' "$mode" "$out"
# Build the observer and its replays against one snapshot. A second
# workstation task may publish a goal or clock update during a long batch.
if [ "$mode" != regression ];then
    input=$src
    if [ -n "${YF_AI_INPUT:-}" ];then input=$YF_AI_INPUT;fi
    mkdir -p "$build/snapshot"
    cp -R "$input/SimCore" "$build/snapshot/SimCore"
    src="$build/snapshot"
    (cd "$src"; shasum -a 256 SimCore/*) >"$out/checks/$mode-source.sha256"
fi
# Replaying a published snapshot must not silently pick up a later club roster.
squad="$out/rosters.txt"
if [ "$mode" = regression ];then
    squad="$build/rosters.txt"
    python3 "$tools/fixtures.py" "$squad"
elif [ -n "${YF_AI_INPUT:-}" ] && [ -s "$input/rosters.txt" ];then
    if ! cmp -s "$input/rosters.txt" "$squad";then cp "$input/rosters.txt" "$squad";fi
else
    python3 "$tools/fixtures.py" "$squad"
fi
compile(){
    clang++ -std=c++20 -O2 -Wall -Wextra -Wshadow "$@"
}
compile -I"$src" "$tools/scenarios.cpp" -o "$build/scenarios"
if [ "$mode" = regression ];then
    "$build/scenarios" "$squad" | tee "$out/checks/live-scenarios.log"
else
    "$build/scenarios" "$squad" | tee "$out/checks/scenarios.log"
fi
if [ "$mode" = report ] || [ "$mode" = batch ] || [ "$mode" = quick ];then
    compile -I"$src" "$tools/benchmark.cpp" "$src/SimCore/SimMatchCore.cpp" -o "$build/match"
fi
observe(){
    "$build/match" "$out/rosters.txt" "$1" "$2" "${3:-6}" >"$out/$1.csv" 2>"$out/$1.time" || {
        tail -4 "$out/$1.time"; return 1;
    }
    cat "$out/$1.time"
    python3 "$tools/show.py" "$out/$1.csv"
}
if [ "$mode" = quick ];then
    observe smoke 4
    exit
fi
if [ "$mode" = report ] || [ "$mode" = batch ];then
    observe current 48
    observe styles 24
    observe matrix 12
    observe levels 12
    observe knobs 16
    observe league 48
    observe standard 8 8
    observe long 4 15
    # Compile the same observer against the immutable pre-change snapshot.
    clang++ -std=c++20 -O2 -DYF_BASELINE -I"$archive" "$tools/benchmark.cpp" "$archive/SimCore/SimMatchCore.cpp" -o "$build/legacy"
    "$build/legacy" "$out/rosters.txt" current 48 6 >"$out/legacy.csv" 2>"$out/legacy.time"
    python3 "$tools/show.py" "$out/legacy.csv"
    # Separate the small strike-pose compatibility edit in the shared project
    # from the effect of switching the decision and possession code.
    mkdir -p "$build/matched"
    cp -R "$archive/SimCore" "$build/matched/"
    # This is the last pre-timing strike implementation compatible with
    # the old profile. The current one requires new stance and clearance data.
    cp model/studio/reports/match_ai44/history/lane/tested/SimCore/StrikeDelivery.inl "$build/matched/SimCore/"
    clang++ -std=c++20 -O2 -DYF_BASELINE -I"$build/matched" "$tools/benchmark.cpp" "$build/matched/SimCore/SimMatchCore.cpp" -o "$build/matched0"
    "$build/matched0" "$out/rosters.txt" current 48 6 >"$out/matched.csv" 2>"$out/matched.time"
    python3 "$tools/check.py" "$out"
elif [ "$mode" = flow ];then
    mkdir -p "$build/before"
    cp -R "$src/SimCore" "$build/before/"
    # Isolate only the assignment rules. Leave the clock and the new
    # acceleration, ball physics and striking model equal in both versions.
    # The entire historical file predates reception, clock and restart
    # support. Substitute AssignShape only, keeping today's helpers and API.
    python3 - "$build/before/SimCore/TeamShape.inl" <<'PY'
from pathlib import Path
import sys
file = Path(sys.argv[1])
current = file.read_text()
old = Path('model/studio/reports/match_ai44/continuity/before/SimCore/TeamShape.inl').read_text()
begin = 'void FSimMatchWorld::AssignShape('
end = 'void FSimMatchWorld::MoveToTask('
for text in (current, old):
    assert text.count(begin) == 1 and text.count(end) == 1 and text.index(begin) < text.index(end)
file.write_text(current[:current.index(begin)] + old[old.index(begin):old.index(end)] + current[current.index(end):])
PY
    for version in before after;do
        base=$src
        if [ "$version" = before ];then base="$build/before";fi
        compile -I"$base" "$tools/flow.cpp" "$base/SimCore/SimMatchCore.cpp" -o "$build/flow"
        "$build/flow" "$out/rosters.txt" 10 >"$out/checks/flow-$version.csv"
    done
    python3 "$tools/check.py" "$out" flow
elif [ "$mode" = outlets ];then
    # Keep goal-net, strike and other shared changes equal on the two sides.
    mkdir -p "$build/standard"
    cp -R "$src/SimCore" "$build/standard/"
    python3 - "$build/standard/SimCore/TeamShape.inl" <<'PY'
from pathlib import Path
import sys
old=Path('model/studio/reports/match_ai44/standard_game/tested/SimCore/TeamShape.inl').read_text()
file=Path(sys.argv[1])
new=file.read_text()
end='    static float Facing('
file.write_text(new[:new.index('    // For a rolling pass,')] +
                old[old.index('    // Evaluate perpendicular arrival'):old.index(end)] +
                new[new.index(end):])
PY
    for version in standard current;do
        base=$src
        if [ "$version" = standard ]; then base="$build/standard"; fi
        compile -I"$base" "$tools/outlets.cpp" "$base/SimCore/SimMatchCore.cpp" -o "$build/outlets"
        "$build/outlets" "$out/rosters.txt" 48 >"$out/checks/outlets-$version.csv"
    done
    python3 "$tools/check.py" "$out" outlets
elif [ "$mode" = transitions ];then
    compile -I"$src" "$tools/transitions.cpp" "$src/SimCore/SimMatchCore.cpp" -o "$build/transitions"
    for minutes in 8 10;do
        tag=transitions
        timing=timing
        if [ "$minutes" = 10 ];then tag=regular;timing=timing10;fi
        echo "Checking $minutes minutes"
        "$build/transitions" "$out/rosters.txt" 100 "$minutes" >"$out/checks/$tag.csv" 2>"$out/checks/$timing.log" || {
            cat "$out/checks/$timing.log"
            exit 1
        }
        cat "$out/checks/$timing.log"
        python3 "$tools/check.py" "$out" "$tag"
    done
elif [ "$mode" = forecast ];then
    compile -I"$src" "$tools/forecast.cpp" "$src/SimCore/SimMatchCore.cpp" -o "$build/forecast"
    "$build/forecast" "$out/rosters.txt" 108 >"$out/checks/forecast.csv"
    python3 "$tools/check.py" "$out" forecast
elif [ "$mode" = pressure ];then
    mkdir -p "$out/checks/keeper"
    trace="$out/checks/keeper/trace.csv"
    echo 'seed,duration,team,lastHeld,firstControl,footTicks,action,receiver,freed,flightTicks,player,range,danger' >"$trace"
    for version in first current; do
        base=$src
        if [ "$version" = first ]; then base=model/studio/reports/match_ai44/first_game; fi
        compile -I"$base" "$tools/pressure.cpp" "$base/SimCore/SimMatchCore.cpp" -o "$build/pressure"
        dest=/dev/null
        if [ "$version" = current ];then dest="$trace";fi
        "$build/pressure" "$out/rosters.txt" 96 2 short "$dest" >"$out/checks/short-$version.csv"
        "$build/pressure" "$out/rosters.txt" 96 6 mixed "$dest" >"$out/checks/mixed-$version.csv"
    done
    python3 "$tools/check.py" "$out" pressure
elif [ "$mode" = regression ];then
    YF_REPORT="$out/checks" bash YFootball2027Unreal/Tools/Player32/tests32.sh
    clang++ -std=c++20 -O2 -I"$src" YFootball2027Unreal/Tools/PlayerPerformance/accuracy.cpp -o "$build/accuracy"
    "$build/accuracy" >"$out/checks/accuracy.log"
    echo "accuracy passed"
elif [ "$mode" != replay ];then
    echo "expected quick, batch, report, replay, flow, outlets, transitions, forecast, pressure or regression" >&2
    exit 2
fi
if [ "$mode" = report ] || [ "$mode" = replay ] || [ "$mode" = batch ];then
    mkdir -p "$out/frames"
    compile -I"$src" "$tools/replay.cpp" "$src/SimCore/SimMatchCore.cpp" -o "$build/replay"
    for v in 0 1 2 3;do
        "$build/replay" "$out/rosters.txt" 2027 "$v" >"$out/frames/v$v.txt"
    done
    "$build/replay" "$out/rosters.txt" 2027 4 "$out/frames/profiles.txt" >"$out/frames/v4.txt"
    clang++ -std=c++20 -O2 -DYF_BASELINE -I"$archive" -I"$src" "$tools/replay.cpp" "$archive/SimCore/SimMatchCore.cpp" -o "$build/replay0"
    "$build/replay0" "$out/rosters.txt" 2027 4 >"$out/frames/old.txt"
    if [ "$mode" != batch ];then python3 "$tools/gallery.py" "$out"; fi
fi
