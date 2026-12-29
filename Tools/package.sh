#!/bin/zsh
# Make the app for macOS and a disk image to install it from: Tools/package.sh [version]
#
# Set SIGN_IDENTITY to the name of a "Developer ID Application" certificate to sign it, and NOTARY_PROFILE to the name that
# `xcrun notarytool store-credentials` was given to have Apple check it. Without the first, macOS warns against the app on
# any computer that downloaded it.
set -euo pipefail
cd "${0:A:h}/.."
version="${1:-$(git describe --tags --always)}"
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
name="Common Apocalypse Simulator"
out="$PWD/Saved/Package"
logs="$PWD/Saved/Logs"
mkdir -p "$out" "$logs"

rm -rf "$out/Mac"
# What Tools/ipad.sh leaves here when it is stopped half way. Xcode refuses it in a Mac app.
rm -rf Build/IOS/Resources/Interface
"$engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PWD/Impactor.uproject" -target=Impactor -platform=Mac \
  -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -package -archive -archivedirectory="$out" \
  -nop4 -utf8output -unattended -nodebuginfo > "$logs/package.log" 2>&1 || { grep -E 'ERROR|error:|Error:' "$logs/package.log" | sort -u | head -20; exit 1; }

built=("$out"/Mac/*.app(N))
(( ${#built} == 1 )) || { echo "Expected one app in $out/Mac, found ${#built}"; exit 1; }
app="$out/Mac/$name.app"
[[ "${built[1]}" == "$app" ]] || mv "${built[1]}" "$app"
plist="$app/Contents/Info.plist"
plutil -replace CFBundleDisplayName -string "$name" "$plist"
plutil -replace CFBundleName -string "$name" "$plist"
plutil -replace CFBundleShortVersionString -string "${version#v}" "$plist"
# Unreal's own form for the App Store says that data is collected, for games that use its services. This app collects none.
rm -f "$app/Contents/Resources/UEMetadata/PrivacyInfo.xcprivacy"
cp Build/Mac/Resources/PrivacyInfo.xcprivacy "$app/Contents/Resources/PrivacyInfo.xcprivacy"

# The program remembers where its source code was, which names whoever built it. Keep the length, or nothing would fit.
program="$app/Contents/MacOS/$(plutil -extract CFBundleExecutable raw "$plist")"
strip -S "$program" 2> /dev/null
WAS="$PWD" LC_ALL=C perl -0777 -pi -e 'BEGIN { $was = $ENV{WAS}; $now = "/src" . "/" x (length($was) - 4) } s/\Q$was\E/$now/g' "$program"
! LC_ALL=C grep -rlaF "$HOME" "$app" || { echo "These still say where they were built"; exit 1; }

sign=(--force --sign -)
[[ -z "${SIGN_IDENTITY:-}" ]] || sign=(--force --timestamp --options runtime --sign "$SIGN_IDENTITY")
# From the inside out: whatever is signed later covers what it contains.
find "$app/Contents" \( -name '*.dylib' -o -name '*.framework' \) -print0 | xargs -0 -n1 codesign "${sign[@]}"
codesign "${sign[@]}" --entitlements Build/Mac/Resources/App.entitlements "$app"
codesign --verify --deep --strict "$app"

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
