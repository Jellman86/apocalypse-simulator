#!/bin/zsh
# What is left to do on an app that Unreal has made, for the Mac and the iPad alike: Tools/finish.sh APP
#
# It says which languages the app speaks and that it collects no data, and takes out all that names whoever built it. Sign the
# app after this, not before.
set -euo pipefail
here="${0:A:h}/.."
app="${1:?Which app?}"
inside="$app"
[[ ! -d "$app/Contents" ]] || inside="$app/Contents"
plist="$inside/Info.plist"

# The store and the system settings list the languages from here.
plutil -replace CFBundleDevelopmentRegion -string en "$plist"
plutil -replace CFBundleLocalizations -json '["en","de","es","fr","it","ja","pl","pt-BR","zh-Hans"]' "$plist"

# Unreal's own form for the App Store says that data is collected, for games that use its services. This app collects none.
find "$app" -path '*UEMetadata/PrivacyInfo.xcprivacy' -delete
resources="$inside"
[[ "$inside" == "$app" ]] || resources="$inside/Resources"
cp "$here/Build/Mac/Resources/PrivacyInfo.xcprivacy" "$resources/PrivacyInfo.xcprivacy"

# The program remembers where its source code was, and the names of what is not used outside a file have the folder in them too.
# Paths keep their length, or nothing would fit.
name="$(plutil -extract CFBundleExecutable raw "$plist")"
program="$inside/$name"
[[ -f "$program" ]] || program="$inside/MacOS/$name"
strip -x "$program" 2> /dev/null
WAS="${here:A}" LC_ALL=C perl -0777 -pi -e 'BEGIN { $was = $ENV{WAS}; $now = "/src" . "/" x (length($was) - 4) } s/\Q$was\E/$now/g' "$program"
! LC_ALL=C grep -rlaF -e "$HOME" -e "$(id -un)" "$app" || { echo "These still say who built them"; exit 1; }
