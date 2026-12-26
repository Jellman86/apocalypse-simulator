#!/bin/zsh
set -eu
cd "${0:A:h}"
engine="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.9}/Engine"
if [[ ! -d "$engine" ]]; then
  echo "Unreal Engine 5.9 was not found at $engine. Set UE_ROOT to its folder."
  exit 1
fi
Tools/unreal.sh build
open -n "$engine/Binaries/Mac/UnrealEditor.app" --args "$PWD/Impactor.uproject" -game -windowed -ResX=1600 -ResY=1000 -NoSplash
