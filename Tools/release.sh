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
# 0.6 and 0.6.1 are both under "## 0.6". The app writes its version into its log.
minor="$(cut -d. -f1,2 <<< "$number")"
grep -qE "^ProjectVersion=$minor(\.|\$)" Config/DefaultGame.ini || { echo "Set ProjectVersion in Config/DefaultGame.ini to $number first"; exit 1; }
news="$(awk -v head="## $minor" '$0 == head { on = 1; next } /^## / { on = 0 } on' Docs/NEWS.md | sed -E "s|\]\(([A-Z]+\.md(#[a-z0-9-]+)?)\)|](https://github.com/$(gh repo view --json nameWithOwner -q .nameWithOwner)/blob/$version/Docs/\1)|g")"
[[ -n "$news" ]] || { echo "Docs/NEWS.md says nothing about $minor"; exit 1; }
# The page starts with how to install it, as README.md has it.
install="$(awk '$0 == "## Install it" { on = 1; next } /^## / { on = 0 } on' README.md | grep -v "releases/latest" | sed -E "s|\]\((Docs/[A-Z]+\.md(#[a-z0-9-]+)?)\)|](https://github.com/$(gh repo view --json nameWithOwner -q .nameWithOwner)/blob/$version/\1)|g")"
news="A disaster simulator on the real Earth: asteroids, nuclear weapons, earthquakes, volcanoes, exploding stars and more. Choose what happens and where, then see what it does to your town.

## Install it
$install

## What is new
$news"
( cd Saved/Package && shasum -a 256 "${files[@]:t}" > "Checksums-$number.txt" )
gh release create "$version" "${files[@]}" "Saved/Package/Checksums-$number.txt" --target "$(git rev-parse HEAD)" \
  --title "Common Apocalypse Simulator $number" --notes "$news" "${draft[@]}"
