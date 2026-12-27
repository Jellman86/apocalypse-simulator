#!/bin/zsh
# Publish a version on GitHub with the installers that are ready: Tools/release.sh v0.1.0
#
# Make them first with Tools/package.sh and Tools/package.ps1, which leave them in Saved/Package. A file from another
# computer has to be put there too. Without `--publish` the release stays a draft that only the owners of the project see.
set -euo pipefail
cd "${0:A:h}/.."
version="${1:?Usage: Tools/release.sh v0.1.0 [--publish]}"
number="${version#v}"
[[ -z "$(git status --porcelain)" ]] || { echo "There are changes that are not committed"; exit 1; }
git fetch -q origin main
[[ "$(git rev-parse HEAD)" == "$(git rev-parse origin/main)" ]] || { echo "This is not what is on GitHub"; exit 1; }

files=(Saved/Package/Common-Apocalypse-Simulator-$number.dmg(N) Saved/Package/Common-Apocalypse-Simulator-$number-Setup.exe(N))
(( ${#files} )) || { echo "No installers of $number in Saved/Package"; exit 1; }
draft=(--draft)
[[ "${2:-}" == "--publish" ]] && draft=()
( cd Saved/Package && shasum -a 256 "${files[@]:t}" > "Checksums-$number.txt" )
gh release create "$version" "${files[@]}" "Saved/Package/Checksums-$number.txt" --target "$(git rev-parse HEAD)" \
  --title "Common Apocalypse Simulator $number" --generate-notes "${draft[@]}"
