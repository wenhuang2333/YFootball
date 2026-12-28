#!/bin/bash
# From the project root under Tools/PlayerPerformance/serial.sh.
# Usage: areaStudy.sh NEW_REPORT BEFORE AFTER [PAIRS] [OFFSET] [grid|dev]
set -euo pipefail
tool=YFootball2027Unreal/Tools/MatchAI
here=$(cd "$(dirname "$0")";pwd)
out=${1:?new report}
before=${2:?reference code}
after=${3:?candidate code}
count=${4:-150}
offset=${5:-68000000}
mode=${6:-grid}
[[ "$count" =~ ^[1-9][0-9]*$ && "$count" -le 500 && "$count" -ge 2 ]]
[[ "$offset" =~ ^[1-9][0-9]*$ && "$offset" -lt 900000000 ]]
case "$mode" in
 grid) extract=(-DYF_AREA_GRID); analysis=() ;;
 dev) extract=(); analysis=(--dev) ;;
 *) exit 2 ;;
esac
test ! -e "$out" || { echo "$out already exists"; exit 2; }
mkdir -p "$out"/{before,after,tools,frames}
cp -R "$before"/SimCore "$out/before/"
cp -R "$after"/SimCore "$out/after/"
cp "$tool"/{Fixtures,ForecastFixture}.h "$out/"
cp "$here"/{areaCases.cpp,BoxFixture.h,areaStudy.cpp,areaStudy.sh,areaReview.py,areaReview.html,segments.cpp,test_area.py,metricCases.py} "$out/tools/"
if [[ -s "$before/rosters.txt" ]];then
    cp "$before/rosters.txt" "$out/"
elif [[ -s "$before/../rosters.txt" ]];then
    cp "$before/../rosters.txt" "$out/"
else
    python3 "$tool/fixtures.py" "$out/rosters.txt"
fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
(
    cd "$out"
    shasum -a 256 {before,after}/SimCore/* tools/* *.h rosters.txt > inputs.sha256
    clang++ --version > compiler.txt
    printf 'pairs=%s\noffset=%s\nmode=%s\n' "$count" "$offset" "$mode" >> compiler.txt
)
compile(){
    local name=$1
    shift
    clang++ -O2 -std=c++20 -Wall -Wextra -Wshadow -Werror -I"$out/$name" -I"$out" "$@"
}
python3 -B "$out/tools/metricCases.py" | tee "$out/metric-cases.log"
compile after "$out/tools/areaCases.cpp" -o "$tmp/areaCases"
"$tmp/areaCases" "$out/rosters.txt" | tee "$out/cases.log"
for v in before after;do
    compile "$v" "$out/tools/areaStudy.cpp" "$out/$v/SimCore/SimMatchCore.cpp" -o "$tmp/study"
    mkdir "$out/$v/sample"
    "$tmp/study" "$out/rosters.txt" "$out/$v/sample" 1 "$offset" "$mode"
    "$tmp/study" "$out/rosters.txt" "$out/$v" "$count" "$offset" "$mode"
done
python3 -B "$out/tools/areaReview.py" "$out" analyze --pairs "$count" --offset "$offset" ${analysis[@]+"${analysis[@]}"} > "$out/summary.log"
for v in before after;do
    [[ -s "$out/$v.txt" ]] || continue
    compile "$v" ${extract[@]+"${extract[@]}"} "$out/tools/segments.cpp" "$out/$v/SimCore/SimMatchCore.cpp" -o "$tmp/extract"
    "$tmp/extract" "$out/rosters.txt" "$out/$v.txt" "$offset" "$out/frames" > "$out/$v.clips"
done
python3 -B "$out/tools/areaReview.py" "$out" render
python3 -B "$out/tools/test_area.py" "$out"
(cd "$out"; shasum -a 256 -c inputs.sha256 >checksum.log)
head -10 "$out/summary.log"
