# Fluid simulation of large impacts

For asteroids of 10 km or more, on land or under water shallower than a fifth of their diameter, the program simulates the rock itself. Under such a blow it flows like a fluid, then stiffens again. The crater, splash, shock wave, rebound and debris come out of the motion, and so does the final shape of the crater. No crater formula is used.

This is a coarse simulation built to be watched and explored. Large features are meaningful, while details smaller than a few particles (each a fifth to a tenth of the asteroid's width) are not.

## Rock (`Fluid`)

| Part | Method |
|---|---|
| Motion | Smoothed particle hydrodynamics (SPH) in three dimensions, Wendland C2 kernel, smoothing length 1.3 particle spacings |
| Shocks | Monaghan's artificial viscosity, 1.5 and 3, as used for planetary impacts in [arXiv:2512.15136](https://arxiv.org/abs/2512.15136) |
| Rock | Tillotson equation of state: granite for the crust and stony asteroids, olivine for the mantle, iron for asteroids denser than 6000 kg/m³. Parameters come from Table A1 of Reinhardt & Stadel (2017), [arXiv:1701.08296](https://arxiv.org/abs/1701.08296), with rest density changed to suit the scenario, and the stiffness of the crust and asteroid with it |
| Strength | Broken rock rubs like a heap of sand, more strongly the harder it is squeezed: friction 0.8, levelling off at 3.5 GPa and fading towards melting, as in [Collins et al. (2004)](https://doi.org/10.1111/j.1945-5100.2004.tb00337.x) with values from [Meier et al. (2026)](https://arxiv.org/abs/2603.19764). Stress turns with the rock |
| Flow after the shock | Hard-shaken rock slips under its own weight for a while using the block model of acoustic fluidisation, with values [Hay et al. (2024)](https://doi.org/10.1029/2024JE008544) recommend for craters on the Earth. Without it a large crater stays a deep bowl |
| Heat | Each particle does its own share of the squeezing work (Price 2012), so none can cool below zero |
| Ground | 35 km of crust (or one particle layer if thicker) over mantle at 3300 kg/m³, compressed by its own weight without extra heat, following the Earth's curve |
| Gravity | Towards the Earth's centre: constant below the surface and inverse square above |
| Edges | A round patch 12 to 19 asteroid diameters wide (room for the finished crater and rim) and 4 deep, capped at 45% of the Earth's radius, with waves damped near the outer edge |
| Time steps | Velocity Verlet at 0.3 of the time a sound wave takes to cross a smoothing length |

**Aim.** The asteroid's centre is aimed through the chosen point at the chosen speed and angle, then traced back along its orbit to first ground contact. Because a crater opens one to two diameters past first contact, a very shallow asteroid would touch down far short and skip off, so contact is kept within two diameters of the aim point. Craters of stony asteroids of 30 to 500 km at 5 to 60 degrees then open within one diameter of the target.

**Melt and vapour.** Rock melts between the solidus and liquidus of [Manske et al. (2025)](https://arxiv.org/abs/2506.18718), which rise with pressure, and melting takes 400 kJ/kg. It boils only once it has room, between the two energies of the Tillotson equation. The 500 km preset melts about 24 times the asteroid's mass. The paper finds at least 5.8 times for cold mantle at 15 km/s and several times that where the mantle is hot.

### Checks

`Tests/FluidTests.cpp` runs the checks below:

| Check | Result |
|---|---|
| Shock pressure in granite and olivine at 2, 6 and 12 km/s | Within 5% of the exact Rankine-Hugoniot value, from 30 to 1000 GPa |
| Shock density | Within 5%, or 5.03% for olivine at 12 km/s |
| Shock heating | Up to 19% high within four particles of a sudden contact, a known weakness of artificial viscosity. It falls to about 5% by six particles away |
| Energy | Drifts by less than 0.1% of the impact energy over a whole event |
| Undisturbed ground | Moves at 10 m/s at a 500 km scale and at 2 m/s at a 50 km scale, once the start has settled |
| Aim, 5 to 90 degrees, 30 and 500 km | Heads for the chosen point, or touches down two diameters short of it |
| 72 km/s, 5 degrees, iron into light ground | No particle ends up with less than no heat, and energy still closes |
| Debris orbits | 19 lumps came down within 2 s, 0.3% of the distance and 0.7% of the energy predicted. None was missed |
| Ripples across the ground | A quarter of a swing takes 4% longer than the exact answer |
| Heaps | Columns of sand 0.8, 1.5 and 2.5 radii tall slump to 1.75, 2.6 and 3.5 radii. Experiments give 1.99, 2.86 and 3.53 ([Lube et al. 2004](https://www.cambridge.org/core/journals/journal-of-fluid-mechanics/article/axisymmetric-collapses-of-granular-columns/63A4EB819D115C4BD6123708E454BBE7)) |
| Number of threads | Does not change the result at all |

**Crater size.** The cavity reaches its widest some tens of seconds after impact. The scaling laws are Eqs. 21 and 27 of [Collins et al. (2005)](https://doi.org/10.1111/j.1945-5100.2005.tb00157.x) for rock:

| Asteroid | Hole at its widest | Law | Finished crater | Law |
|---|---|---|---|---|
| 10 km, 20 km/s, 45 degrees | 64 km | 64 km | 118 km | 111 km |
| 14.4 km, 12 km/s, straight down | 71 km | 76 km | 147 km | 135 km |
| 18 km, 20 km/s, 45 degrees (Chicxulub) | 109 km | 101 km | 234 km | 186 km |
| 30 km, 20 km/s, 45 degrees | 178 km | 151 km | 354 km | 291 km |
| 150 km, 20 km/s, 45 degrees | 599 km | 529 km | 1,410 km | 1,203 km |
| 300 km, 20 km/s, 30 degrees | 936 km | 810 km | not followed that far | |
| 300 km, 20 km/s, straight down | 1,085 km | 1,020 km | not followed that far | |

Then the floor rises, the walls slide in and a rim stands up around it. Chicxulub settles within seven minutes to 234 km from crest to crest. The real one is 180 to 200 km wide ([Schulte et al. 2010](https://doi.org/10.1126/science.1177265)). The particles are 3.6 km apart and the rim is low and broad, so the place of its crest can be off by about a tenth, and its height is not to be trusted. In a narrower patch of ground the rim runs into the edge.

The 14.4 km asteroid settles at 147 km. A finer simulation of the same impact gave 143.6 km ([Hay et al. 2024](https://doi.org/10.1029/2024JE008544)), and the law of Collins et al. gives 135 km. Our numbers for shaken rock come from that paper, so this checks that the method works and not that the numbers are right.

A 30 km comet of ice that comes in at 5 degrees only grazes the ground and digs 0.9 diameters wide, where the law has 1.6. The law was fitted to steeper impacts.

**Debris.** The same Chicxulub run, against what has been found and against the formulas smaller asteroids use:

| Distance | Found ([Schulte et al. 2010](https://doi.org/10.1126/science.1177265)) | Simulated | Formulas |
|---|---|---|---|
| 300 km | 10 to 80 m | 64 m | 35 m |
| 700 km | 0.1 to 10 m | 2.5 m | 2.7 m |
| 2,250 km | 1 to 10 cm | 6 cm | 8 cm |
| 4,500 km | 1 to 10 cm | 1.2 cm | 1.0 cm |
| 9,500 km | millimetres | 4.9 mm | 1.1 mm |

Weight converts to deposit thickness using rock at 2,700 kg/m³.

### Limits

- **How long shaken rock flows is not known from first principles.** The values come from matching craters on Earth and the Moon, and nobody has measured the shaking itself. The final shape rests on them, and the first minutes do not.
- **Rock is broken from the start.** Intact rock strength is left out, which only matters for much smaller craters.
- **No heat lost to the sky or by conduction** during the simulation. The cooling surface layer under "How hot it looks" is applied only when drawing.
- **Vapour keeps its heat as it spreads out.** Real vapour turns part of it into expansion speed, so spray stays bright too long.
- **Temperature is approximate:** excess heat divided by 1200 J/kg/K (449 for iron), held steady during boiling, with single particles at first contact reading far too hot.
- **No ocean.** Water depth does not affect the simulated rock.
- **Earth does not react as a whole.** The core, global seismic waves and changes to the Earth's spin are left out.
- **Porous rock is not crushed.** A light asteroid is simply lighter rock.
- **Artificial viscosity** is reduced where rock only shears past itself ([Balsara 1995](https://doi.org/10.1016/S0021-9991(95)90221-X)), yet still warms it slightly too much.
- **Gravity is Earth's alone.** Rock does not attract rock, so orbiting debris cannot clump into a moon.

## Air (`Air`)

The air is thinner than one particle, so it runs as a separate layer that the rock drives. The air does not push back.

**Blast.** Air is averaged from the ground to space, which gives the equations of a gas in two dimensions with a heat-capacity ratio of 9/7. The edge of the flying sheet of rock pushes it like a piston, and falling debris heats it.

**Hot air** radiates upwards and downwards until it cools back to normal. A full air column shines at 78% of a black body, which keeps today's surface at 288 K (Hartmann 2016). Above 7800 K a glowing skin traps light inside as in nuclear fireballs (Pittock et al. 1986). The run lasts 24 hours so the blast has time to reach the far side of the planet (about 17 hours).

**Falling debris.** Each rock lump follows its orbit back into the atmosphere, where its motion turns into heat radiation (Melosh et al. 1990), and earlier debris shades the ground from later arrivals (Goldin & Melosh 2009).

Because each lump represents a cloud of fragments, it spreads out to its nearest neighbours, but by no more than half the distance and half the time it travelled. Rock high inside the rising crater wall does not count until it breaks apart, where it fills less than half of space.

| Check (`Tests/AirTests.cpp`) | Result | Reference |
|---|---|---|
| Energy budget | Closes to 1e-9 | exact |
| Shock tube and piston | Pressure and speed within 0.2% | exact |
| Speed of weak waves | 318.1 m/s | 318.2 ± 6 m/s, [Hunga Tonga 2022](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC9492537/) |
| Chicxulub heat at the ground, peak | 9.4 kW/m² | about 6, [Goldin & Melosh 2009](https://www.lpi.usra.edu/meetings/lpsc2009/pdf/2342.pdf) |
| Chicxulub heat above 1.4 kW/m² | 36 minutes | 25 minutes, same source |

**Whole planet and one place.** The mean air temperature is an average by weight, from the ground to the top of the air, starting from 273 K. The panel adds the change to a normal 15 °C at the ground. Averages leave out ground buried by the first sheet of rock. The figures for one place are the worst of the whole day there, with their times.

**Colour of the sky.** The temperature is the one that accounts for the heat sent to space, so the sky never shines brighter than a black body.

Ground heat runs higher than Goldin & Melosh because almost all incoming energy radiates away here, compared with about a third in their run. We left that unadjusted.

### Limits

- Heated air rises instead of adding pressure, and the sharp peak in the first minute behind the front is not modelled. With a 200 m/s wind the model gives 0.8 atm where the brief peak would be 1.2.
- Hot-air radiation is uniform with height and ignores steam or dust, which would cool the air faster and shade the ground.
- Air has one temperature from bottom to top. After the largest impacts the air near the ground would be cooler than this at first and the air above hotter.
- The ground neither warms up nor radiates heat back.
- Falling debris is taken to give off its heat right at the top. Where it falls so fast that the fresh layer is opaque, more heat reaches the ground than calculated.
- Condensing rock clouds cap the visible sky glow at 2300 K ([Sleep, Zahnle & Neuhoff 2001](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC31109/)).
- Droplets are set to 0.25 mm, the size found after Chicxulub.
- Once the rock outweighs the air, how much heat reaches the ground depends on a blend that has no source. Treat heat at the ground for asteroids of 50 to 200 km as an order of magnitude.
- For the largest asteroids, the share of energy absorbed by the air is a lower bound.
- Fires, dust, clouds, weather and climate are left out.
- Sky features finer than about 1000 km are not meaningful.

## From particles to picture

| Visual | Calculation |
|---|---|
| Rock surface | Drawn where rock fills half the surrounding space. Once settled, height is averaged over one and a half particle spacings so individual landed particles do not look like hills |
| Map on the rock | Looked up from where each rock piece started, so continents get carried along and torn apart |
| Glow | Planck's law as the eye sees it at skin temperature (below), with brightness compressed as in [PHYSICS.md](PHYSICS.md) |
| Spray | Each particle in flight, spread half way to its neighbours and drawn as seven streaks along its path. It keeps to its orbit after the rock simulation ends |
| Cutaway | Ground on the near side of the path is left out. The cut face shows pressure above the weight of the rock overhead, 1 to 300 GPa on a logarithmic scale, and the heat inside |
| Buried ground | Debris that has come down there by then: 5 cm hides the land, 60 m the sea. Inside the simulated patch, it is set to match the edge |
| Glowing sky | Temperature and coverage of falling debris, drawn half as opaque as calculated so the ground stays visible |
| Blast ring | Furthest point where air pressure has shifted by 1 kPa |

### How hot it looks

Hot rock cools at the surface within seconds while stretching keeps exposing hot rock beneath. Both are calculated:

- **Rock hotter than 2300 K** boils once pressure drops, and clouds of condensing rock hide anything hotter.
- **Spray** loses heat by radiation working its way out through 0.25 mm droplets. If the inside is at T and the surface has been exposed for a time t, it looks like T (1 + 1.5 x)^(-1/8), where x is the heat radiated at T in that time, times the opacity, over the heat each kilogram gives up. Heat held by vapour counts. This matches a full solution of the radiation within 3% after 10 seconds and 9% after one (`Tests/CoreTests.cpp`). Rock at 2300 K looks like 1790 K after a second and 1090 K after a minute. Vapour with the heat of 8000 K still looks like 1440 K after a minute.
- **Molten ground** forms a skin where heat conducted from below balances radiation, as in [PHYSICS.md](PHYSICS.md).
- **Age of the surface.** A flying debris cloud grows in area with the square of time, and the crater roughly linearly with time, which gives the share of surface exposed within any window. Where the young parts are is not calculated, so noise places them along cracks.

Glowing spray does not light the ground below it, so torn rock in shadow looks darker than it would in reality.

For looks only: the raggedness of the spray, the pattern of the cracks, the texture of broken rock, the clouds, and the asteroid's craters. The cratered surface stays on until the shock from the front would have crossed most of the asteroid.
