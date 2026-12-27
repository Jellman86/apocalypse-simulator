# Impactor agent guide

Asteroid impact simulator. A standard C++ physics core (`Source/ImpactCore`) drives an Unreal Engine 5.9 front end (`Source/Impactor`).

## Rules

- `Source/ImpactCore` uses the C++ standard library only: no Unreal headers, no exceptions. The exceptions are `ImpactCoreModule.cpp`, which CMake does not build, and the export macro at the top of `Simulation.h`.
- Everything on screen that represents a quantity must come from `ImpactCore`. Purely decorative visuals must be labelled as illustrative in `Docs/PHYSICS.md`.
- Cite the source and equation number for every formula. If a result disagrees with a reference, document it. Do not tune constants to hide it.
- Quantities the model does not cover are blank or `null`, never zero.
- No Git LFS. Keep committed assets small and generate them from scripts in `Art/`.
- `glowColour`, `cloudSkinTemperature` and the melt skin also exist as shader code in `Art/materials.py` (`HEAT`). Change both together.
- The fluid simulation (`Fluid`, `FluidRun`, `Air`) is described in `Docs/FLUID.md`. Update its numbers when a change moves them. Measure speed in CPU time: wall time depends on what else the machine is doing.

## Commands

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./build/impactor --preset tunguska --distance 40
Tools/unreal.sh build       # compile the Unreal project
Tools/unreal.sh materials   # regenerate Content/Materials from Art/materials.py
Tools/unreal.sh controls    # drive the interface and check what it does
Tools/unreal.sh controls fluid+sliders   # only some sections
Tools/unreal.sh shots       # render fixed moments to Saved/Shots, with frame times and shader errors
Tools/unreal.sh shots ries+14   # only some presets or shot numbers
```

After `materials`, run `shots` twice before trusting it: the first run compiles the shaders, the second reads them back from the cache.

`shots` renders offscreen and is the check for anything visual. `Tools/sheet.py` tiles the results into one image.
