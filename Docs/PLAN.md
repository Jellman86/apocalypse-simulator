# Fluid simulation plan

Goal: for large impacts, replace formulas that drive the picture with a real fluid simulation. The crater,
splash, shock wave and debris must come out of the motion. The user can change the impact point, size and
speed and watch the result.

| # | Part | Files | Done when |
|---|---|---|---|
| 1 | Rock solver: 3D SPH, Tillotson rock, crust over mantle, gravity to Earth's centre | `ImpactCore/Fluid.*` | Still crust stays still. Energy drift is under 2% of the impact energy. Shocks match the Hugoniot relations. The cavity agrees with the scaling law within its quoted range. |
| 2 | Surface: a mesh of the fluid, with temperature and original map position at each point | `ImpactCore/FluidSurface.*` | A flat crust gives a flat surface; an isolated ball gives a closed one |
| 3 | Air: blast around the globe, and debris heating the sky as it falls back | `ImpactCore/Air.*` | Conserves mass and energy, matches a known blast solution and the published global heat pulse |
| 4 | Controls: click the globe to choose the impact point; size, speed, angle and heading | `Impactor/ImpactMode.*`, `ImpactPanel.*` | An automated run drives each control and checks the result |
| 5 | Picture: solver runs in the background, the view plays it back as it is computed | `Impactor/ImpactScene.*` | Any change restarts the simulation, and the view stays responsive |
| 6 | Report and docs: exports from the fluid run, limits stated | `Report.*`, `Docs/PHYSICS.md` | Resolution and measured errors are in the report |

Limits accepted from the start:

- Rock had no strength at first, so it was for impacts large enough that gravity dominates. Step 10 changed that.
  Impacts by asteroids under 10 km keep the scaling-law model, because the air and cold crust matter to them.
- Particles are a sixth to a tenth of the asteroid's diameter. Large features are meaningful; fine ones are not.
- The air is only 8 km deep, thinner than one particle, so it is a separate layer driven by the rock.

# Real numbers, anywhere on Earth

Goal: choose where it hits, and read off what happens to the whole planet and to one place, such as your home. Numbers
come first; the look of things is polished last.

| # | Part | Done when |
|---|---|---|
| 7 | Done. The real map: satellite ground, borders, towns, and a place of your own | A search or a click sets either place, and the view from yours can be shown |
| 8 | Done. World and local numbers: air temperature, winds, heat, shaking, debris | Panel and exports give each now and at its worst, with its time |
| 8b | Done. A step-by-step start: what it is, what it is made of, size and mass, speed, angle and direction with the path drawn as a dotted line, where it hits, where you are, then Simulate. Typical values recommended at each step | An automated run goes through every step |
| 8c | Done. The blast of asteroids that burst in the air, simulated in three dimensions | The forest at Tunguska falls in the shape of a butterfly by itself, and the pressure and windows are compared with what was measured |
| 8d | Done. How much the falling debris heats the air, everywhere on Earth | Agrees with the published study within what its inputs allow |
| 8e | Done. A simpler interface: three screens in place of the step-by-step start, and maps coloured by wind, pressure, air temperature and more | An automated run works every control, and the colours under the pointer match the numbers |
| 8f | Done. Everything that takes longer than a moment shows a progress bar with a percentage, about how long is left, and what the picture and numbers are until then | An automated run follows the bars: they appear, never go back, move evenly and go away |
| 8h | Done. Everything is worked out first, behind a loading screen of the model's own formulas, and can be stopped early. Then it plays without a hitch, and the aftermath can be looked into | An automated run goes from the settings to the aftermath and back, stops a run halfway and starts it again |
| 8g | Done. Splash of an asteroid in a deep sea: the hole, the column of water, rings and spray | Water and energy are kept, and waves are as high as published ones |
| 9 | Done. Impacts into water: real sea depths, tsunami height and arrival at any coast | Matches published tsunami tests |
| 10 | Done. Rock with strength, so that craters settle and smaller asteroids can be simulated | Craters match a published strength model |
| 11 | Done. Phase two: nuclear explosions. Choose the yield, place and height of burst; get the blast, heat, prompt radiation and fallout at your place | Matches the published effects tables |
| 11b | Done. Rings on the map for every effect, for nuclear explosions and asteroids alike: where buildings fall, skin burns, windows break. Each is named, can be switched off, and says how many people live inside | A ring's edge agrees with the numbers at a town standing on it |
| 11c | Done. Several warheads on one place, and war plans that have been published by governments and historians, each with its source and with what is guesswork marked as such | Blast comes from the strongest at each place, and radiation and fallout add up |
| 11d | Done. A check of the whole thing: every distance against independent published figures, and a walk through every screen | Differences are listed in the docs with their reasons |
| 11e | In part. The mushroom cloud is simulated, for bombs and for asteroids that turn rock into hot gas. Effects, as good as Unreal can make them. The model still sets every size, time, heat and brightness | Each effect says which number drives it |
| 12 | Full documentation with pictures | A newcomer can install it, use it and see how good the numbers are |
| 13 | A Mac app and a Windows installer, built whenever a release is published | Each opens on a computer without Unreal |
| 14 | Done. The whole interface in several languages | Nothing is left in English, and no text is cut off |
| 15 | An iPad version | It runs on an iPad, with buttons large enough for fingers |
| 16 | In part. Earthquakes, exploding stars, volcanoes, solar storms, passing stars, an Earth that stops turning, a Sun that dims or goes out, a Moon that comes closer, a comet in pieces and the years after a nuclear war or an asteroid. Then the others on the [roadmap](ROADMAP.md) | Each as well sourced as the first two |
