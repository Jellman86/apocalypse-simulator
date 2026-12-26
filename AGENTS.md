# Impactor agent guide

Asteroid impact simulator. A standard C++ physics core (`Source/ImpactCore`) drives an Unreal Engine 5.9 front end (`Source/Impactor`).

## Rules

- `Source/ImpactCore` uses the C++ standard library only: no Unreal headers, no exceptions. `ImpactCoreModule.cpp` is the one exception, and CMake does not build it.
- Everything on screen that represents a quantity must come from `ImpactCore`. Purely decorative visuals must be labelled as illustrative in `Docs/PHYSICS.md`.
- Cite the source and equation number for every formula. If a result disagrees with a reference, document it. Do not tune constants to hide it.
- Quantities the model does not cover are blank or `null`, never zero.
- No Git LFS. Keep committed assets small and generate them from scripts in `Art/`.

## Commands

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./build/impactor --preset tunguska --distance 40
```
