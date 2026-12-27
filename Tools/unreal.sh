#!/bin/zsh
# Build, generate materials, render the test moments, or test the controls.
# Usage: Tools/unreal.sh build|materials|shots [presets or numbers]|controls [sections]
# Sections of controls, joined with +: start playback sliders typing timeline picking closeup places map nuclear war sea export fluid. All of them by default.
set -u
cd "${0:A:h}/.."
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
logs="$PWD/Saved/Logs"
mkdir -p "$logs"
log="$logs/$1.log"
case "$1" in
  build)
    "$engine/Build/BatchFiles/Mac/Build.sh" ImpactorEditor Mac Development -Project="$PWD/Impactor.uproject" -MaxParallelActions=6 > "$log" 2>&1
    code=$?
    ;;
  materials)
    "$engine/Binaries/Mac/UnrealEditor-Cmd" "$PWD/Impactor.uproject" -run=pythonscript -script="$PWD/Art/materials.py" \
      -AllowCommandletRendering -unattended -nop4 -nosound -nosplash > "$log" 2>&1
    code=$?
    ;;
  shots)
    "$engine/Binaries/Mac/UnrealEditor" "$PWD/Impactor.uproject" -game -RenderOffscreen -ForceRes -ResX=1600 -ResY=1000 \
      -nosound -unattended -NoSplash -NoLoadingScreen -ImpactShots ${2:+"-ShotsOnly=$2"} -ExecCmds="t.MaxFPS 0" -stdout -FullStdOutLogOutput > "$log" 2>&1
    code=$?
    grep -oE 'SHOT .*' "$log" | sort -u
    ;;
  controls)
    "$engine/Binaries/Mac/UnrealEditor" "$PWD/Impactor.uproject" -game -RenderOffscreen -ForceRes -ResX=1600 -ResY=1000 \
      -nosound -unattended -NoSplash -NoLoadingScreen -ImpactControls ${2:+"-ControlsOnly=$2"} -ExecCmds="t.MaxFPS 0" -stdout -FullStdOutLogOutput > "$log" 2>&1
    grep -oE '(CHECK|CONTROLS) .*' "$log" | awk '!seen[$0]++'
    # Unreal does not pass an exit code on from a game on macOS.
    grep -qE 'CONTROLS [0-9]+ checks, 0 failed' "$log"
    code=$?
    ;;
  *) echo "Usage: $0 build|materials|shots|controls"; exit 2 ;;
esac
grep -E 'error:|LogPython: Error|Failed to compile Material|Fatal error|Ensure condition failed|Assertion failed' "$log" | sort -u | head -30
echo "$1: exit $code (log: $log)"
exit $code
