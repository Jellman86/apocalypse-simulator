# Impactor

An asteroid impact simulator for Unreal Engine 5.9. Set the size, density, speed and angle of an asteroid, then watch what the atmosphere and the crust do to it, from ground level or from space.

Asteroids of 30 km or more run as a real fluid simulation: the rock splashes, rebounds and rains back down around the globe, and the sky heats up as it falls. Smaller ones use published impact formulas. See [Docs/FLUID.md](Docs/FLUID.md) and [Docs/PHYSICS.md](Docs/PHYSICS.md) for the models, their validation and their limits. It is for education and exploration, not emergency planning.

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
./build/fluid_probe 500 20 45 7        # fluid simulation: diameter km, speed km/s, angle, particles across
```
