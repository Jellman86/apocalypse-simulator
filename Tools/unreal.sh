#!/bin/zsh
# Build, generate materials, or render the test moments. Usage: Tools/unreal.sh build|materials|shots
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
      -nosound -unattended -NoSplash -NoLoadingScreen -ImpactShots -ExecCmds="t.MaxFPS 0" -stdout -FullStdOutLogOutput > "$log" 2>&1
    code=$?
    grep -oE 'SHOT .*' "$log" | sort -u
    ;;
  *) echo "Usage: $0 build|materials|shots"; exit 2 ;;
esac
grep -E 'error:|LogPython: Error|Failed to compile Material|Fatal error|Ensure condition failed|Assertion failed' "$log" | sort -u | head -30
echo "$1: exit $code (log: $log)"
exit $code
