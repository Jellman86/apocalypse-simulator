#!/bin/zsh
# Build, generate materials, render the test moments, or test the controls.
# Usage: Tools/unreal.sh build|trees|materials [names joined with +]|shots [presets or numbers]|controls [sections]
# Sections of controls, joined with +: start events sliders typing timeline placing closeup places slips rings colours people heat nuclear quake star volcano homes sky views real solar sunlight dark pass still moon comet cloud inside hills city plume war sea save fluid languages touch waiting baked map look ask spoiled. All of them by default.
# Two more take pictures without checking anything: art, without the panels, for icons and documentation, and lights, of the
# northern lights. For a larger picture: SIZE=2048x2048 Tools/unreal.sh controls art
# store takes the pictures for the App Store in every language: SIZE=2560x1600 Tools/unreal.sh controls store
# guide takes the pictures of Docs/GUIDE.md, and Art/guide.py puts them there. speed measures for Docs/SPEED.md.
# chance does hundreds of things at random and looks after each whether there is still a picture: EXTRA="-ImpactSeed=2 -ImpactTurns=600".
# hand puts someone else at the mouse, who writes what to do into Saved/Controls/do.txt, line by line: click X Y, drag X Y X Y, turn X Y X Y
# (the right button), wheel X Y STEPS, move X Y, key Name, type WORDS, wait SECONDS, shot NAME, quit. did.txt appears when all is done.
# smooth logs how steadily it draws while a simulation runs, second by second: EXTRA=-ImpactFrames Tools/unreal.sh controls smooth
set -u
cd "${0:A:h}/.."
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
logs="$PWD/Saved/Logs"
mkdir -p "$logs"
log="$logs/$1.log"
size="${SIZE:-1600x1000}"
baked_flag() {
  [[ "${EXTRA:-}" != *-NoBaked* && "${EXTRA:-}" != *-BakedDir=* ]] || return 0
  local have="" want=""
  [[ -f Content/Data/Baked/stamp.txt ]] && have="$(tr -d ' \t\r\n' < Content/Data/Baked/stamp.txt)"
  if [[ -x out/bake ]]; then
    want="$(./out/bake --stamp 2>/dev/null || true)"
  else
    want="$(python3 - <<'PY'
import hashlib, pathlib, struct
root = pathlib.Path(".")
text_ext = {".h", ".hpp", ".c", ".cpp", ".inc", ".tsv", ".txt"}
files = []
for sub in ("Source/ImpactCore/Public", "Source/ImpactCore/Private"):
    d = root / sub
    if d.is_dir():
        for p in d.rglob("*"):
            if p.is_file() and not p.name.startswith("."):
                files.append((p.relative_to(root).as_posix(), p))
for rel in ("Content/Data/Countries.bin", "Content/Data/Edges.bin", "Content/Data/Faults.bin",
            "Content/Data/Ozone.bin", "Content/Data/People.bin", "Content/Data/Relief.bin",
            "Content/Data/Smoke.bin", "Content/Data/Wars.tsv", "Content/Data/Weather.bin"):
    p = root / rel
    if p.is_file():
        files.append((rel, p))
files.sort(key=lambda x: x[0])
h = hashlib.sha256()
for rel, p in files:
    b = p.read_bytes()
    if p.suffix in text_ext:
        b = b.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    h.update(rel.encode("utf-8") + b"\x00" + struct.pack("<Q", len(b)) + b)
print(h.hexdigest()[:32])
PY
)"
  fi
  [[ -n "$have" && "$have" == "$want" ]] || echo "-NoBaked"
}

case "$1" in
  build)
    "$engine/Build/BatchFiles/Mac/Build.sh" ImpactorEditor Mac Development -Project="$PWD/Impactor.uproject" -MaxParallelActions=6 > "$log" 2>&1
    code=$?
    ;;
  trees)
    # Grown and painted in Blender, which takes half a minute. The importer never comes to an end without the loop of the editor.
    export IMPACT_TREES="$PWD/Saved/Trees"
    "${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}" --background --factory-startup --python "$PWD/Art/forest.py" -- "$IMPACT_TREES" > "$log" 2>&1 || exit 1
    "$engine/Binaries/Mac/UnrealEditor-Cmd" "$PWD/Impactor.uproject" -ExecutePythonScript="$PWD/Art/plants.py" -nullrhi -RenderOffscreen \
      -unattended -nop4 -nosound -nosplash >> "$log" 2>&1
    code=$?
    git checkout -q -- Config/DefaultInput.ini # which the editor writes anew whenever it starts
    ;;
  materials)
    # Mistakes in the shader code show up here in a second, and in Unreal only when something is drawn with it.
    python3 "$PWD/Tools/shaders.py" || exit 1
    IMPACT_MATERIALS="${2:-}" "$engine/Binaries/Mac/UnrealEditor-Cmd" "$PWD/Impactor.uproject" -run=pythonscript -script="$PWD/Art/materials.py" \
      -AllowCommandletRendering -unattended -nop4 -nosound -nosplash > "$log" 2>&1
    code=$?
    ;;
  shots)
    baked="$(baked_flag)"
    "$engine/Binaries/Mac/UnrealEditor" "$PWD/Impactor.uproject" -game -RenderOffscreen -ForceRes -ResX="${size%x*}" -ResY="${size#*x}" \
      -nosound -unattended -NoSplash -NoLoadingScreen -ImpactShots ${2:+"-ShotsOnly=$2"} ${baked:+"$baked"} -ExecCmds="t.MaxFPS 0" -stdout -FullStdOutLogOutput > "$log" 2>&1
    code=$?
    grep -oE 'SHOT .*' "$log" | sort -u
    ;;
  controls)
    baked="$(baked_flag)"
    "$engine/Binaries/Mac/UnrealEditor" "$PWD/Impactor.uproject" -game -RenderOffscreen -ForceRes -ResX="${size%x*}" -ResY="${size#*x}" \
      -nosound -unattended -NoSplash -NoLoadingScreen -ImpactControls -ImpactWords ${2:+"-ControlsOnly=$2"} ${baked:+"$baked"} ${=EXTRA:-} -ExecCmds="t.MaxFPS 0" -stdout -FullStdOutLogOutput > "$log" 2>&1
    grep -oE '(CHECK|CONTROLS) .*' "$log" | awk '!seen[$0]++'
    # Unreal does not pass an exit code on from a game on macOS.
    grep -qE 'CONTROLS [0-9]+ checks, 0 failed' "$log" && ! grep -q 'Failed to compile Material' "$log"
    code=$?
    ;;
  *) echo "Usage: $0 build|materials|shots|controls"; exit 2 ;;
esac
# The next run writes over the log, and a crash may not come back.
! grep -q 'Critical error' "$log" || cp "$log" "$logs/crash-$(date +%m%d-%H%M%S).log"
grep -E 'error:|LogPython: Error|Failed to compile Material|Fatal error|Ensure condition failed|Assertion failed' "$log" | sort -u | head -30
echo "$1: exit $code (log: $log)"
exit $code
