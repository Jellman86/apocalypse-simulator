#!/bin/zsh
# Make the app for macOS and a disk image to install it from: Tools/package.sh [version]
#
# Set SIGN_IDENTITY to the name of a "Developer ID Application" certificate to sign it, and NOTARY_PROFILE to the name that
# `xcrun notarytool store-credentials` was given to have Apple check it. Without the first, macOS warns against the app on
# any computer that downloaded it.
#
# STORE=1 makes it for the Mac App Store instead, where an app has to stay inside a sandbox. Apple wants the name of an "Apple
# Distribution" certificate in SIGN_IDENTITY, that of a "Mac Installer Distribution" one (its real name begins with "3rd Party
# Mac Developer Installer") in INSTALLER_IDENTITY, the file of a Mac App Store Connect profile in STORE_PROFILE, and in BUILD a
# number that is higher with every upload. Without SIGN_IDENTITY it only makes the app, to try it in the sandbox on this Mac.
set -euo pipefail
cd "${0:A:h}/.."
version="${1:-$(git describe --tags --always)}"
# Every upload needs a number of its own, and Apple only says so at the end of it.
[[ -z "${STORE:-}" || -z "${SIGN_IDENTITY:-}" || -n "${BUILD:-}" ]] || { echo "Set BUILD to a number that is higher than that of the last upload"; exit 1; }
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
name="Common Apocalypse Simulator"
out="$PWD/Saved/Package"
logs="$PWD/Saved/Logs"
mkdir -p "$out" "$logs"

rm -rf "$out/Mac"
# What Tools/ipad.sh leaves here when it is stopped half way. Xcode refuses it in a Mac app.
rm -rf Build/IOS/Resources/Interface
cmake -S . -B out -DCMAKE_BUILD_TYPE=Release
cmake --build out -j5 --target bake
./out/bake --platform desktop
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
[[ -z "${BUILD:-}" ]] || plutil -replace CFBundleVersion -string "$BUILD" "$plist"
Tools/finish.sh "$app"

sign=(--force --sign -)
[[ -z "${SIGN_IDENTITY:-}" ]] || sign=(--force --timestamp --options runtime --sign "$SIGN_IDENTITY")
rights=Build/Mac/Resources/App.entitlements
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
if [[ -n "${STORE:-}" ]]; then
  rights="$stage/rights.plist"
  cp Build/Mac/Resources/Store.entitlements "$rights"
  if [[ -n "${SIGN_IDENTITY:-}" ]]; then
    # The app has to say that it is the one the profile is for.
    cp "$STORE_PROFILE" "$app/Contents/embedded.provisionprofile"
    security cms -D -i "$STORE_PROFILE" > "$stage/profile.plist"
    team="$(plutil -extract TeamIdentifier.0 raw "$stage/profile.plist")"
    /usr/libexec/PlistBuddy -c "Add :com.apple.application-identifier string $team.$(plutil -extract CFBundleIdentifier raw "$plist")" \
      -c "Add :com.apple.developer.team-identifier string $team" "$rights"
  fi
fi
# From the inside out: whatever is signed later covers what it contains.
find "$app/Contents" \( -name '*.dylib' -o -name '*.framework' \) -print0 | xargs -0 -n1 codesign "${sign[@]}"
codesign "${sign[@]}" --entitlements "$rights" "$app"
codesign --verify --deep --strict "$app"
if [[ -n "${STORE:-}" ]]; then
  package="$out/Common-Apocalypse-Simulator-${version#v}-Store.pkg"
  [[ -z "${INSTALLER_IDENTITY:-}" ]] || productbuild --component "$app" /Applications --sign "$INSTALLER_IDENTITY" "$package"
  echo "${${INSTALLER_IDENTITY:+$package}:-$app}"
  exit
fi

image="$out/Common-Apocalypse-Simulator-${version#v}.dmg"
mkdir "$stage/image"
cp -R "$app" "$stage/image/"
ln -s /Applications "$stage/image/Applications"
rm -f "$image"
hdiutil create -quiet -volname "$name" -srcfolder "$stage/image" -format ULFO "$image"
if [[ -n "${SIGN_IDENTITY:-}" ]]; then
  codesign --force --timestamp --sign "$SIGN_IDENTITY" "$image"
  if [[ -n "${NOTARY_PROFILE:-}" ]]; then
    xcrun notarytool submit "$image" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$image"
  fi
fi
echo "$image"
