#!/bin/zsh
# Make the app for iPads with an A14, an M1 or anything newer: Tools/ipad.sh [Development|Shipping]
#
# TEAM=<the ten letters of an Apple developer team> signs it, and lets Xcode register the app with that team. Without it the
# app is only built, to see that it can be. With DEVICE=<name of an iPad connected to this Mac> it is installed there too.
set -euo pipefail
cd "${0:A:h}/.."
kind="${1:-Development}"
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
out="$PWD/Saved/Package"
log="$PWD/Saved/Logs/ipad.log"
mkdir -p "$out" "${log:h}"

# Unreal takes a launch screen in the usual place into the Mac app too, which Xcode refuses. So it is only there while this runs.
screen=Build/IOS/Resources/Interface
passing=("$screen")
trap 'rm -rf "${passing[@]}"' EXIT
mkdir -p "$screen"
cp Build/IOS/LaunchScreen.storyboard "$screen/"

# Unreal calls Xcode twice, and hands these options to the second call only. Xcode reads the file at both.
signing=(-xcodebuildoptions="CODE_SIGNING_ALLOWED=NO")
unsigned="$PWD/Saved/unsigned.xcconfig"
if [[ -n "${TEAM:-}" ]]; then
  # Unreal reads the team from this file, which git ignores. It names whoever signs, so it does not stay.
  mine=Config/UserEngine.ini
  [[ ! -e "$mine" ]] || { echo "$mine is in the way"; exit 1; }
  passing+=("$mine")
  printf '[/Script/MacTargetPlatform.XcodeProjectSettings]\nbUseAutomaticCodeSigning=True\nCodeSigningTeam=%s\n' "$TEAM" > "$mine"
  signing=()
else
  echo "CODE_SIGNING_ALLOWED = NO" > "$unsigned"
  passing+=("$unsigned")
  export XCODE_XCCONFIG_FILE="$unsigned"
fi

rm -rf "$out/IOS"
cmake -S . -B out -DCMAKE_BUILD_TYPE=Release
cmake --build out -j5 --target bake
./out/bake --platform ios
"$engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PWD/Impactor.uproject" -target=Impactor -platform=IOS \
  -clientconfig="$kind" -build -cook -stage -pak -iostore -compressed -package -archive -archivedirectory="$out" \
  -nop4 -utf8output -unattended "${signing[@]}" > "$log" 2>&1 || { grep -E 'ERROR|error:|Error:' "$log" | sort -u | head -20; exit 1; }
built=("$out"/IOS/*.app(N) "$PWD"/Binaries/IOS/*.app(N))
(( ${#built} )) || { echo "Unreal finished without making an app (log: $log)"; exit 1; }
app="${built[1]}"
# Finishing it breaks the signature that Xcode has put on it, so it gets the same one again, with the same rights.
rights="$(mktemp)"
passing+=("$rights")
signer="$(codesign -dvv "$app" 2>&1 | sed -n 's/^Authority=//p' | head -1)"
[[ -z "$signer" ]] || codesign -d --entitlements "$rights" --xml "$app" 2> /dev/null
Tools/finish.sh "$app"
if [[ -n "$signer" ]]; then
  stamp=(--timestamp=none)
  [[ "$signer" != *Distribution* ]] || stamp=(--timestamp)
  # The innermost ones first, as the signature of a framework covers what is in it.
  find "$app" -depth \( -name '*.dylib' -o -name '*.framework' \) -print0 | xargs -0 -n1 codesign --force "${stamp[@]}" --sign "$signer"
  codesign --force "${stamp[@]}" --sign "$signer" --entitlements "$rights" "$app"
  codesign --verify --deep --strict "$app"
fi
echo "$app"
[[ -z "${DEVICE:-}" ]] || xcrun devicectl device install app --device "$DEVICE" "$app"
