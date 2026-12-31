# Fluid simulation plan

Goal: replace the formulas driving the visuals of large impacts with a physical fluid simulation, so the crater, splash, shock wave and debris emerge directly from the rock's motion as the user adjusts impact location, size and speed.

| # | Part | Files | Done when |
|---|---|---|---|
| 1 | Rock solver: 3D SPH, Tillotson rock, crust over mantle, gravity to the Earth's centre | `ImpactCore/Fluid.*` | Still crust stays still. Energy drift stays under 2% of impact energy. Shocks match Hugoniot relations, and the cavity agrees with the scaling law within its quoted range. |
| 2 | Surface: a mesh of the fluid, with temperature and original map position at each point | `ImpactCore/FluidSurface.*` | A flat crust gives a flat surface, and an isolated ball gives a closed one |
| 3 | Air: blast around the globe, and debris heating the sky as it falls back | `ImpactCore/Air.*` | Conserves mass and energy, matches a known blast solution and the published global heat pulse |
| 4 | Controls: click the globe to choose the impact point, and set size, speed, angle and heading | `Impactor/ImpactMode.*`, `ImpactPanel.*` | An automated run drives each control and checks the result |
| 5 | Picture: solver runs in the background while the view plays frames as they arrive | `Impactor/ImpactScene.*` | Any setting change restarts the simulation while the view stays responsive |
| 6 | Report and docs: exports from the fluid run, limits stated | `Report.*`, `Docs/PHYSICS.md` | Resolution and measured errors are in the report |

Limits accepted from the start:

- Rock began without strength, so the first version covered only impacts large enough that gravity dominates (step 10 added strength). Asteroids under 10 km stay on the scaling-law model because the atmosphere and cold crust matter at that scale.
- Particles span a sixth to a tenth of the asteroid's diameter, so large features are meaningful while fine ones are not.
- At 8 km thick, the air is thinner than a single rock particle and runs as a separate layer driven by the rock.

# Real numbers, anywhere on Earth

Goal: pick any impact site and see what happens to both the whole planet and one chosen place such as your home. Numbers come first, and visuals are polished last.

| # | Part | Done when |
|---|---|---|
| 7 | Done. Real map: satellite ground, borders, towns and your own location | Search or map click sets either place, and the view from your place works |
| 8 | Done. World and local numbers: air temperature, winds, heat, shaking, debris | Panel and exports give each now and at its worst, with its time |
| 8b | Done. A step-by-step start: what it is, what it is made of, size and mass, speed, angle and direction with the path drawn as a dotted line, where it hits, where you are, then Simulate. Typical values recommended at each step | An automated run goes through every step |
| 8c | Done. The blast of asteroids that burst in the air, simulated in three dimensions | The forest at Tunguska falls in the shape of a butterfly by itself, and the pressure and windows are compared with what was measured |
| 8d | Done. Global air heating from falling debris | Agrees with the published study within what its inputs allow |
| 8e | Done. Simpler interface: three screens instead of the step-by-step wizard, plus maps coloured by wind, pressure, air temperature and more | An automated run exercises every control and checks that map colours match values under the pointer |
| 8f | Done. Everything that takes longer than a moment shows a progress bar with a percentage, about how long is left, and what the picture and numbers are until then | An automated run follows the bars: they appear, never go back, move evenly and go away |
| 8h | Done. Everything is worked out first, behind a loading screen of the model's own formulas, and can be stopped early. Then it plays without a hitch, and the aftermath can be looked into | An automated run goes from the settings to the aftermath and back, stops a run halfway and starts it again |
| 8g | Done. Deep-water splash: cavity, central column, rings and spray | Water and energy are conserved, and wave heights match published bounds |
| 9 | Done. Ocean impacts: real sea depths, tsunami height and arrival at any coast | Matches published tsunami tests |
| 10 | Done. Rock with strength so craters settle and smaller asteroids can be simulated | Craters match a published strength model |
| 11 | Done. Phase two: nuclear explosions. Choose the yield, place and height of burst, and get the blast, heat, prompt radiation and fallout at your place | Matches the published effects tables |
| 11b | Done. Rings on the map for every effect, for nuclear explosions and asteroids alike: where buildings fall, skin burns, windows break. Each is named, can be switched off, and says how many people live inside | A ring's edge agrees with the numbers at a town standing on it |
| 11c | Done. Multiple warheads on one target plus published Cold War plans, each with its source and assumptions flagged | Blast uses the strongest burst at each spot while radiation and fallout add up |
| 11d | Done. A check of the whole thing: every distance against independent published figures, and a walk through every screen | Differences are listed in the docs with their reasons |
| 11e | In part. The mushroom cloud is simulated, for bombs and for asteroids that turn rock into hot gas. Effects, as good as Unreal can make them. The model still sets every size, time, heat and brightness | Each effect says which number drives it |
| 11f | Done. The real town under the bomb with its hills, a map of the people killed over time, and mushroom clouds one can cut open | Every colour on the map and in the cloud agrees with the value under the pointer |
| 11g | Done. The ready-made events ship already worked out, and what somebody simulates is kept | What comes from a file is the same as what is worked out again |
| 12 | Full documentation with pictures | A newcomer can install the app, use it and judge how reliable the numbers are |
| 13 | Done. A Mac app and a Windows installer for every release | Each opens on a computer without Unreal |
| 14 | Done. The whole interface in several languages | Nothing is left in English, and no text is cut off |
| 15 | iPad version | Runs on an iPad with controls sized for touch |
| 16 | In part. Earthquakes, exploding stars, volcanoes, solar storms, passing stars, an Earth that stops turning, a Sun that dims or goes out, a Moon that comes closer, a comet in pieces and the years after a nuclear war or an asteroid. Then the others on the [roadmap](ROADMAP.md) | Each as well sourced as the first two |
