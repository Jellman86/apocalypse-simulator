# Apocalypse Simulator

An asteroid impact simulator for Unreal Engine 5.9. Choose an asteroid, where on the real Earth it hits and where you are. Watch it come in, then read off what happens to the whole planet and to your town: heat, wind, shaking, falling rock and air temperature, with the time of each.

Asteroids of 30 km or more run as a real fluid simulation: the rock splashes, rebounds and rains back down around the globe, and the sky heats up as it falls. Smaller ones use published impact formulas. See [Docs/FLUID.md](Docs/FLUID.md) and [Docs/PHYSICS.md](Docs/PHYSICS.md) for the models, their validation and their limits. It is for education and exploration, not emergency planning.

Nuclear explosions and tsunamis are next. See [Docs/PLAN.md](Docs/PLAN.md).

## Run it

You need macOS, Xcode with the Metal toolchain, and Unreal Engine 5.9. Open `Play.command`. It builds the project first.

It starts by asking, one step at a time, what the asteroid is made of, how big it is, how it comes in and where it hits. Typical values are offered at each step, and a dotted line shows its real path down to the ground. **Simulate** sets it off. After that every setting stays in reach on the left, and **New simulation** asks the questions again.

| Control | Action |
|---|---|
| Drag | Orbit |
| Scroll | Zoom |
| F | Close-up view that follows the action |
| P | Planet view |
| M | Map from straight above, with a ring for how far each effect reaches |
| H | Look at it from where you are |
| Space | Play or pause |
| R | Restart |
| G, or **Pick on globe** | Choose the impact point: drag to turn the globe, click to pick |
| Esc | Cancel picking |

Drag a slider, or click its number to type an exact value with units, such as `12.5 km` or `33.9 S`. Letting go restarts the fluid simulation, which then runs in the background while you watch.

- **Slower, Faster, Auto speed** set how fast time passes. Automatic slows down for the impact.
- **How far it reaches** lists every ring on the map with its distance, when it gets there and how many people live inside. Click one to switch it on or off.
- **Whole world** lists what happens at every distance. **Your location** gives the worst of it at your town, and when.
- **Draft, Normal, Fine** set the number of simulated particles. Normal takes about a minute on an M-series Mac.
- **Cutaway** opens the ground to show the shock wave and the melt inside.
- **Export data** writes the results to `Exports/`: a JSON summary and two CSV tables, plus the simulation's own results, the state of the air and sky, the whole planet over time and your own place when it is running.

Your place is remembered on your computer only. The app downloads satellite pictures of the ground around the impact and your place from [EOX](https://cloudless.eox.at), so their server sees which areas are looked at. Switch **Satellite** off to stop that.

## Without Unreal

The physics is plain C++ and builds on its own with CMake:

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./build/impactor --preset tunguska --distance 40
./build/impactor --diameter 300 --speed 18 --format effects-csv > effects.csv
./build/fluid_probe 500 20 45 7        # fluid simulation: diameter km, speed km/s, angle, particles across
```

## Credits

Map, satellite pictures, borders and town names come from NASA, EOX, Natural Earth and GeoNames. See [Art/Source/CREDITS.md](Art/Source/CREDITS.md).
