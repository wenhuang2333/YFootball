#!/bin/bash
set -eu
u=YFootball2027Unreal
r=${YF_REPORT:-model/studio/reports/ue_person33/checks}
mkdir -p "$r"
testdir=$(mktemp -d)
trap 'rm -f "$testdir/test"; rmdir "$testdir"' EXIT
for f in flight20 contact21 feedback23 keeper24 duel25 shootout27 training42 skills32 season33;do
    src=tests/simcore/$f.cpp
    case "$f" in skills32|season33) src="$u/Tools/Player32/$f.cpp";; esac
    clang++ -std=c++20 -I"$u/Source/YFootball2027Unreal" "$src" -o "$testdir/test"
    "$testdir/test" > "$r/$f.log" 2>&1
    echo "$f passed"
done
