# Apocalypse Simulator agent guide

Apocalypse Simulator is an asteroid impact simulator, with nuclear explosions planned next. The code, the Unreal project and this folder still use its first name, Impactor. A standard C++ physics core (`Source/ImpactCore`) drives an Unreal Engine 5.9 front end (`Source/Impactor`).

## Rules

- `Source/ImpactCore` uses the C++ standard library only: no Unreal headers, no exceptions. The exceptions are `ImpactCoreModule.cpp`, which CMake does not build, and the export macro at the top of `Simulation.h`.
- Everything on screen that represents a quantity must come from `ImpactCore`. Purely decorative visuals must be labelled as illustrative in `Docs/PHYSICS.md`.
- Cite the source and equation number for every formula. If a result disagrees with a reference, document it. Do not tune constants to hide it.
- Quantities the model does not cover are blank or `null`, never zero.
- The repository is public. Nothing in it may name the user, their computer or where they live. Import textures with `TextureFactory`, because the newer importer stores the full path of the file.
- No Git LFS. Keep committed assets small and generate them from scripts in `Art/`.
- `glowColour`, `cloudSkinTemperature` and the melt skin also exist as shader code in `Art/materials.py` (`HEAT`). Change both together.
- The fluid simulation (`Fluid`, `FluidRun`, `Air`) is described in `Docs/FLUID.md`. Update its numbers when a change moves them. Measure speed in CPU time: wall time depends on what else the machine is doing.

## Where things are

- `ImpactScene` holds the state: the scenario, the clock, ground zero, the observer. `ImpactMode` has the camera, the mouse and the test shots.
- `ImpactWizard.cpp` asks the questions at the start. `ImpactPanel.cpp` has the settings and the time controls, which the wizard shares. `ImpactResults.cpp` has the results.
- `ImpactMarkers` draws town names, places and the dotted path over the picture. `ImpactMap` finds towns and fetches satellite pictures. `ImpactControls` tests all of it by moving the mouse.

## Commands

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./build/impactor --preset tunguska --distance 40
Tools/unreal.sh build       # compile the Unreal project
Tools/unreal.sh materials   # regenerate Content/Materials from Art/materials.py
Tools/unreal.sh controls    # drive the interface and check what it does
Tools/unreal.sh controls fluid+sliders   # only some sections
uv run Art/map.py           # download the world map, borders and town names again
Tools/unreal.sh shots       # render fixed moments to Saved/Shots, with frame times and shader errors
Tools/unreal.sh shots ries+14   # only some presets or shot numbers
```

After `materials`, run `shots` twice before trusting it: the first run compiles the shaders, the second reads them back from the cache.

`shots` renders offscreen and is the check for anything visual. `Tools/sheet.py` tiles the results into one image.
