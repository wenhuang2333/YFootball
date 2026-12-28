#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
u=YFootball2027Unreal
src=$u/Source/YFootball2027Unreal
work=$(mktemp -d)
trap 'rm -f "$work/check";rmdir "$work"' EXIT
function check_reader {
    echo "$1"
    nice -n 12 clang++ -std=c++20 -O0 -I "$src" "$@" -o "$work/check"
    nice -n 12 "$work/check"
}
check_reader "$u/Tools/PlayerContact/align.cpp"
check_reader "$u/Tools/PlayerContact/expression.cpp"
check_reader "$u/Tools/PlayerContact/approach.cpp" "$src/SimCore/SimMatchCore.cpp"
check_reader "$u/Tools/PlayerContact/wall.cpp" "$src/SimCore/SimMatchCore.cpp"
check_reader "$u/Tools/PlayerContact/courses.cpp" "$src/SimCore/SimMatchCore.cpp"
check_reader "$u/Tools/PlayerContact/contacts.cpp" "$src/SimCore/SimMatchCore.cpp"
check_reader "$u/Tools/PlayerPerformance/marking.cpp"
check_reader "$u/Tools/PlayerPerformance/goal_pair.cpp"
