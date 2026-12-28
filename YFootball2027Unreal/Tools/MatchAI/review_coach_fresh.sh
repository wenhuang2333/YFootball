#!/bin/bash
# New 10-minute pairs. Both versions share the observer and the starting rosters.
set -euo pipefail
out=${1:?provide a new output directory}
test ! -e "$out" || exit 2
t=YFootball2027Unreal/Tools/MatchAI
s=YFootball2027Unreal/Source/YFootball2027Unreal
ref=model/studio/reports/ai_coach52/verified
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
mkdir -p "$out" "$build/previous" "$build/current"
unzip -q model/studio/reports/ai_coach53/rollback.zip "$s/SimCore/*" -d "$build"
mv "$build/$s/SimCore" "$build/previous/"
(cd "$build/previous"; shasum -a 256 SimCore/*) | cmp - "$ref/source.sha256"
cp -R "$s/SimCore" "$build/current/"
for tag in previous current; do
    (cd "$build/$tag"; shasum -a 256 SimCore/*) >"$out/$tag.sha256"
    clang++ -O2 -std=c++20 -Wall -Wextra -Wshadow -I"$build/$tag" "$t/buildout50.cpp" \
        "$build/$tag/SimCore/SimMatchCore.cpp" -o "$build/probe"
    "$build/probe" "$ref/rosters.txt" fresh 1 >"$out/$tag-sample.csv"
    YF_COACH_TRACE="$out/$tag-trace.csv" "$build/probe" "$ref/rosters.txt" fresh 48 >"$out/$tag.csv"
done
python3 "$t/coach_trace.py" "$out" fresh

# Chapter 49/50 timestamps belong to a specific clock, whistle and contact model.
# Never apply them to the current match. Verify archived input separately.
archive=model/studio/reports/ai_match54/before
(cd "$archive"; shasum -a 256 -c source.sha256) >"$out/archive.log"
cp "$archive/source.sha256" "$out/archive.sha256"
# All fresh current games above use today's solver. Only the byte-level
# chapter 51 check uses the last engine with that exact clock and laws.
clang++ -O2 -std=c++20 -Wall -Wextra -Wshadow -I"$archive" "$t/buildout50.cpp" \
    "$archive/SimCore/SimMatchCore.cpp" -o "$build/archived"
for tag in main hold; do
    suffix=""
    if [ "$tag" = hold ]; then suffix=_hold; fi
    "$build/archived" "$ref/rosters.txt" "base-$tag" >"$build/$tag.csv"
    cmp "$build/$tag.csv" "model/studio/reports/ai_buildup51/verified/current$suffix.csv"
    echo "Chapter 51 $tag identical ($(wc -l <"$build/$tag.csv") lines including header)"
done
