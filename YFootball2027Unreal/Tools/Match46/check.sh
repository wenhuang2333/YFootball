#!/bin/bash
set -euo pipefail
work=$(mktemp -d)
trap 'rm -f "$work/check"; rmdir "$work"' EXIT
u=YFootball2027Unreal
clang++ -std=c++20 -Wall -Wextra -Wshadow -O2 -I"$u/Source/YFootball2027Unreal" "$u/Tools/Match46/verify.cpp" -o "$work/check"
"$work/check"
