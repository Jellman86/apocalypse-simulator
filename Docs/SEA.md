# Tsunamis

The program follows the water of all the oceans for 24 hours after an impact or an earthquake, over the real sea floor. Waves start from the hole in the water, the debris landing on the sea and the air blast. An impact on land can therefore raise waves too. In an earthquake the sea floor itself moves, which [QUAKES.md](QUAKES.md) describes, with a comparison of eight real tsunamis.

It is for education and exploration. Do not use it for emergency planning. Published estimates of asteroid tsunamis differ widely, and this model does not settle that.

## Sea floor (`Relief`)

`Art/relief.py` averages [ETOPO 2022](https://doi.org/10.25921/fd45-gt74) (NOAA, 1 arc minute) to 2160 x 1080 cells, 18 km apart at the equator, and writes `Content/Data/Relief.bin`. Each cell is sea or land, whichever fills more of it, with the average height of that part. Coasts come from Natural Earth. Lakes, and low land without a way through to the sea, count as land.

## Water (`ShallowWater`)

| Part | Method |
|---|---|
| Motion | Nonlinear shallow-water equations: the water moves as one from top to bottom |
| Grid | Latitude and longitude, with its poles moved onto Greenland (74 N, 40 W) and Antarctica. The usual poles would need very short steps in the Arctic Ocean. By default 1152 x 576 cells, 35 km wide. Earthquakes use twice as many each way on a computer, because their waves are shorter |
| Scheme | Finite volume on a staggered grid. Speeds step first, then depths. Momentum is conserved across bores as in [Stelling & Duinmeijer (2003)](https://doi.org/10.1002/fld.537), Eqs. 12-16, with a van Leer limiter |
| Still water | Speeds depend on differences in the height of the surface, so water at rest stays at rest exactly, whatever the ground does |
| Shores | A cell never gives away more water than it has. Water floods dry land and drains off it again |
| Friction | Manning, 0.025 s/m^(1/3) |
| Earth's spin | Coriolis force |
| Time steps | 0.75 of the stable limit, about 40 seconds. Narrow cells near the grid's poles move in groups |

Parts of the sea where nothing moves yet are skipped.

## What disturbs the sea (`SeaSource::fromLaws`)

[C05] is Collins, Melosh & Marcus (2005), the main source of [PHYSICS.md](PHYSICS.md).

| Source | Calculation |
|---|---|
| Hole in the water | Width from [C05], Eq. 21 with the coefficient for water, and the proportions of Eq. 25. It opens in the time something takes to fall that far, then falls in |
| Water thrown out | Lands around the hole with a depth that falls with the cube of the distance, like rock in Eq. 47. None is lost |
| Sea floor | The crater and its collapse as in `Simulation`, for as far as the debris is a metre thick (Eq. 47) |
| Debris | Pushes the sea outwards with the speed it has left after sweeping up the air in its way |
| Air blast | The pressure moves the sea like a passing weight. It comes from the air of the fluid simulation if there is one (`Air::airAt`), and otherwise from an explosion in the same air model |

**Energy of the blast.** Without the fluid simulation, the blast gets what the asteroid lost on its way down, plus a share of the rest: nine times the weight of the air over the weight of the asteroid, both per square metre, times the square of the sine of the angle. This is our own fit to eight runs of our fluid simulation (10 to 100 km, 20 to 90 degrees, 12 to 40 km/s), which it matches within a factor of 1.7. Below about 250 megatons the blast is too narrow for the air model and is left out. It would move the sea by centimetres.

## Craters too small for the grid

A crater needs at least two cells across its radius, which takes a stony asteroid of about 14 km at 20 km/s. Below that the grid would smear the wave out, so the crater wave is estimated instead. The blast is still simulated. `SeaProgress::craterWave` says which of the two was used.

| Part | Calculation |
|---|---|
| Height | Wünnemann, Collins & Weiss (2010), [RG4006](https://doi.org/10.1029/2009RG000308). High and low come from their upper bound (Eq. 7), the wave from the rim (Eqs. 9a, 9b) and the wave from the collapsing hole (Eqs. 10a, 10b). The best value is half way, as a ratio, between the bound and the rim wave |
| Arrival | The first path over the real sea floor at the speed of long waves, found by fast marching (Sethian 1996) |
| Shallow water | Green's law: height grows with depth^(-1/4). No higher than the water is deep, anywhere on the way |
| Behind land | A low test wave crosses the real sea and an endless even one. The ratio of the two scales the estimate |
| Shape | One crest and one trough, two holes long (Rumpf et al. 2017, [Eq. 40](https://arxiv.org/abs/1702.05798)) |

The half-way value, the shape and the test wave are our own choices.

Eq. 9b is printed as valid for a hole shallower than twice the asteroid's size, but the text around it means deeper. The code follows the text.

## Asteroids of 100 km and more

Their debris comes down over up to half the globe, and it throws water over the mountains.

- **The grid has cells of 70 km** for craters more than 1,120 km across. They are still eight cells across their radius, and there the speeds of more than 1 km/s allow only steps of a few seconds.
- **Films of water** a metre thick race over land in the narrow cells near the poles of the grid. There they cross no more than half a cell in a step, or the whole globe would have to wait for them. In open water nothing is held back.
- **No sea is left for a wave** if half the energy of the impact is more than 8 × 10²⁷ J. That turns all of the sea into steam as hot as the vapour of rock above it, by section 3.3 of [Zahnle et al. (2020)](https://arxiv.org/abs/2001.00095). It takes a stony asteroid of about 430 km at 17 km/s. The app then says so and works out no tsunami. Smaller ones boil part of the sea, which this model leaves out.

Nobody has published tsunamis of this size to compare with. Take the heights as a sign of how deep land would be under water, not more.

## The splash from close by (`Splash`)

The grid's cells are tens of kilometres wide, so close to the impact it shows nothing. In water deeper than a tenth of the width of the hole, only water is thrown out (a crater is dug from its uppermost third, a tenth of its width: Melosh 1989), and the picture then comes from this.

| Part | Calculation |
|---|---|
| Hole | The bowl of [C05], Eqs. 21 and 25, no deeper than the sea. It opens as time^0.36, like one in rock |
| Water around it | Falls with the cube of the distance, Eq. 47, scaled so that all of the water from the hole is there |
| Falling in | The hole is split into circular waves, and each moves at its own speed in water of that depth: [Ward & Asphaug (2000)](https://doi.org/10.1006/icar.1999.6336). The water in the middle shoots up, falls back and sends out rings |
| Spray | Flies as rock does ([PHYSICS.md](PHYSICS.md)), in drops of 6 mm, the largest that fall through air in one piece ([Villermaux & Bossa 2009](https://doi.org/10.1038/nphys1340)) |

Waves here never break, so the column in the middle is too tall: 5.8 km for the largest case tested, where the sea is 4.5 km deep. Foam is drawn where the simulated surface is steep and where spray has landed. How white it is and how it fades are not simulated.

Once the hole has fallen in, half of the energy must be in the height of the waves and half in their motion. It is, within 1%. Between 2 and 15 radii from the middle the highest wave is 0.7 to 1.4 times Eq. 7 of Wünnemann, Collins & Weiss (2010), the most that any of their experiments and simulations gave. The estimates in the results use that paper directly, not this.

## When it gets dangerous

The maps and the list of ports count the first wave from when the water moves by a centimetre, as tide gauges do. That can be an hour before anybody has to run. So on the page about your place the tsunami arrives when the sea at the nearest coast first stands half a metre above normal (`SeaAt::highSeconds`), or with the first centimetre if it never gets that high. Water that deep on land sweeps people off their feet: see [DEATHS.md](DEATHS.md#where-people-start-to-die). The recording has half the detail of the simulation, so a wave that only just gets that high counts from its crest. Where the wave of the crater is an estimate, it counts from when its front gets there.

## At the shore

The grid is too coarse for beaches. `Sea::at` gives the wave at the nearest sea cell, and two estimates from it:

- **Height at the shore:** Green's law up to the point where the wave is as high as the water is deep. The range runs from the height at sea, which is about what harbours see, to 1.6 times the estimate, the scatter found below.
- **Distance inland over flat ground:** Eq. 5 of [Ringer et al. (2020)](https://arxiv.org/abs/2009.14272), from Bryant (2014).

## Checks

`Tests/SeaTests.cpp` runs these in about 12 seconds of processor time.

| Check | Result | Reference |
|---|---|---|
| Volume of the oceans | Within 3% | 1.332 x 10^18 m³, Charette & Smith 2010 |
| Water at rest over the real sea floor, with Earth's spin | No change at all | exact |
| Dam break onto water | Depth within 0.13%, front at 490 m | 491 m, exact |
| Dam break onto dry ground | Depth within 0.09%, front at 588 m | 589 m, exact |
| Water sloshing in a basin, 20 times | Keeps 99.99% of its energy | exact |
| Wave flooding islands | Water kept to 4 parts in 10^10, energy never grows | exact |
| Sea level step on a spinning Earth | Slope within 0.9% of the step | Gill 1982, section 7.2 |
| Pressure pulse passing over the sea | Within 0.6% | Liu & Higuera 2022, [Eq. 2.13](https://arxiv.org/abs/2205.05856) |
| Tohoku 2011, arrival at 25 gauges | 0.9% late on average, 5.8% scatter | [NOAA NCEI](https://doi.org/10.7289/V5PN93H7) |
| Sumatra 2004, arrival at 9 gauges | 1.9% late on average, 8.0% scatter | same |
| Tohoku 2011, height at 23 deep-sea recorders | 1.04 times that measured on average, scatter of 1.4 times | same |
| Tohoku 2011, height on 59 stretches of open coast | 0.90 times, scatter of 1.6 times | same, from surveys made afterwards |
| Tohoku 2011, height at 185 tide gauges in harbours | 2.4 times, scatter of 2.3 times | same. See [EVIDENCE.md](EVIDENCE.md#tsunamis) |
| Hunga Tonga 2022, pressure at three sea floor recorders | 1.88 cm of water on average | 1.82 cm of water, Liu & Higuera 2022, Table 1 |
| Chicxulub after 10 minutes, flat sea 1 km deep | Crest of 1185 m at 220 km | 1500 m at 220 km, [Range et al. 2022](https://doi.org/10.1029/2021AV000627) |
| Energy of that wave | 1.17% of the impact | 0.19%, same source |
| Peak pressure 1000 km from asteroids of 1, 3 and 10 km | 1.8, 4.7 and 17 kPa | 1.0, 4.3 and 20 kPa, by the formula for the ground in [PHYSICS.md](PHYSICS.md#the-air-blast) |
| Water in a 24-hour run | Kept to better than 1 part in 10^10 | exact |

The worst single arrivals of 2011 are DART 52405 (16% early) and 52402 (13% early), whose catalogue times are later than those of their neighbours. In 2004, Cocos came 15% late and Chennai 15% early. Gauges sit in harbours and behind reefs that the grid cannot see.

**Energy of the Chicxulub wave.** It is six times that of the reference, most of it from debris pushing the water. Without the debris it would be a third of the reference, with a crest of only 411 m at 130 km. This was not tuned away.

**Simulated against estimated.** For a 13 km asteroid in the Pacific, which is right at the limit, the estimate is 1.3 to 1.4 times the simulated height 1500 and 3000 km away. It arrives up to 1.8 times later, because in the simulation debris lands on the sea up to 800 km away first.

### How much the grid matters

| Runs compared | Peak height |
|---|---|
| 14 km asteroid, cells of 35 and 17 km | Coarse is 29% lower at 300 km, 23% at 1000 km, 15% at 2000 km, 8% at 4500 km |
| 28 km asteroid, cells of 35 and 17 km | Coarse is 28% lower at 300 km, 10% at 1000 km, 1 to 4% from 2000 to 4500 km |
| 14 km asteroid at five Pacific cities, cells of 35, 31 and 21 km | Honolulu 390, 424 and 449 m. San Francisco 346, 313 and 289 m. Lima 206, 256 and 189 m. Tokyo 153, 117 and 136 m. Sydney 166, 168 and 146 m |
| Chicxulub check, cells of 28, 14 and 7 km | Crest of 547, 1185 and 1550 m |

So within a few hundred kilometres of a crater that is only just wide enough for the grid, the wave is too low, and by more than half in a shallow sea. Heights at a given city change by up to about a third.

### Cost

One run of 24 hours with the default grid, on one core of an Apple Silicon Mac:

| Impact | Processor time |
|---|---|
| 1 km asteroid in the Atlantic | 11 s |
| 14 km on land in central Asia | 12 s |
| 14 km in the Pacific | 15 s |
| 14 km at the North Pole | 17 s |
| 30 km in the Pacific | 26 s |
| 100 km of iron in the Atlantic, cells of 70 km | 48 s |
| 250 km of iron in the Atlantic, cells of 70 km | about 110 s |

When the Mac is busy with other programs the same runs take two to three times as long.

The recording takes about 75 MB, and the whole program 200 MB at its peak. The cost goes with a little less than the cube of `SeaSettings::columns`.

GCC only makes full use of the processor in `ShallowWater.cpp` with `-fno-math-errno -fno-trapping-math`, which `CMakeLists.txt` sets for that file.

## Limits

- **Short waves are not followed.** Real waves from a small crater spread into a train of shorter ones (dispersion) and lose height faster. Shallow-water equations keep them as one front. This matters most for the smallest simulated craters and the longest distances.
- **Breaking** happens only as bores: steep fronts that lose energy. The turbulence of a wave curling over is left out.
- **Treat heights as an order of magnitude**, above all where the wave is estimated. The range given there covers the spread of one paper's formulas, not every published view. Simulated waves come without a range.
- **The hole in the water is a law, not a simulation.** From 10 km up, the crater on screen comes from the fluid simulation, but the one that moves the sea still comes from the formulas.
- **Debris pushing the sea** and its loss of speed in the air are our own simple model.
- **Small seas.** Straits narrower than a cell are closed. Gibraltar is, so the Mediterranean and the Black Sea only feel the blast. Islands smaller than about 18 km are under water.
- **Coasts.** Bays, harbours, reefs and beaches are smaller than a cell. A bay can raise a wave several times over.
- **Flooding** on the map is coarse. Low land behind dykes or dunes counts as dry until the sea rises above its normal level. The distance inland assumes flat ground without rivers.
- **Craters on the coast** that are too small for the grid make no crater wave if the chosen point is land.
- **Blast.** The first minutes, when it is narrower than a cell, are smoothed out. An airburst is treated as if all its energy went off at the ground.
- **Shallow shelves.** An estimated wave is never higher than the water is deep, so off Houston, where the cell is 7 m deep, it stops at 7 m however large the asteroid.
- **Behind land** the estimate lets through too much, because the test wave is longer than the real one and bends round corners more easily.
- **Left out:** tides, currents, ice on the sea, density layers, water turned to steam, landslides set off by the impact, and waves from the earthquake.
