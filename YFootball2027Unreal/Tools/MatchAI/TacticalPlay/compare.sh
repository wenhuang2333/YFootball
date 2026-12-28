#!/bin/bash
# Project root, under Tools/PlayerPerformance/serial.sh. No editor and no saved game.
# Arguments: unused report folder, old source root, current source root, pairs, seed offset.
set -euo pipefail
match=YFootball2027Unreal/Tools/MatchAI
here=$(cd "$(dirname "$0")"; pwd)
published=model/studio/reports/ai_match54/verified
out=${1:?A new output folder is required}
before=${2:-$published/before}
after=${3:-YFootball2027Unreal/Source/YFootball2027Unreal}
pairs=${4:-96}
offset=${5:-19000000}
[[ "$pairs" =~ ^[1-9][0-9]*$ && "$offset" =~ ^[0-9]+$ && "$pairs" -le 500 && "$offset" -lt 900000000 ]]
test -f "$before/SimCore/SimMatchCore.cpp"
test -f "$after/SimCore/SimMatchCore.cpp"
test ! -e "$out" || { echo "Refusing to overwrite $out"; exit 2; }
mkdir -p "$out"/{tools,frames,before,after}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp -R "$before/SimCore" "$out/before/"
cp -R "$after/SimCore" "$out/after/"
cp "$match/Fixtures.h" "$match/ForecastFixture.h" "$out/"
for name in footballPrinciples.cpp restarts54.cpp matchObserver.cpp Sequences.h Pursuit.h segments.cpp review.py review.html test_review.py compare.sh; do
    cp "$here/$name" "$out/tools/"
done
if [[ -s "$after/rosters.txt" ]]; then
    cp "$after/rosters.txt" "$out/rosters.txt"
elif [[ -s "$before/../rosters.txt" ]]; then
    cp "$before/../rosters.txt" "$out/rosters.txt"
else
    python3 "$match/fixtures.py" "$out/rosters.txt"
fi
(
    cd "$out"
    shasum -a 256 {before,after}/SimCore/* tools/* *.h rosters.txt >inputs.sha256
    clang++ --version >compiler.txt
    python3 --version >>compiler.txt
    printf 'pairs=%s\noffset=%s\n' "$pairs" "$offset" >>compiler.txt
)
compile(){
    local snapshot=$1
    shift
    clang++ -O2 -std=c++20 -Werror -Wall -Wextra -Wshadow -I"$out/$snapshot" -I"$out" "$@"
}
obs="$out/tools"
squad="$out/rosters.txt"
compile after "$obs/footballPrinciples.cpp" -o "$tmp/check"
"$tmp/check" "$squad" >"$out/principles.log"
tail -1 "$out/principles.log"
compile after "$obs/restarts54.cpp" -o "$tmp/situations"
"$tmp/situations" "$squad" 1 >"$out/restart-sample.csv"
"$tmp/situations" "$squad" 160 >"$out/restarts.csv"
for version in before after;do
    echo "Testing $version"
    mkdir "$out/$version/sample"
    compile "$version" "$obs/matchObserver.cpp" "$out/$version/SimCore/SimMatchCore.cpp" -o "$tmp/observe"
    "$tmp/observe" "$squad" "$out/$version/sample" 1 "$offset" 10 | tee "$out/$version/sample.time"
    "$tmp/observe" "$squad" "$out/$version" "$pairs" "$offset" 10 | tee "$out/$version/series.time"
done
python3 "$obs/review.py" "$out" select --pairs "$pairs" --offset "$offset" >"$out/validation.log"
tail -1 "$out/validation.log"
compile after "$obs/segments.cpp" "$out/after/SimCore/SimMatchCore.cpp" -o "$tmp/extract"
"$tmp/extract" "$squad" "$out/selection.txt" "$offset" "$out/frames" >"$out/clips.log"
python3 "$obs/review.py" "$out" render
(cd "$out"; shasum -a 256 -c inputs.sha256 >checksum.log)
