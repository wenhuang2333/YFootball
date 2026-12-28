#!/bin/bash
# Run only after the user opts in to the project's read-only standalone screenshot workflow.
# From the project root. No editor world writes, preset changes or settlement requests.
set -euo pipefail
action=${1:-play}
case "$action" in
    play) minutes=2; frames=6240 ;;
    standard) minutes=8; frames=20250 ;;
    # The end-of-period whistle can keep a late attack alive past the
    # announced minimum. Include this time and a margin for the interval.
    regular) minutes=10; frames=29400 ;;
    audit) ;;
    *) echo "Expected play, standard, regular or audit" >&2; exit 2 ;;
esac
out=${YF_REPORT:-model/studio/reports/match_ai44}
if [ -z "${YF_REPORT:-}" ];then
    case "$action" in
        standard) out="$out/standard_game" ;;
        regular) out="$out/final_game" ;;
    esac
fi
saved="$HOME/Library/Application Support/Epic/UnrealEngine/5.9/Saved"
suffix=MatchAI44
if [[ "${YF_CAPTURE_BOX:-0}" == 1 ]];then
    suffix="${YF_CAPTURE_SUFFIX:-MatchAI64}"
    [[ "$suffix" =~ ^MatchAI64[A-Za-z0-9]*$ ]] || { echo "Invalid MatchAI64 output tag"; exit 2; }
fi
ue="/Users/Shared/Epic Games/UE_5.9/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
game=YFootball2027Unreal
project="$PWD/$game/YFootball2027Unreal.uproject"
maps=("$game/Content/Maps/L_MainStadium.umap" "$game/Content/Maps/L_YouthAcademy.umap")
mkdir -p "$out/season"
if [ "$action" != audit ];then
    if [ -s "$out/season.log" ];then
        # Preserve prior evidence on repeated captures.
        out=$(mktemp -d "$out/run.XXXXXX")
        mkdir -p "$out/season"
    fi
    if [ "${MATCH_AI_SERIAL:-}" != 1 ];then
        exec bash "$game/Tools/PlayerPerformance/serial.sh" env MATCH_AI_SERIAL=1 YF_REPORT="$out" bash "$0" "$action"
    fi
    echo "Saving this run in $out"
    python3 model/studio/pipeline/cn_idle.py
    mkdir -p "${saved}_${suffix}/Config/MacEditor"
    settings="Config/MacEditor/GameUserSettings.ini"
    if [ -f "$saved/$settings" ];then cp "$saved/$settings" "${saved}_${suffix}/$settings";fi
    shasum -a 256 "${maps[@]}" >"$out/maps.before"
    shasum -a 256 "$game/Binaries/Mac/libUnrealEditor-YFootball2027Unreal.dylib" >"$out/module.before"
    extra=()
    if [[ "${YF_CAPTURE_BOX:-0}" == 1 ]];then extra=(-CaptureBox64);fi
    date -u >"$out/season.begin"
    python3 model/studio/pipeline/cn_idle.py "$ue" "$project" /Game/Maps/L_MainStadium \
        -game "-saveddirsuffix=$suffix" -YFUseStarterDB -StadiumSeason -Tactics44 "-Tactics44Minutes=$minutes" -TurfContact -CaptureSkills33 ${extra[@]+"${extra[@]}"} \
        -windowed -ResX=1280 -ResY=720 -ForceRes -unattended -nosound -NoVSync -nop4 -nosplash \
        -stdout -FullStdOutLogOutput -ExitAfterCsvProfiling \
        -csvCompression=0 "-csvCaptureFrames=$frames" \
        -ExecCmds="r.ScreenPercentage,t.MaxFPS,r.Lumen.HardwareRayTracing,r.RayTracing.Culling.Radius" \
        >"$out/season.log" 2>&1
    date -u >"$out/season.end"
    grep -F "YFAI44 duration $minutes" "$out/season.log"
fi
shasum -a 256 -c "$out/maps.before" | tee "$out/maps.audit"
shasum -a 256 -c "$out/module.before" | tee "$out/module.audit"
grep -Eo 'Tracing Screenshot "(Fixture[0-9]+|LiveSkill[0-9]+|Box64_[0-9]+_[0-9]+|TurfBoots)"' "$out/season.log"|cut -d'"' -f2 |
while read -r shot;do cp "${saved}_${suffix}/$shot.png" "$out/season/";done
grep -E 'YFAI44 setup|Totals33|Match25 reactions|Fixture [0-9]+ 90.00' "$out/season.log"
# Point the existing read-only checker at the isolated CSV folder, without
# touching game preferences or the shared Saved directory.
audit=$(mktemp -d)
trap 'rm -rf "$audit"' EXIT
parent="$audit/Library/Application Support/Epic/UnrealEngine/5.9"
mkdir -p "$parent"
ln -s "${saved}_${suffix}" "$parent/Saved"
HOME="$audit" python3 model/studio/tests/check_stadium.py "$out/season.log" >"$out/audit.log"
if [ -f "$out/summary.json" ];then python3 YFootball2027Unreal/Tools/MatchAI/gallery.py "$out";fi

