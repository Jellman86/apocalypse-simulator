#!/bin/zsh
# Make the app for macOS and a disk image to install it from: Tools/package.sh [version]
#
# Set SIGN_IDENTITY to the name of a "Developer ID Application" certificate to sign it, and NOTARY_PROFILE to the name that
# `xcrun notarytool store-credentials` was given to have Apple check it. Without the first, the app only opens on this Mac.
set -euo pipefail
cd "${0:A:h}/.."
version="${1:-$(git describe --tags --always)}"
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
name="Common Apocalypse Simulator"
out="$PWD/Saved/Package"
logs="$PWD/Saved/Logs"
mkdir -p "$out" "$logs"

rm -rf "$out/Mac"
"$engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PWD/Impactor.uproject" -target=Impactor -platform=Mac \
  -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -package -archive -archivedirectory="$out" \
  -nop4 -utf8output -unattended -nodebuginfo > "$logs/package.log" 2>&1 || { grep -E 'ERROR|error:|Error:' "$logs/package.log" | sort -u | head -20; exit 1; }

built=("$out"/Mac/*.app(N))
(( ${#built} == 1 )) || { echo "Expected one app in $out/Mac, found ${#built}"; exit 1; }
app="$out/Mac/$name.app"
[[ "${built[1]}" == "$app" ]] || mv "${built[1]}" "$app"
plist="$app/Contents/Info.plist"
plutil -replace CFBundleDisplayName -string "$name" "$plist"
plutil -replace CFBundleShortVersionString -string "${version#v}" "$plist"

if [[ -n "${SIGN_IDENTITY:-}" ]]; then
  # From the inside out: whatever is signed later covers what it contains.
  find "$app/Contents" \( -name '*.dylib' -o -name '*.framework' \) -print0 | xargs -0 -n1 codesign --force --timestamp --options runtime --sign "$SIGN_IDENTITY"
  codesign --force --timestamp --options runtime --entitlements Build/Mac/Resources/App.entitlements --sign "$SIGN_IDENTITY" "$app"
  codesign --verify --deep --strict "$app"
fi

image="$out/Common-Apocalypse-Simulator-${version#v}.dmg"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
cp -R "$app" "$stage/"
ln -s /Applications "$stage/Applications"
rm -f "$image"
hdiutil create -quiet -volname "$name" -srcfolder "$stage" -format ULFO "$image"
if [[ -n "${SIGN_IDENTITY:-}" ]]; then
  codesign --force --timestamp --sign "$SIGN_IDENTITY" "$image"
  if [[ -n "${NOTARY_PROFILE:-}" ]]; then
    xcrun notarytool submit "$image" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$image"
  fi
fi
echo "$image"
