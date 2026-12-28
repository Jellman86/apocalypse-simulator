# Common Apocalypse Simulator agent guide

Common Apocalypse Simulator shows asteroid impacts, earthquakes, volcanoes, exploding stars, solar storms, passing stars, an Earth that stops turning and nuclear explosions on the real Earth. The code, the Unreal project and this folder still use its first name, Impactor. A standard C++ physics core (`Source/ImpactCore`) drives an Unreal Engine 5.9 front end (`Source/Impactor`).

## Rules

- `Source/ImpactCore` uses the C++ standard library only: no Unreal headers, no exceptions. The exceptions are `ImpactCoreModule.cpp`, which CMake does not build, and the export macro at the top of `Simulation.h`.
- Everything on screen that represents a quantity must come from `ImpactCore`. Purely decorative visuals must be labelled as illustrative in `Docs/PHYSICS.md`.
- Cite the source and equation number for every formula. If a result disagrees with a reference, document it. Do not tune constants to hide it.
- Quantities the model does not cover are blank or `null`, never zero.
- The repository is public. Nothing in it may name the user, their computer or where they live. Import textures with `TextureFactory`, because the newer importer stores the full path of the file.
- No Git LFS. Keep committed assets small and generate them from scripts in `Art/`.
- `glowColour`, `cloudSkinTemperature` and the melt skin also exist as shader code in `Art/materials.py` (`HEAT`). Change both together.
- The fluid simulation (`Fluid`, `FluidRun`, `Air`) is described in `Docs/FLUID.md`. Update its numbers when a change moves them. Measure speed in CPU time: wall time depends on what else the machine is doing.
- Microsoft's compiler is stricter in places. In a class marked `IMPACTCORE_API` give every `static constexpr` member a declaration of its own, compare an `int` with 0 instead of handing it to a `bool`, and name no local variable like a nested type.
- Every word on screen goes through `ImpactText::Say` with the English text as its key, including the texts that come from `ImpactCore`. Write plain sentences and no jargon. Yellow is only for the user's own place and red only for deaths.

## Where things are

- `ImpactScene` holds the state: the scenario, the clock, ground zero, the observer. `ImpactMode` has the camera, the mouse and the test shots.
- `ImpactPanel.cpp` lays the interface out: one of three screens on the left (`ImpactStart.cpp`, `ImpactSetup.cpp`, `ImpactResults.cpp`), what to colour the map by at the top right (`ImpactColumn.cpp`) and the timeline below. `ImpactDamage.cpp` lists how far each effect reaches, `ImpactStory.cpp` tells what happens and when, and `ImpactChart` draws one quantity through the day.
- `ImpactWidgets` has the pieces that every screen is made of, and `ImpactText` the colours, the typeface and how numbers are written. Anything that can be clicked has a tag, by which the tests find it.
- `ImpactOverlay` colours the map by one quantity. `Layers` in the core says what each quantity is, its scale and its value at a place.
- `ImpactMarkers` draws town names, rings, places and the dotted path over the picture. `ImpactMap` finds towns and fetches satellite pictures. `ImpactControls` tests all of it by moving the mouse.
- `Quake`, `Star`, `Volcano` and `SolarStorm` in the core are four more events, and `Climate` works out how the world cools. `ImpactVolcano` runs the slow parts of an eruption in the background, and `ImpactAsh` draws its ash. `ImpactSun` holds the scenario of a solar storm and turns its clock into directions to the Sun, and `ImpactAurora` draws the lights.
- `Orbits` in the core moves the Sun, the planets, the Moon and a passing star, `Frost` works out how the Earth freezes or heats up when its sunlight changes, and `StarPass` puts the two together. `ImpactPass` runs them in the background, `ImpactOrbits` draws the solar system, `ImpactPassing` lights the scene with two suns and lays the snow, and `ImpactPassPage` has the settings and the results.
- `StillEarth` in the core works out where the sea and the air go when the Earth turns more slowly. `ImpactStill` runs it in the background, `ImpactStopping` moves the sea in the scene, and `ImpactStillPage` has the settings and the results.
- `Winter` in the core works out the smoke of burning cities and the cold years after a nuclear war, from the runs of one climate study in `Smoke.bin`. `ImpactWinter` runs it in the background.
- In the core, `Shock` is the 3D simulation of the air and `Blast` runs it for an asteroid that bursts in the air. `Reentry` heats the air with the debris that falls back all over the world. `ImpactBlast` runs the first in the background.

## Commands

```sh
cmake -S . -B out && cmake --build out && ctest --test-dir out --output-on-failure   # add -LE slow for all but the two longest
./out/impactor --preset tunguska --distance 40
./out/blast_probe 60 3000 20 35   # simulate the blast of one airburst: m, kg/m3, km/s, degrees
Tools/unreal.sh build       # compile the Unreal project
Tools/unreal.sh materials   # regenerate Content/Materials from Art/materials.py
python3 Tools/shaders.py    # check the shader code in it, in a second and without Unreal
Tools/unreal.sh controls    # drive the interface and check what it does
Tools/unreal.sh controls fluid+sliders   # only some sections
uv run Art/map.py           # download the world map, borders and town names again
Tools/unreal.sh shots       # render fixed moments to Saved/Shots, with frame times and shader errors
Tools/unreal.sh shots ries+14   # only some presets or shot numbers
```

`Tools/unreal.ps1` does the same as `unreal.sh` on Windows.

After `materials`, run `shots` twice before trusting it: the first run compiles the shaders, the second reads them back from the cache.

`shots` renders offscreen and is the check for anything visual. `Tools/sheet.py` tiles the results into one image.
