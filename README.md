# Apocalypse Simulator

A simulator of asteroid impacts and nuclear explosions for Unreal Engine 5.9. Choose what happens, where on the real Earth, and where you are. Watch it, then read off how far each effect reaches and what happens in your town, with the time of each.

- **Asteroids and comets**, from the size of a car to a small moon: heat, wind, shaking, falling rock and air temperature around the whole planet, and tsunamis when they land in the sea.
- **Nuclear weapons**, one or hundreds: blast, burns, radiation and fallout, and how many people live within reach.
- **Nuclear war plans** that have been made public, such as the targets the US Air Force listed in 1956 or the exercises Britain held in the 1980s, each with its source.

Asteroids of 30 km or more run as a real fluid simulation: the rock splashes, rebounds and rains back down around the globe, and the sky heats up as it falls. Smaller ones use published impact formulas. Nuclear explosions use the fits to test data that the US government published.

Each model has a page with its sources, how well it matches measurements, and its limits: [asteroids](Docs/PHYSICS.md), [the fluid simulation](Docs/FLUID.md), [nuclear explosions](Docs/NUCLEAR.md), [tsunamis](Docs/SEA.md), [several explosions and war plans](Docs/STRIKE.md), [the war plans themselves](Docs/SCENARIOS.md), [where people live](Docs/PEOPLE.md) and [how many are killed](Docs/DEATHS.md). [How far to trust each number](Docs/EVIDENCE.md) compares all of it with real events and other studies. It is for education and exploration, not emergency planning. [The plan](Docs/PLAN.md) says what comes next.

## Run it

You need macOS, Xcode with the Metal toolchain, and Unreal Engine 5.9. Open `Play.command`. It builds the project first.

It starts by asking, one step at a time, what happens and where. For an asteroid: what it is made of, how big it is and how it comes in, with a dotted line for its real path down to the ground. For nuclear weapons: which one, in the air or on the ground, and how many, with every ring on the map as you choose. Typical values are offered at each step. **Simulate** sets it off. After that every setting stays in reach on the left, and **New simulation** asks the questions again.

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
| G, or **Pick on globe** | Choose where it happens: drag to turn the globe, click to pick |
| Esc | Cancel picking |

Drag a slider, or click its number to type an exact value with units, such as `12.5 km` or `33.9 S`. Letting go restarts the fluid simulation, which then runs in the background while you watch.

- **Slower, Faster, Auto speed** set how fast time passes. Automatic slows down for the impact.
- **How far it reaches** lists every ring on the map with its distance, when it gets there and how many people live inside. Click one to switch it on or off.
- **Water depth** follows the real sea floor when you move the impact. The colour of the sea then shows how high the waves stand, for a whole day.
- **Whole world** lists what happens at every distance, and when a tsunami reaches 15 ports. **Your location** gives the worst of it at your town, and when.
- For an asteroid, **Draft, Normal, Fine** set the number of simulated particles. Normal takes about a minute on an M-series Mac.
- **Cutaway** opens the ground to show the shock wave and the melt inside.
- **Export data** writes the results to `Exports/`: a JSON summary and two CSV tables. For a simulated asteroid it adds the simulation's own results, the state of the air and sky, and the whole planet and your own place over time.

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
