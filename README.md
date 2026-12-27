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
| G, or **Pick on globe** | Choose the impact point: drag to turn the globe, click to pick |
| Esc | Cancel picking |

Drag a slider, or click its number to type an exact value with units, such as `12.5 km` or `33.9 S`. Letting go restarts the fluid simulation, which then runs in the background while you watch.

- **Draft, Normal, Fine** set the number of simulated particles. Normal takes about a minute on an M-series Mac.
- **Cutaway** opens the ground to show the shock wave and the melt inside.
- **Export data** writes the results to `Exports/`: a JSON summary and two CSV tables, plus the simulation's own results and the state of the air and sky when it is running.

## Without Unreal

The physics is plain C++ and builds on its own with CMake:

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./build/impactor --preset tunguska --distance 40
./build/impactor --diameter 300 --speed 18 --format effects-csv > effects.csv
./build/fluid_probe 500 20 45 7        # fluid simulation: diameter km, speed km/s, angle, particles across
```
