# Impactor

An asteroid impact simulator for Unreal Engine 5.9. Set the size, density, speed and angle of an asteroid, then watch what the atmosphere and the crust do to it, from ground level or from space.

Published impact formulas drive both the numbers and the visuals. See [Docs/PHYSICS.md](Docs/PHYSICS.md) for the model, its validation and its limits. It is for education and exploration, not emergency planning.

## Run it

You need macOS, Xcode with the Metal toolchain, and Unreal Engine 5.9. Open `Play.command`. It builds the project first.

| Control | Action |
|---|---|
| Drag | Orbit |
| Scroll | Zoom |
| F | Close-up view that follows the action |
| P | Planet view |
| Space | Play or pause |
| R | Restart |

The sliders work while the simulation runs. **Export data** writes a JSON summary and two CSV tables to `Exports/`.

## Without Unreal

The physics is plain C++ and builds on its own with CMake:

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./build/impactor --preset tunguska --distance 40
./build/impactor --diameter 300 --speed 18 --format effects-csv > effects.csv
```
