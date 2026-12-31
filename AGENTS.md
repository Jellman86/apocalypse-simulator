# Common Apocalypse Simulator agent guide

Common Apocalypse Simulator shows asteroid and comet impacts, nuclear explosions, earthquakes, volcanoes, exploding stars, solar storms, passing stars, a Moon that comes closer, a Sun that changes and an Earth that stops turning, all on the real Earth. The code, the Unreal project and this folder still use its first name, Impactor. A standard C++ physics core (`Source/ImpactCore`) drives an Unreal Engine 5.9 front end (`Source/Impactor`).

## Rules

- `Source/ImpactCore` uses the C++ standard library only: no Unreal headers and no exceptions, apart from `ImpactCoreModule.cpp` (which CMake excludes) and the export macro at the top of `Simulation.h`.
- Every visual on screen that represents a quantity must come from `ImpactCore`, and purely decorative effects must be marked as illustrative in `Docs/PHYSICS.md`.
- Cite the source and equation number for every formula. When a result disagrees with a reference, document it rather than tuning constants to hide it.
- Unmodelled quantities stay blank or `null`, never zero.
- This repository is public, so nothing in it may name the owner, their computer or where they live. Import textures through `TextureFactory`, because the newer importer embeds full local file paths.
- `main` is the latest release and moves only when one is published. Everything else goes to `next`.
- No Git LFS: keep committed assets small and generate them from scripts in `Art/`.
- `glowColour`, `cloudSkinTemperature` and the melt skin also exist as shader code in `Art/materials.py` (`HEAT`). Change both together.
- Keep the numbers in `Docs/FLUID.md` up to date whenever changes shift the fluid simulation (`Fluid`, `FluidRun`, `Air`). Measure speed in CPU time rather than wall time, which shifts with background load.
- MSVC is stricter in places: inside any `IMPACTCORE_API` class, give every `static constexpr` member its own out-of-line definition, compare `int` against 0 explicitly instead of converting to `bool`, and never name a local variable after a nested type.
- Every word on screen goes through `ImpactText::Say` with the English text as its key, including the texts that come from `ImpactCore`. Write plain sentences and no jargon. Yellow is only for the user's own place and red only for deaths.

## Where things are

- `ImpactScene` holds the state: the scenario, the clock, ground zero, the observer. `ImpactMode` has the camera, the mouse and the test shots.
- `ImpactPanel.cpp` builds the UI: one of three left-hand screens (`ImpactStart.cpp`, `ImpactSetup.cpp`, `ImpactResults.cpp`), the top-right map-layer selector (`ImpactColumn.cpp`) and the bottom timeline. `ImpactDamage.cpp` lists effect radii, `ImpactStory.cpp` builds the local timeline, and `ImpactChart` plots quantities over the day.
- `ImpactWidgets` has the pieces that every screen is made of, and `ImpactText` the colours, the typeface and how numbers are written. Anything that can be clicked has a tag, by which the tests find it.
- `ImpactOverlay` colours the map by one quantity. `Layers` in the core says what each quantity is, its scale and its value at a place.
- `ImpactMarkers` draws town names, rings, places and the dotted path over the picture. `ImpactMap` finds towns and fetches satellite pictures. `ImpactControls` tests all of it by moving the mouse.
- `Quake`, `Star`, `Volcano` and `SolarStorm` in the core are four more events, and `Climate` works out how the world cools. `ImpactVolcano` runs the slow parts of an eruption in the background, and `ImpactAsh` draws its ash. `ImpactSun` holds the scenario of a solar storm and turns its clock into directions to the Sun, and `ImpactAurora` draws the lights.
- `Orbits` moves the Sun, planets, Moon and passing star, `Frost` models global freezing and warming under changed sunlight, and `StarPass` combines them. `ImpactPass` runs them in the background, `ImpactOrbits` draws the solar system, `ImpactPassing` lights the scene with two suns and snow, and `ImpactPassPage` handles settings and results.
- `StillEarth` in the core works out where the sea and the air go when the Earth turns more slowly. `ImpactStill` runs it in the background, `ImpactStopping` moves the sea in the scene, and `ImpactStillPage` has the settings and the results.
- `Winter` in the core works out the smoke of burning cities and the cold years after a nuclear war, from the runs of one climate study in `Smoke.bin`. `ImpactWinter` runs it in the background.
- In the core, `Shock` is the 3D simulation of the air and `Blast` runs it for an asteroid that bursts in the air. `Reentry` heats the air with the debris that falls back all over the world. `ImpactBlast` runs the blast solver in the background.

- `Comet` in the core works out a comet that breaks up and hits in a row, `Tides` a Moon that comes closer, and `SunYears` the Earth under a brighter, fainter or missing Sun. `ImpactComet`, `ImpactMoon` and `ImpactSunlight` show them, and the files that end in `Page` have their settings and results.
- `Cloud` in the core simulates mushroom clouds, and `ImpactCloud` draws them. `Sound` works out what can be heard at a place and when, and `ImpactEars` and `ImpactSound` play it. `Veil` follows the dust and soot of an asteroid for years, and `ImpactDark` runs it in the background.
- `Danger` and `Deaths` in the core say what kills and how many people. `ImpactFate` looks through the towns around you, and `ImpactQuestions` answers the questions that people ask.
- `StreetMap` in the core reads map tiles. `ImpactStreets` and `ImpactTiles` load them, and `ImpactTown` and `ImpactHouses` build your town from them.
- `Bake` in the core stores finished simulations, and `ImpactBake` tells it where. `Tools/bake.cpp` makes the files for the ready-made events that ship with the app (`Content/Data/Baked`, not in Git). They are only valid for the exact sources of the core that made them, so any change there means baking again.

## Commands

```sh
cmake -S . -B out && cmake --build out && ctest --test-dir out --output-on-failure   # add -LE slow for all but the two longest
./out/impactor --preset tunguska --distance 40
./out/blast_probe 60 3000 20 35   # simulate the blast of one airburst: m, kg/m3, km/s, degrees
./out/bake --platform desktop --threads 5   # work out the ready-made events, about an hour; the package scripts do it too
Tools/unreal.sh build       # compile the Unreal project
Tools/unreal.sh materials   # regenerate Content/Materials from Art/materials.py
python3 Tools/shaders.py    # check the shader code in it, in a second and without Unreal
Tools/unreal.sh controls    # drive the interface and check what it does
Tools/unreal.sh controls fluid+sliders   # only some sections
uv run Art/map.py           # download the world map, borders and town names again
Tools/unreal.sh shots       # render fixed moments to Saved/Shots, with frame times and shader errors
Tools/unreal.sh shots ries+14   # only some presets or shot numbers
```

On Windows, use `Tools/unreal.ps1` in place of `unreal.sh`.

After running `materials`, run `shots` twice before trusting the output: the first pass compiles shaders and the second reads them from cache.

`shots` renders offscreen and is the check for anything visual. `Tools/sheet.py` combines the images into a contact sheet.
