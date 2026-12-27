# Fluid simulation of large impacts

For asteroids of 10 km or more, on land or under water shallower than a fifth of their diameter, the program simulates the rock itself. Under such a blow it flows like a fluid, then stiffens again. The crater, splash, shock wave, rebound and debris come out of the motion, and so does the final shape of the crater. No crater formula is used.

It is a coarse simulation meant to be watched and explored. The large features are meaningful. Anything smaller than a few particles is not, and the particles are a fifth to a tenth of the asteroid's diameter.

## Rock (`Fluid`)

| Part | Method |
|---|---|
| Motion | Smoothed particle hydrodynamics (SPH) in three dimensions, Wendland C2 kernel, smoothing length 1.3 particle spacings |
| Shocks | Monaghan's artificial viscosity, 1.5 and 3, as used for planetary impacts in [arXiv:2512.15136](https://arxiv.org/abs/2512.15136) |
| Rock | Tillotson equation of state. Granite for the crust and stony asteroids, olivine for the mantle, iron for asteroids denser than 6000 kg/m³. Parameters from Table A1 of Reinhardt & Stadel (2017), [arXiv:1701.08296](https://arxiv.org/abs/1701.08296), with the density at rest changed to suit the scenario, and the stiffness of the crust and asteroid with it |
| Strength | Broken rock rubs like a heap of sand, the harder the more it is squeezed: friction 0.8, levelling off at 3.5 GPa and fading towards the melting point, as in [Collins et al. (2004)](https://doi.org/10.1111/j.1945-5100.2004.tb00337.x) with the values of [Meier et al. (2026)](https://arxiv.org/abs/2603.19764). The stress turns with the rock |
| Flow after the shock | Rock that shakes hard enough slips under its own weight for a while: the block model of acoustic fluidisation, with the values [Hay et al. (2024)](https://doi.org/10.1029/2024JE008544) recommend for craters on Earth. Without it a large crater would stay a deep bowl |
| Heat | Each particle does its own share of the squeezing work, as in Price (2012), so none can be cooled below zero |
| Ground | 35 km of crust, or one layer of particles if that is thicker, over mantle of 3300 kg/m³, squeezed by its own weight without extra heat, following Earth's curve |
| Gravity | Towards Earth's centre: constant below the surface, inverse square above |
| Edges | A round patch 12 to 19 asteroid diameters wide, enough for the finished crater and its rim, and 4 deep, limited to 45% of Earth's radius. Waves are damped in its outer part |
| Time steps | Velocity Verlet, 0.3 of the time a sound wave takes to cross a smoothing length |

**Aim.** The middle of the asteroid is sent through the chosen point at the chosen speed and angle, following its orbit back to where it first touches the ground. A crater opens one to two diameters beyond that first contact. An asteroid that comes in very flat would touch down far short of the point and skip off again, so contact is never allowed to be more than two diameters short. Craters of stony asteroids of 30 to 500 km at 5 to 60 degrees then open within a diameter of the point.

**Melt and vapour.** Rock melts between the solidus and liquidus of [Manske et al. (2025)](https://arxiv.org/abs/2506.18718), which rise with pressure, and melting takes 400 kJ/kg. It boils only once it has room, between the two energies of the Tillotson equation. The 500 km preset melts about 24 times the asteroid's mass. The paper finds at least 5.8 times for cold mantle at 15 km/s and several times that where the mantle is hot.

### Checks

`Tests/FluidTests.cpp` runs these.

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

**Crater size.** The hole is widest some tens of seconds after the impact. The laws are Eqs. 21 and 27 of [Collins et al. (2005)](https://doi.org/10.1111/j.1945-5100.2005.tb00157.x), for rock.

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

**Debris.** The same Chicxulub, against what has been found and against the formulas that smaller asteroids use:

| Distance | Found ([Schulte et al. 2010](https://doi.org/10.1126/science.1177265)) | Simulated | Formulas |
|---|---|---|---|
| 300 km | 10 to 80 m | 64 m | 35 m |
| 700 km | 0.1 to 10 m | 2.5 m | 2.7 m |
| 2,250 km | 1 to 10 cm | 6 cm | 8 cm |
| 4,500 km | 1 to 10 cm | 1.2 cm | 1.0 cm |
| 9,500 km | millimetres | 4.9 mm | 1.1 mm |

Rock of 2,700 kg/m³ is assumed here to turn weight into thickness.

### Limits

- **How long shaken rock flows is not known from first principles.** The values come from matching craters on Earth and the Moon, and nobody has measured the shaking itself. The final shape rests on them, and the first minutes do not.
- **Rock is broken from the start.** The strength of unbroken rock is left out, which would matter only for craters much smaller than these.
- **No heat lost to the sky or by conduction** inside the simulation. The cooling skin described under "How hot it looks" is added when drawing.
- **Vapour keeps its heat as it spreads out.** Real vapour turns part of it into speed, so the spray stays bright for longer than it should.
- **Temperature is approximate:** heat above the undisturbed state divided by 1200 J/kg/K, held steady while rock boils (449 for iron). Single particles at the first contact read far too hot.
- **No ocean.** Water depth does not change the simulated rock.
- **Earth does not react as a whole.** The core, global seismic waves and any change in Earth's rotation are left out.
- **Porous rock is not crushed.** A light asteroid is simply lighter rock.
- **Artificial viscosity** is held back where rock only slides past itself ([Balsara 1995](https://doi.org/10.1016/S0021-9991(95)90221-X)), but still warms it a little more than it should.
- **Gravity is Earth's alone.** Rock does not attract rock, so nothing orbiting can gather into a moon.

## Air (`Air`)

The air is thinner than one particle, so it is a separate layer that the rock drives. It does not push back.

**Blast.** Air is averaged from the ground to space, which gives the equations of a gas in two dimensions with a heat-capacity ratio of 9/7. The edge of the flying sheet of rock pushes it like a piston, and falling debris heats it.

**Hot air** gives off heat radiation upwards and downwards until it is back to normal. A whole column of air shines at 78% of a black body, the value that keeps today's ground at 288 K (Hartmann 2016). Above 7800 K a glowing skin holds the light back, as in nuclear fireballs (Pittock et al. 1986). The air is followed for 24 hours, because the blast takes 17 hours to reach the far side of the planet.

**Falling debris.** Each lump follows its orbit back to the atmosphere, where its motion turns into heat radiation. This is the mechanism of Melosh et al. (1990). Earlier debris shades the ground from later debris, as in Goldin & Melosh (2009).

A lump stands for a cloud of fragments, so it is spread as far as its nearest neighbours, but by no more than half the distance and half the time it has travelled. Rock high up in the crater's rising wall does not count until it has come apart, which is where it fills less than half of the space.

| Check (`Tests/AirTests.cpp`) | Result | Reference |
|---|---|---|
| Energy budget | Closes to 1e-9 | exact |
| Shock tube and piston | Pressure and speed within 0.2% | exact |
| Speed of weak waves | 318.1 m/s | 318.2 ± 6 m/s, [Hunga Tonga 2022](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC9492537/) |
| Chicxulub heat at the ground, peak | 9.4 kW/m² | about 6, [Goldin & Melosh 2009](https://www.lpi.usra.edu/meetings/lpsc2009/pdf/2342.pdf) |
| Chicxulub heat above 1.4 kW/m² | 36 minutes | 25 minutes, same source |

**Whole planet and one place.** The mean air temperature is an average by weight, from the ground to the top of the air, starting from 273 K. The panel adds the change to a normal 15 °C at the ground. Averages leave out ground buried by the first sheet of rock. The figures for one place are the worst of the whole day there, with their times.

**Colour of the sky.** The temperature is the one that accounts for the heat sent to space, so the sky never shines brighter than a black body.

The heat is higher than the reference because nearly all the incoming energy is radiated here, against about a third in their run. This was not tuned away.

### Limits

- Heated air rises instead of adding pressure, and the sharp peak in the first minute behind the front is not modelled. With a 200 m/s wind the model gives 0.8 atm where the brief peak would be 1.2.
- The glow of hot air is the same at every height and takes no account of steam or dust, which would cool the air faster and shade the ground.
- Air has one temperature from bottom to top. After the largest impacts the air near the ground would be cooler than this at first and the air above hotter.
- The ground does not warm up or give heat back.
- Falling debris is taken to give off its heat right at the top. Where it falls so fast that the fresh layer is opaque, more heat reaches the ground than calculated.
- The glowing layer never looks hotter than 2300 K. Clouds of condensing rock hide anything hotter ([Sleep, Zahnle & Neuhoff 2001](https://www.ncbi.nlm.nih.gov/pmc/articles/PMC31109/)).
- Droplets are taken as 0.25 mm wide, the size found after Chicxulub.
- Once the rock outweighs the air, how much heat reaches the ground depends on a blend that has no source. Treat heat at the ground for asteroids of 50 to 200 km as an order of magnitude.
- For the largest asteroids the share of energy stopped by the air is a lower limit.
- Fires, dust, clouds, weather and climate are left out.
- Detail in the sky finer than about 1000 km is not meaningful.

## From particles to picture

| Visual | Calculation |
|---|---|
| Rock surface | Where rock fills half of the space around a point. Where the ground has come to rest, its height is averaged over one and a half particle spacings, or every single particle that landed would stand there as a hill |
| Map on the rock | Looked up where each piece of rock came from, so the continents are carried along and torn apart |
| Glow | Planck's law as the eye sees it, at the temperature of the skin (below), with brightness compressed as described in [PHYSICS.md](PHYSICS.md) |
| Spray | Each particle in flight, spread half way to its neighbours and drawn as seven streaks along its path. It keeps to its orbit after the rock simulation ends |
| Cutaway | Ground on the near side of the path is left out. The cut face shows pressure above the weight of the rock overhead, 1 to 300 GPa on a logarithmic scale, and the heat inside |
| Buried ground | Debris that has come down there by then: 5 cm hide the land, 60 m the sea. Inside the simulated patch, as much as at its edge |
| Glowing sky | Temperature and cover of the falling debris, drawn half as opaque as calculated so the ground stays visible |
| Blast ring | The furthest place where the air pressure has changed by 1 kPa |

### How hot it looks

The outside of hot rock cools within seconds, while stretching keeps exposing the hot inside. Both are calculated.

- **Rock hotter than 2300 K** boils when the pressure comes off, and clouds of it condensing hide anything hotter.
- **Spray** loses heat by radiation working its way out through 0.25 mm droplets. If the inside is at T and the surface has been exposed for a time t, it looks like T (1 + 1.5 x)^(-1/8), where x is the heat radiated at T in that time, times the opacity, over the heat each kilogram gives up. Heat held by vapour counts. This matches a full solution of the radiation within 3% after 10 seconds and 9% after one (`Tests/CoreTests.cpp`). Rock at 2300 K looks like 1790 K after a second and 1090 K after a minute. Vapour with the heat of 8000 K still looks like 1440 K after a minute.
- **Molten ground** has a skin where heat conducted from below equals heat radiated away, as in [PHYSICS.md](PHYSICS.md).
- **Age of the surface.** A cloud flying apart grows in area with the square of time, and the crater roughly in step with time. That gives the share of the surface exposed within any period. Where the young parts are is not calculated, so noise places them along cracks.

Glowing spray does not light the ground beneath it, so torn rock in shadow is darker than it should be.

For looks only: the raggedness of the spray, the pattern of the cracks, the texture of broken rock, the clouds, and the asteroid's craters. The cratered surface stays on until the shock from the front would have crossed most of the asteroid.
