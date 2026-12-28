set -eu
s=YFootball2027Unreal/Source/YFootball2027Unreal
t=YFootball2027Unreal/Tools/MatchAI
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
run(){
 local name=$1;shift
 echo "Checking $name"
 clang++ -std=c++20 -O2 -I$s -IYFootball2027Unreal "$name.cpp" "$@" -o "$build/test"
 "$build/test"
 echo "PASS $name"
}
for name in tests/simcore/{flight20,contact21,feedback23,keeper24,duel25,shootout27,training42,goal_net,weather29} $t/tests_{s0,s1,s3,s4,policy_core}; do
 run "$name"
done
run $t/tests_s2 $s/SimCore/SimMatchCore.cpp
bash $t/../Match46/check.sh
