# How far to trust each number

This page compares the simulator with real events and with studies it was not built from. Each case runs through the actual program with the source's inputs, and nothing was adjusted to fit.

An AI agent that did not write the model ran the first round of checks and found real faults, above all in asteroid blasts, impact rates and mushroom clouds. Those parts were replaced with better sources, and this page reflects the current results.

`Tests/EvidenceTests.cpp` repeats the comparisons. Each check allows the error we found and no more. A passing check only means this page still matches the code, not that the code is right.

## In short

**Trust closely, to about a quarter:**

- Width of a land crater when the asteroid's size and speed are known
- Blast from nuclear weapons down to about 2 psi (14 kPa), where houses are badly damaged
- When a blast or tsunami arrives
- Average tsunami height in the open sea
- How strong ground shaking is once the magnitude is known
- How often asteroids of 20 m and more hit
- How many people live inside a circle

**Within about a factor of two:**

- Blast and broken windows from asteroids that burst in the air, like Chelyabinsk and Tunguska. Usually within a third, once the app has simulated the air in 3D
- Broken windows far from a nuclear explosion
- Burns from nuclear weapons
- Radiation in the first minute, where the reach for a given dose is only about 20% too large
- Mushroom cloud heights (simulated clouds average 5% too low, and single ones can be out by a fifth or more)
- Thickness of debris from a large impact
- Tsunami run-up on an open coast
- Earthquake tsunamis at sea and on far coasts
- How cold the years after a large asteroid get, if we knew how much soot and dust there was. Those amounts are known only within a factor of ten
- How much of the ozone layer a gamma-ray burst destroys, against the one study that it is read from
- How cold the world gets after an eruption of known size. We show about 0.8 times what large climate models find
- How high a volcano's ash rises
- How far towards the equator the lights of a solar storm come. Usually within 5 degrees
- How long the cloud of a solar storm takes to get here. Within about a tenth, but a quarter too short for the very fastest

**A guess, or known to be wrong:**

- **Blast from asteroids that reach the ground.** One detailed simulation of an iron asteroid has the blast reach not much more than a third as far.
- **Burns from impacts.** How much impact energy turns into heat radiation is poorly known and spans a factor of 100.
- **Tsunami height in harbours.** Less than half of what we show, which is for open coasts.
- **Tsunamis close to an earthquake.** Real ones average twice as high, and up to three times.
- **Deaths in an earthquake.** Right on average, though any single quake can be off by a factor of ten.
- **Ash on one town.** Real ash falls in one day's wind while we use monthly averages, so a single town can be off by a factor of five or more.
- **Glowing flows and their dead.** Their area scatters threefold each way, and we draw circles where real flows follow valleys.
- **Sulphur of an eruption**, unless you set it yourself. Two real ones of the same size had 56 and 119 million tonnes.
- **The strength of a solar storm** from its cloud speed and magnetic field: the two formulas differ by up to twofold in the largest storms.
- **The pull of a solar storm on power lines.** Local rock beneath the grid alone shifts it threefold each way.
- **The cold after a nuclear war.** Published studies range from near zero to what we show.
- **Fallout.** Too short downwind, and real winds are never steady.
- **Craters of bombs on wet coral.** Three times too narrow and up to three times too deep.
- **Heat over the whole world, and the number of dead.** Little or no real-world data exists to test them against.

![How far the simulator is from the evidence, case by case](evidence/summary.svg)

In the tables below, "difference" compares the simulator with the evidence: +20% means the simulator gives a fifth more.

## Craters

| Case | Inputs | Observed or published | Simulator | Difference | Source |
|---|---|---|---|---|---|
| Kamil, Egypt | Iron, 1.3 m, 18 km/s, 45° | 45 m wide | 50 m | +11% | [Folco et al. 2011](https://doi.org/10.1130/G31624.1) |
| The same, speed on the ground | | about 3.5 km/s | 3.4 km/s | -4% | same |
| Meteor Crater, Arizona | Iron, 40 m, 20 km/s, 45° (the preset) | three-quarters of a mile, 1,200 m wide | 1,176 m | -2% | [Shoemaker 1959](https://pubs.usgs.gov/publication/ofr59108) |
| The same, share of the energy that lands | | 28% (2.5 of 9.0 Mt) | 25% (3.2 of 12.8 Mt) | -11% | Melosh & Collins 2005, as given by [Boslough & Crawford 2008](https://doi.org/10.1016/j.ijimpeng.2008.07.053) |
| Meteor Crater with older inputs | 63,000 tons, 15 km/s | 1,200 m wide | none at 45°, 740 m straight down | **misses it** | Shoemaker 1959 |
| Chicxulub | Stone, 17 km, 12 km/s, 60° | 180 to 200 km wide | 149 km | -17% | [Collins et al. 2020](https://doi.org/10.1038/s41467-020-15269-x) for the inputs, [Schulte et al. 2010](https://doi.org/10.1126/science.1177265) for the width |
| Chicxulub | Stone, 21 km, 12 km/s, 30° | 180 to 200 km wide | 146 km | -19% | same |
| Carancas, Peru, 2007 | Stone, 1.5 m, 12 km/s, 45° | 13.5 m wide | none, it bursts high up | **misses it** | [Brown et al. 2008](https://doi.org/10.1029/2008JE003105) |

The Chicxulub preset hits 186 km only because it uses the inputs from the paper behind our formulas. With the inputs of a newer, more detailed simulation, our crater comes out a sixth too narrow. That detailed simulation is more likely right for a 12 km/s stone, though its authors call our preset's 20 km/s the more probable speed.

For asteroids of 10 km and more, the app also simulates the rock itself ([FLUID.md](FLUID.md)), which gives a second width for the same three input sets:

| Chicxulub, 180 to 200 km wide | Formulas | Simulated rock | Against the nearer edge |
|---|---|---|---|
| 18 km, 20 km/s, 45° (the preset) | 186 km | 234 km | +17% |
| 17 km, 12 km/s, 60° | 149 km | 167 km | -7% |
| 21 km, 12 km/s, 30° | 146 km | 172 km | -4% |

Because particles sit 3 to 4 km apart in these runs and crater rims are broad and low, width can be off by about a tenth from resolution alone. The simulated stone also weighs 2,700 kg/m³ against 2,630 in the last two formula rows, which shifts width by about 1%.

Real crater widths test the model less tightly than they look. Nobody saw the asteroids that dug the large craters, so their sizes were worked out from the craters using formulas much like ours. At Kamil, the published inputs came from the very formulas we use, so that row only confirms we coded them right.

**Depth** is weaker than width. For craters over about 3 km the depth is 34 to 38% greater than in [Imperial College's own program](https://impact.ese.ic.ac.uk/ImpactEffects), which has a later version of the same formulas. We found no measured depth good enough to say which is right.

**Left out:** rock strength (important below a few hundred metres), crater fields from one asteroid, and stones that reach the ground when most of their size break up, like Carancas.

## Fireball and heat of an impact

| Case | Inputs | Published | Simulator | Difference | Source |
|---|---|---|---|---|---|
| Heat 50 km away | Iron, 1,000 Mt, straight down | "will likely just cause sunburn" | 0.71 MJ/m² (17 cal/cm²), deep burns | **far too high** | [Robertson et al. 2017](https://ntrs.nasa.gov/citations/20170010198) |
| Sunburn below Chelyabinsk | 0.5 Mt, about 30 km up | 2.2% of 1,113 people who were outdoors | not covered | | [Popova et al. 2013](https://doi.org/10.1126/science.1242642) |

The simulator takes 0.3% of the energy to become heat radiation, as in the 2005 paper it follows. That paper gives a range from 0.01 to 1%, so the heat could be 30 times less or 3 times more, and burns could reach much less far or somewhat further. [NASA compared three models in 2023](https://ntrs.nasa.gov/citations/20230008711) and also took 0.3% as its middle value, though the three ranged from below 0.1% to about 2%, so we kept that value.

**Left out:** burns from asteroids that burst in the air. At Chelyabinsk somebody 30 km away got mild sunburn, and 28% of the people outdoors felt the heat. The app leaves these burns blank instead of showing zero. How bright the flash gets is worked out for the picture: 5.2 × 10¹⁴ J of light for Chelyabinsk, 37% more than [satellites measured](https://ssd-api.jpl.nasa.gov/doc/fireball.html). See [PHYSICS.md](PHYSICS.md#the-light-and-the-trail-of-an-asteroid).

## Air blast and wind of asteroids

### Bursts in the air

| Case | Inputs | Observed or published | Simulator | Difference | Source |
|---|---|---|---|---|---|
| Chelyabinsk, energy | Stone, 19.8 m, 3,300 kg/m³, 19.16 km/s, 18.3° | 0.35 to 0.99 Mt | 0.59 Mt | inside | [Popova et al. 2013](https://doi.org/10.1126/science.1242642) |
| Chelyabinsk, height | same | 29.5 km, where it was brightest | 30.8 km | +4% | [Brown et al. 2013](https://doi.org/10.1038/nature12741) |
| Chelyabinsk, pressure in the city, 40 km to the side | same | 3.2 ± 0.6 kPa | 2.4 kPa | -26% | same |
| Chelyabinsk, glass breaks out to | same | 120 km | 155 km | **+29%** | Popova et al., Fig. 3 |
| Tunguska, energy | Stone, 60 m, 35° (the preset). Our choice: 3,000 kg/m³, 20 km/s | 10 to 20 Mt | 16.2 Mt | inside | [NASA/TM-220174](https://ntrs.nasa.gov/citations/20190002302), angle from [Sandia](https://newsreleases.sandia.gov/?p=102284) |
| Tunguska, height | same | 11.5 km for the best fit | 8.0 km | -30% | NASA/TM-220174 |
| Tunguska, forest felled, if trees fall at 35 m/s | same | 2,150 km² | 1,770 km² | -18% | [Area](https://arxiv.org/abs/1302.6273), wind speeds from NASA/TM-220174 |
| The same, if they fall at 55 m/s | same | 2,150 km² | 390 km² | **-82%** | same |
| Tunguska, windows break out to | same | 300 to 400 km | 369 km | inside | Jenniskens et al. 2019, as given by [Glazachev et al. 2021](https://doi.org/10.1134/S1069351321050050) |

The app simulates the air in three dimensions for each of these, in the background ([PHYSICS.md](PHYSICS.md)). The fallen forest comes out in the shape of a butterfly, as it was found, without anybody drawing one. Until that is done the app uses a formula by Glazachev et al., which is much weaker:

| Case | Observed | Formula | 3D simulation |
|---|---|---|---|
| Chelyabinsk, pressure in the city | 3.2 ± 0.6 kPa | 1.6 kPa | 2.4 kPa |
| Chelyabinsk, glass breaks out to | 120 km | 78 km | 155 km |
| Tunguska, forest felled at 35 m/s | 2,150 km² | 990 km² | 1,770 km² |
| Tunguska, windows break out to | 300 to 400 km | 175 km | 369 km |

The authors of the formula say themselves that it is too narrow to the sides for small asteroids that come in at a slant.

**How sure is the simulation of itself?** We ran both events with smaller and larger cells. For Tunguska the felled forest changes by about a tenth, and the reach of broken windows by up to a fifth. A burst as high as Chelyabinsk's is harder. Its blast still grows as the cells shrink: 1.3, 2.1 and 2.4 kPa in the city, and glass out to 89, 138 and 155 km. The app uses the smallest cells of the three. Even smaller ones would bring the pressure closer to what was measured, and the windows further from it.

Windows are a hard test in any case. A single pane can break at a third of the pressure that we use.

### Asteroids that reach the ground

| Case | Inputs | Published | Simulator | Difference | Source |
|---|---|---|---|---|---|
| 4 psi (28 kPa) reaches | Iron, 1,000 Mt, straight down. Our choice: 172 m, 20 km/s | 12 km | 34 km | **2.8 times** | [Robertson et al. 2017](https://ntrs.nasa.gov/citations/20170010198) |
| 1 psi (7 kPa) reaches | same | 30 km | 82 km | **2.7 times** | same |
| Pressure 20 km from a 100 m stone | 3,000 kg/m³, 17 km/s, 45° | 15.3 kPa | 24.4 kPa | +60% | [Imperial College's program](https://impact.ese.ic.ac.uk/ImpactEffects), 27 December 2026 |

These are three different models and no ground impact blast has ever been measured. Because our formula was built for stones and comets while iron digs deeper and puts less energy into the air, Robertson et al.'s NASA run is more likely right for iron. For stones we do not know.

For an asteroid that digs a crater, treat blast rings as upper limits.

## Shaking

| Case | Published | Simulator | Difference | Source |
|---|---|---|---|---|
| Magnitude 6.2, felt at 30, 100 and 300 km | 6.1, 4.5, 3.1 | 6.5, 4.6, 3.6 | up to +0.5 levels | [Allen, Wald & Worden 2012](https://doi.org/10.1007/s10950-012-9278-7) |
| Magnitude 6.8 | 6.9, 5.4, 3.9 | 7.1, 5.8, 4.2 | up to +0.4 levels | same |
| Magnitude 7.4 | 7.6, 6.2, 4.8 | 7.9, 6.8, 5.1 | up to +0.5 levels | same |
| Magnitude of a 1,000 Mt iron impact | 7 to 8 | 6.6 | too low by 0.4 to 1.4 | [Robertson et al. 2017](https://ntrs.nasa.gov/citations/20170010198) |
| Magnitude of Chicxulub | 10 to 11 | 10.4 | inside | [DePalma et al. 2019](https://pmc.ncbi.nlm.nih.gov/articles/PMC6486721/) |

Levels run from 1 to 12. How strongly people feel an earthquake of a known magnitude is well measured, and there the simulator does well. How large a magnitude an impact makes is not known from any real event. The model turns 0.01% of the energy into shaking. Published values run from ten times less to ten times more, which moves the magnitude by about 0.7 each way.

**Left out:** shaking from bursts in the air, soft ground, and faults set off far away.

## Debris

Layer thickness thrown out by Chicxulub ([Schulte et al. 2010](https://doi.org/10.1126/science.1177265), Table S1), compared against an 18 km stone at 20 km/s and 45°. The app uses simulated rock from 10 km up and formulas below that:

| Distance | Found | Simulated rock | Formulas | |
|---|---|---|---|---|
| about 300 km | 10 to 80 m | 64 m | 35 m | both inside |
| about 700 km | 0.1 to 10 m | 2.5 m | 2.7 m | both inside |
| about 2,250 km | 1 to 10 cm | 6 cm | 8 cm | both inside |
| about 4,500 km | 1 to 10 cm | 1.2 cm | 1.0 cm | at the lower edge |
| about 9,500 km | millimetres | 4.9 mm | 1.1 mm | both inside |

Those wide bands are easy to fall inside, though they span a factor of 30,000 in thickness.

Drill holes around Germany's Ries crater give tighter detail ([Wulf et al. 2014](https://meetingorganizer.copernicus.org/EGU2014/EGU2014-6040.pdf)), tested with a 1.75 km stone at 20 km/s and 45°:

| Ries | Found | Simulator | Difference |
|---|---|---|---|
| Thickest place, between 18.8 and 27.6 km from the centre | 121 m | 98 m at 18.8 km | -19% |
| At 30 km | under 40 m | 24 m | inside |
| Shape | a dip, then a ridge, then an end at 43.6 km | thins smoothly for ever | |

**Left out:** air resistance, winds, and the ridges and rays real debris forms.

## How often impacts happen

The app reports the average time between impacts of **at least** this energy, **anywhere on Earth**. For any one country or city the wait is far longer.

| Case | Published | Simulator | Difference | Source |
|---|---|---|---|---|
| 1 km | 650,000 years | 662,000 years | +2% | [Nesvorný et al. 2024](https://arxiv.org/abs/2312.09406) |
| 140 m | 21,400 years | 21,400 years | 0 | same |
| 140 m | 37,000 years | 21,400 years | -42% | Harris & Chodas 2021, as quoted there |
| Tunguska, 10 to 20 Mt | 2,000 to 4,000 years | 3,200 years | inside | [NASA/TM-220174](https://ntrs.nasa.gov/citations/20190002302) |
| Chelyabinsk, 20 m | about 100 years | 100 years | 0 | same |
| 10 m | about 10 years, to a factor of 2 | 10 years | 0 | Nesvorný et al., section 7.1 |

All rows except Chelyabinsk and Tunguska use 2,600 kg/m³ and 20 km/s. Because the simulator relies on a [later count by the same authors](https://arxiv.org/abs/2404.18805) as in the first, second and last rows, those three only show that we follow it. The other three are independent, and published counts themselves differ by up to a factor of two.

## Heat and air temperature of the whole world

Asteroids of 10 km and more run as a simulation of the rock itself. For smaller ones the app follows the debris that its crater formulas throw out. Both hand the falling debris to the same model of the sky and the air. No impact has left a record of its heat that we could test. The one check is another simulation, of Chicxulub:

| Case | Published | Simulator | Difference | Source |
|---|---|---|---|---|
| Heat at the ground from falling debris, peak | about 6 kW/m² | 9.4 kW/m² | +57% | [Goldin & Melosh 2009](https://www.lpi.usra.edu/meetings/lpsc2009/pdf/2342.pdf) |
| Time above 1.4 kW/m² | 25 minutes | 36 minutes | +44% | same |

Those two rows use the study's own input of 5 kg of debris per square metre over an hour. In our own Chicxulub run at 9,500 km, simulated rock delivers 13 kg/m² in separate streams, so heat peaks at 14 kW/m² but stays above 1.4 kW/m² for only 18 minutes. With the formulas it is 4.5 kg/m², 5.2 kW/m² and 42 minutes.

The simulator turns nearly all the energy of the falling debris into radiation, while their run turns about a third of it. Because their study treats the droplets in more detail, the lower heat is more likely right.

We found no published air temperature to test against, so treat ours as an order of magnitude. Smoke, dust and the cold dark months or years that follow are left out here, though Schulte et al. (2010) name darkness and cooling as likely main causes of the dying after Chicxulub.

**Near the crater the air would get hotter than the app says.** Local blast heat, fireball radiation and fires are left out, and below 10 km, how long debris takes to arrive is also our own assumption.

## Tsunamis

### Arrival

`Tests/SeaTests.cpp` compares arrival times with [NOAA's database](https://doi.org/10.7289/V5PN93H7). Tohoku 2011, 25 gauges: 0.9% late on average, with a scatter of 5.8%. Sumatra 2004, 9 gauges: 1.9% late, with a scatter of 8%. This is the best tested part of the sea model.

### Height

We put the 2011 Tohoku earthquake into the sea model. The movement of the sea floor is source 1 of [MacInnes et al. 2013](https://faculty.washington.edu/rjl/pubs/tohoku1/MacInnesEtAl_BSSATohoku_revised.pdf), one fault of 300 by 150 km, and was not adjusted. Then we compared the highest wave at every deep-sea recorder and every tide gauge outside Japan in NOAA's database, where it was 5 cm or more.

| Tohoku 2011 | Places | Simulator over measured, on average | Scatter around that |
|---|---|---|---|
| Deep-sea recorders, "at sea" | 23 | 1.04 | 1.4 times |
| Open coasts, "on the shore" | 59 | 0.90 | 1.6 times |
| Tide gauges, also against "on the shore" | 185 | **2.4** | 2.3 times |

![Measured against simulated wave heights](evidence/waves.svg)

For the open coasts we used all 426 heights that people measured in Hawaii, the Galápagos, French Polynesia, Indonesia and Russia after the wave had gone. They are marks left on land, and we joined them into 59 squares of 0.2 degrees.

At sea and on open coasts the model works well, but in harbours it does not, because the rule that raises the wave from deep to shallow water assumes an open beach. Tide gauges mostly sit in harbours and bays, where the wave is less than half as high. The simulator also prints a range, from the height at sea to 1.6 times the best estimate, and 71% of the gauges and 68% of the coasts lie inside it.

### Waves from impacts

| Chicxulub: 14 km, 2,650 kg/m³, 12 km/s, straight down, sea 1 km deep | Published | Simulator | Difference |
|---|---|---|---|
| Energy left in the waves after 4 hours | 3.9 x 10^19 J | 1.7 x 10^20 J | **4.3 times** |
| Waves in the Gulf of Mexico | over 100 m | 1,200 m | |
| Waves on many North Atlantic coasts | over 10 m | over 10 m off Florida | agrees |

The source is [Range et al. 2022](https://doi.org/10.1029/2021AV000627). Their simulation of the impact is more detailed than ours, so our wave is probably too strong. Ours ran on today's continents, and theirs on those of 66 million years ago, so single places cannot be compared. On a flat sea and ten minutes after the impact, the energy is six times theirs ([SEA.md](SEA.md)).

For stones of less than about 14 km, the wave comes from a published estimate rather than a simulation. We found no measured wave to test it against, so the app warns that the height could be several times too high or too low.

**Left out:** breaking waves, harbours, rivers, how far water runs inland, and tides.

## Earthquakes

[QUAKES.md](QUAKES.md) gives the method, and `Tests/QuakeTests.cpp` repeats everything here:

| Case | Evidence | Simulator | Source |
|---|---|---|---|
| How a slipping fault moves the ground, two printed cases | to four digits | the same | [Okada 1985](https://doi.org/10.1785/BSSA0750041135), Table 2 |
| Deaths from shaking in 20 earthquakes since 1995, on average | 1 | 0.97 times | [NOAA](https://doi.org/10.7289/V5TD9V7K) |
| Scatter of one earthquake around that | | 4.3 times | same |
| How many of them lie within the range that the program prints | | 15 of 20 | same |

The average is as good as it is because the US Geological Survey fitted its curves to past earthquakes, some of these among them. One earthquake can still be out by a factor of ten: the hour of the day, which way the break ran and how the houses there were built decide that, and the model knows none of it.

Peak tsunami heights across eight earthquakes (simulated divided by measured):

| Where | Places | On average | From one earthquake to another | Source |
|---|---|---|---|---|
| Deep sea | 48 | 0.98 | 0.64 to 1.19 | [NOAA](https://doi.org/10.7289/V5PN93H7) |
| Coasts beyond 1,000 km | 212 | 0.67 | 0.35 to 1.53 | same |
| Coasts within 1,000 km | 97 | 0.51 | 0.18 to 0.76 | same |

Trust the open sea, take far coasts as right within about a factor of two, and expect real waves near the earthquake to run up to three times higher than shown. Seven island places right above the 2004 fault are left out because the program lifts land and sea together and shows no wave there.

## Exploding stars

[STARS.md](STARS.md) gives the method, and `Tests/StarTests.cpp` repeats these checks:

| Case | Evidence | Simulator | Source |
|---|---|---|---|
| Ozone lost by the whole world, for rays of 10, 100 and 1,000 kJ/m² | 16%, 36%, 65% | 17%, 36%, 66% | [Thomas et al. 2005](https://arxiv.org/abs/astro-ph/0505472) |
| Ozone lost at the worst place, the same | 28%, 55%, 80% | 28%, 56%, 86% | same |
| Betelgeuse at its brightest, against the full moon | about 11% | 15% | [Goldberg et al. 2020](https://doi.org/10.3847/2515-5172/ab7c68) |

The ozone was read off the maps of the same study, so this shows that we read them well, and not that the study is right. No burst has ever been near enough to test it.

## Storms from the Sun

[SUN.md](SUN.md) gives the method, and `Tests/SolarStormTests.cpp` repeats these checks:

| Case | Evidence | Simulator | Source |
|---|---|---|---|
| Edge of the lights in eight storms from 1859 to 2024, in degrees of magnetic latitude | 25 to 44 | 2 degrees farther from the equator on average, scatter 5 | [Cliver et al. 2022](https://arxiv.org/abs/2205.09265), [Hayakawa et al. 2024](https://arxiv.org/abs/2407.07665) |
| Time on the way of the five fast clouds whose speed was measured | 18.6 to 31.8 hours | 0.75 to 1.06 times that, 0.92 on average | [Cliver et al. 2022](https://arxiv.org/abs/2205.09265) |
| Strength of the storm of May 2024, from the speed and field of its cloud | 412 nT | 428, from 329 to 926 | Hayakawa et al. 2024 |
| Strength of the storm of July 2012, had it hit | 600 to 1,150 nT | 794, from 611 to 1,417 | [Liu et al. 2014](https://arxiv.org/abs/1405.6088), also a calculation |

The strengths of the storms of 1859 and 1989 agree because we set the field of their clouds to make them so. Nobody measured it.

## Volcanoes

[VOLCANOES.md](VOLCANOES.md) gives the method and fuller tables, repeated by `Tests/ColumnTests.cpp`, `Tests/AshTests.cpp` and `Tests/ClimateTests.cpp`:

| Case | Evidence | Simulator | Source |
|---|---|---|---|
| Height of the ash, for 10⁷, 10⁸ and 10⁹ kg a second | 13, 22 and 37 km | 15, 22 and 38 km | [Aubry et al. 2023](https://nora.nerc.ac.uk/536196/) |
| Height of the ash of Pinatubo | 34 to 37 km | 25 km | [USGS](https://pubs.usgs.gov/pinatubo/self/) |
| Thickness of the ash of Toba in 56 places, on average | 1 | 1.2 times | [Costa et al. 2014](https://doi.org/10.3389/feart.2014.00016) |
| How many of them lie within a factor of 5 | | 64% | same |
| Ground with 5 mm of it or more | 40 million km² | 32 million km² | same |
| Area of the glowing flows of Pinatubo | 400 km² | 695 km², from 232 to 2,086 | [USGS](https://pubs.usgs.gov/pinatubo/wescott/) |
| How far the flows of Toba ran | 79 to 92 km | 86 km | Costa et al. 2014 |
| How much colder the world got after Pinatubo | 0.5 °C | 0.4 °C, from 0.25 to 0.56 | [USGS](https://pubs.usgs.gov/fs/1997/fs113-97/) |
| Cooling in eight runs of large climate models, for the same loss of sunlight | 1 | 0.83 times | [VOLCANOES.md](VOLCANOES.md#haze-and-cold-haze-eruption-climate) |

The ash of Pinatubo rose higher than the eruptions behind our formula did on average. A typhoon was passing over the volcano at the time, and its damp air may be part of the reason, since the model does not include storms.

Death counts cannot be tested cleanly: in real eruptions most people got away, or died later of hunger, mud or sickness, and the simulator models neither.

## Nuclear blast

From [OTA 1979](https://atomicarchive.com/resources/documents/pdfs/7906.pdf), Table 3 and page 27. Because OTA drew from the same US government data as our model, this mainly checks that we apply the data properly:

| 1 Mt at 8,000 ft | OTA | Simulator | Difference | Wind, OTA | Wind, simulator |
|---|---|---|---|---|---|
| 20 psi | 0.8 miles | 0.87 | +8% | 470 mph | blast still comes from above |
| 10 psi | 3.0 | 2.5 | -16% | 290 | 340 mph |
| 5 psi | 4.4 | 4.1 | -8% | 160 | 165 |
| 3 psi | 5.9 | 5.5 | -7% | 95 | 102 |
| 1 psi | 11.6 | 11.6 | 0 | 35 | 32 |

| 1 Mt on the ground | OTA | Simulator | Difference |
|---|---|---|---|
| 12 psi | 1.7 miles | 1.8 | +4% |
| 5 psi | 2.7 | 2.9 | +7% |
| 2 psi | 4.7 | 5.3 | +13% |
| 1 psi | 7.4 | 8.9 | +20% |

Real explosions:

| Case | Inputs | Observed | Simulator | Difference | Source |
|---|---|---|---|---|---|
| Nagasaki, wooden homes collapse | 21 kt at 503 m | about 3 psi at 7,500 ft | 2.9 psi | -2% | [Glasstone & Dolan 1977](https://archive.org/details/effectsofnuclear1977unit), sec. 5.53 |
| Nagasaki, homes that could be repaired | same | about 2 psi at 9,000 ft | 2.3 psi | +13% | same |
| Beirut 2020, blast arrives 630 m away | 0.5 kt of TNT, taken as 1 kt nuclear | 1.276 s | 1.242 s | -3% | [Rigby et al. 2020](https://doi.org/10.1007/s00193-020-00970-z) |
| Tsar Bomba, windows break out to | 50 Mt at 4 km | 900 km in places | 314 km | -65% | [Nuclear Weapon Archive](https://nuclearweaponarchive.org/Russia/TsarBomba.html) |
| Tsar Bomba, peak pressure 1,000 km away | 50 Mt at 4 km | 230 to 265 Pa, as half of the swing | 257 Pa | within it | [Díaz and Rigby 2022](https://doi.org/10.1007/s00193-022-01092-4) |

**The known dispute at 1 psi.** For ground bursts our blast reaches 20 to 22% further than the 1977 book and studies based on it, yet three later or independent sources in [NUCLEAR.md](NUCLEAR.md#known-mismatches) agree with us within 6%. That evidence looks sound, so here the simulator is more likely right than the book.

The figures for Nagasaki are pressures that the book's authors worked out from the damage. They were not measured.

**Left out:** hills, buildings sheltering each other, and warm or cold air layers that bend sound, which can break windows two or three times further away than the ring shows (as with Tsar Bomba) or not at all closer in.

## Nuclear heat and burns

| Case | Published | Simulator | Difference | Source |
|---|---|---|---|---|
| 1 Mt on the ground, one can see 10 miles: first, second and third-degree burns | 7, 6 and 5 miles | 7.4, 6.0 and 5.1 | +6%, 0, +3% | [OTA 1979](https://atomicarchive.com/resources/documents/pdfs/7906.pdf), page 21 |
| The same in haze, one can see 2 miles: second degree | 2.7 miles | 2.9 | +6% | same, page 31 |
| 1 Mt at 8,000 ft: third-degree burns | 6.0 miles | 7.5 | **+26%** | same, page 72 |
| Hiroshima, heat 1 mile away | 8 to 9 cal/cm² | 13.5 | **+59%** | Glasstone & Dolan, in [NUCLEAR.md](NUCLEAR.md) |
| Hiroshima, heat at 9,000 ft | 3 cal/cm² | 4.7 | **+56%** | same |
| Nagasaki, heat at 11,000 ft | 3.4 cal/cm² | 4.0 | +18% | same |

For air bursts the simulator runs too hot. Estimates from scorched wood and stone in both cities are more likely right. Part of the gap comes from Hiroshima's yield (the book used 12.5 kt while we use the modern 16 kt), though 29% too much remains even at 12.5 kt.

Weather matters more than any of this: for 1 Mt, going from clear air to haze halves the reach.

**Left out:** clouds, snow, fires and eye damage.

## Radiation in the first minute

Gamma dose in the open, from the [Radiation Effects Research Foundation](https://www.rerf.or.jp/en/glossary/kermat4-en):

| Distance | Hiroshima | Simulator | | Nagasaki | Simulator | |
|---|---|---|---|---|---|---|
| 0.5 km | 35 Gy | 64 Gy | 1.8 times | 79 Gy | 127 Gy | 1.6 times |
| 1 km | 3.9 | 9.4 | 2.4 times | 7.8 | 16.4 | 2.1 times |
| 1.5 km | 0.49 | 1.16 | 2.4 times | 0.89 | 1.90 | 2.1 times |
| 2 km | 0.071 | 0.145 | 2.0 times | 0.13 | 0.23 | 1.8 times |
| 2.5 km | 0.012 | 0.018 | 1.5 times | 0.021 | 0.028 | 1.3 times |

The real doses are right. They were worked out again in 2002 and checked against roof tiles, bricks and other things from both cities. Neutrons are worse: the foundation puts them at a tenth or less of the gamma dose, and the simulator gives half at 1 km.

Because dose drops so steeply with distance, being twice as high only shifts a ring by about 20%. Actual dose also depends on how a weapon is built, which is secret.

**Left out:** shelter from buildings. In Hiroshima half the people in concrete buildings lived at 0.12 miles, compared with 1.3 miles for people outdoors (Glasstone & Dolan, Table 12.17).

## Fallout

| Case | Published | Simulator | Difference | Source |
|---|---|---|---|---|
| Castle Bravo, dose at the worst place 100 miles away, 96 hours | 33 Gy | 27 Gy | -19% | Glasstone & Dolan, in [NUCLEAR.md](NUCLEAR.md) |
| Castle Bravo, 115 miles away and about 25 miles to the side | 2.2 Gy | 6.3 Gy | **2.9 times** | same |
| 1 Mt, all fission, wind of 15 mph: how far downwind one gets 3 Gy in 7 days | about 166 miles | 109 miles | **-34%** | [OTA 1979](https://atomicarchive.com/resources/documents/pdfs/7906.pdf), Fig. 2. We measured it on the printed map, so it is rough |
| Redwing Cherokee, 3.8 Mt at 4,350 ft | no fallout on the islands | some, perhaps heavy | **wrong** | [DASA 1251, volume II](https://archive.org/details/DTIC_ADA079310) |

The wind for Castle Bravo was chosen to give the right time of arrival, so its first row is a weak test.

Cherokee shows that the line between "heavy" and "little" fallout is not sharp. Glasstone & Dolan's rule (good to 30%) puts that limit at 4,870 ft for this bomb, yet real fallout stayed small. The app now says "perhaps" within 30% of the limit.

A fallout map shows the kind of area that is in danger, not where it will be. Real wind turns with height and changes by the hour. Real patterns have hot spots, and rain makes more.

## Mushroom clouds, bomb craters and fireballs

We checked all 51 US tests whose sheets could be read without doubt, with yields from [DOE/NV-209](https://www.osti.gov/servlets/purl/1351809) and cloud measurements from [DASA 1251 volume I](https://archive.org/details/DTIC_ADA079309) and [volume II](https://archive.org/details/DTIC_ADA079310).

![Height of 51 mushroom clouds, measured, simulated and by formula](evidence/clouds.svg)

The app has two answers: the numbers come from a formula, and the cloud you see comes from a simulation of the air. That simulation knows nothing of these tests ([NUCLEAR.md](NUCLEAR.md#the-mushroom-cloud)), and gets only the yield, the height of the burst, and the average humidity at the test site.

| Height of the cloud over that measured | Formula, from the burst | Simulation, from the ground |
|---|---|---|
| 11 tests below 8 kt, on average | 0.92 | 1.05 |
| 40 tests from 8 kt to 15 Mt, on average | 0.86 | 0.95 |
| Scatter of those 40 | 1.15 times | 1.20 times |
| The worst of all 51 | 1.8 times | 1.8 times, a 1.2 kt test |

Up to 100 kt the formula is a [fit to US tests from 1977](https://archive.org/details/DTIC_ADA047372), and most of these tests are in it. It still comes out low, because that fit bends to a few very small tests. The simulation was not fitted to anything and does better on average. Single clouds are still out by about a fifth because the day's weather is left out: both formula and simulation use a standard atmosphere, and the Nevada sites lie 1.2 km above the sea. These check runs had 64 cells across, while the app ends with 128. An earlier version hit the average exactly, but only because it assumed that a tenth of the gas turns brown, which made the thin top of a cloud count as solid. By [the chemistry](NUCLEAR.md#the-mushroom-cloud) it is only a hundredth or two.

How fast a cloud climbs for 1 Mt at 2 km over the sea ([Glasstone & Dolan 1977](https://archive.org/details/effectsofnuclear1977unit), Table 2.12):

| After | Known | Simulated |
|---|---|---|
| 42 s | 6.4 km | 7.5 km |
| 66 s | 9.7 km | 9.8 km |
| 150 s | 16.1 km | 17.4 km |
| 228 s | 19.3 km | 19.9 km |

The brief white dome of fog seen in damp tests also appears on its own. At Bikini in 1946 it formed after 1 to 2 s, opened into a ring and vanished "within another second or so" (the same book, Sec. 2.50). Our simulation forms it at 1.5 s and holds it too long, until 5.8 s.

| Craters and fireballs | Inputs | Observed | Simulator | Difference |
|---|---|---|---|---|
| Jangle Sugar, on soil | 1.2 kt, 3.5 ft up | 90 ft wide, 21 ft deep | 89 and 24 ft | -2%, +12% |
| Mike, on coral | 10.4 Mt on the ground | 6,240 and 164 ft | 1,956 and 449 ft | **-69%, 2.7 times** |
| Bravo, on coral | 15 Mt, 7 ft up | 6,000 and 240 ft | 2,072 and 487 ft | **-65%, 2.0 times** |
| Koon, on coral | 110 kt, 13.6 ft up | 800 and 75 ft | 343 and 92 ft | **-57%, +22%** |
| 1 Mt on the ground | [OTA](https://atomicarchive.com/resources/documents/pdfs/7906.pdf), page 27 | 1,000 and 200 ft | 969 and 222 ft | -3%, +11% |
| Bravo, brightest after | | 3.54 to 3.95 s | 3.63 s | inside |
| Bravo, radius of the fireball then | | 9,512 ft | 8,963 ft | -6% |

The simulator is made for dry soil. Coral full of water slumps into a wide, shallow bowl. Craters in rock are smaller than in soil.

## People inside the rings

This counts who **lives** there, not who is there at noon. [PEOPLE.md](PEOPLE.md#accuracy) compares it with the US census of 2010, raised by the growth of the whole country since: within 50 miles of three power stations it is 1 to 7% lower. We checked nothing beyond that. In the countryside and below about 1 km it is an estimate.

## Dead and injured

[DEATHS.md](DEATHS.md) covers the model and its own tests. Here is what real evidence exists to test it:

| Evidence | What it says | Source |
|---|---|---|
| Hiroshima, people near the centre | 86% killed within 0.6 miles, 27% from 0.6 to 1.6, 2% from 1.6 to 3.1 | Glasstone & Dolan, Table 12.09 |
| Nagasaki, the same | 88%, 34% and 1% | same |
| Hiroshima, distance at which half lived for 20 days | 0.8 miles for all, 0.12 in concrete buildings, 0.45 for school staff indoors, 1.3 outdoors | same, Table 12.17 |
| Chelyabinsk | 1,210 people hurt in the city, and none killed. 3,613 apartment buildings, 44% of them, had broken windows | [Popova et al. 2013](https://doi.org/10.1126/science.1242642) |
| Chelyabinsk | The share of people who asked for medical help fell with about the third power of the distance | same |

No asteroid has ever hit a city, so the number of people an asteroid kills cannot be tested. For nuclear weapons there are two cases, both small bombs over cities of mostly wooden houses on a clear morning. The number of dead for anything else is a guess, and can be out by a factor of two or more.

## Nuclear war plans

Target places, weapon counts and yields come from the sources in [SCENARIOS.md](SCENARIOS.md). We checked six plans against [OTA 1979](https://atomicarchive.com/resources/documents/pdfs/7906.pdf) (1 Mt on Detroit from the ground, 1 Mt from 6,000 ft, 25 Mt from 17,500 ft, and Leningrad with 1 Mt, 9 Mt and ten bombs of 40 kt), and all matched. For current weapons, the 1,300 Russian 100 kt warheads in [NUCLEAR.md](NUCLEAR.md) match Table 1 of the [Bulletin of the Atomic Scientists 2026](https://thebulletin.org/wp-content/uploads/2026/05/rbul_a_2659527_t0001-full.pdf) (1,284 total). We did not recheck longer lists such as the 1956 US targets.

## The years after a nuclear war

[WINTER.md](WINTER.md) has the method, more comparisons, and the studies that doubt all of it. `Tests/WinterTests.cpp` repeats everything here.

| Case | Evidence | Simulator | Source |
|---|---|---|---|
| Soot from 50 bombs of 15 kt on each of 13 countries, on average | 1 | 0.85 times, scatter 1.3 | [Toon et al. 2007](https://acp.copernicus.org/articles/7/1973/2007/), Table 13 |
| How cold the whole world gets with 150 million tonnes of soot | 8.8 and 9.6 °C | 8.3 °C | [Coupe et al. 2019](https://climate.envsci.rutgers.edu/pdf/CoupeNWjgr.pdf), Fig. 7 |
| Second summer in Iowa, Kazakhstan and the Amazon, same war | 20 to 30, 25 to 35 and 7.5 to 12.5 °C colder | 14, 22 and 13 °C | same, Fig. 9 |

All of the evidence is other models. Nobody knows how much smoke really gets high enough.

## The dark years after an asteroid

[DARK.md](DARK.md) gives the method and year-by-year numbers, repeated by `Tests/DarkTests.cpp`:

| Case | Evidence | Simulator | Source |
|---|---|---|---|
| Cooling after Pinatubo in 1991 | 0.5 °C, measured | 0.5 °C | [Soden et al. 2002](https://doi.org/10.1126/science.296.5568.727) |
| 150 million tonnes of soot | 8.8 and 9.6 °C | 8.6 °C | [Coupe et al. 2019](https://climate.envsci.rutgers.edu/pdf/CoupeNWjgr.pdf) |
| Sulphur of the asteroid that killed the dinosaurs | 13 °C | 14 °C | [Tabor et al. 2020](https://doi.org/10.1029/2019GL085572) |
| Its soot | 16 °C | 10 °C | same |
| Its fine dust | 4.5 °C | 1.7 °C | same |
| All of it together | 24 and 27 °C in two other models | 13 °C | [Morgan et al. 2022](https://par.nsf.gov/servlets/purl/10349743) |

Only Pinatubo was measured. The rest are competing climate models that differ from each other by a factor of two.

## Tides of a Moon that comes closer

Nobody has seen this one, but the same model has to give today's tides with the Moon where it is. Nothing was adjusted for that.

| What | Real | Here | Source |
|---|---|---|---|
| Height of the Moon's main tide at 278 gauges near the deep sea, on average | 1 | 0.87 times | [TICON](https://doi.org/10.1594/PANGAEA.896587) |
| How much of the tide there it explains | all | 85% | same |
| The same at all 709 gauges, with those in bays and rivers | 1 | 0.67 times | same |
| Work that the Moon does on the sea | 2.4 to 2.5 TW | 2.9 TW | [Egbert & Ray 2001](https://ntrs.nasa.gov/citations/20020034755) |
| The Moon moves away, in a year | 3.8 cm | 3.6 cm | [MOON.md](MOON.md) |

## What we could not check

- **The heat of the whole world, air temperature, and the fluid simulation as a whole.** No real observations exist.
- **How high impact tsunamis are on real coasts.** None has ever been measured.
- **Depth of large craters.** Our sources give widths.
- **How much of an impact turns into shaking and light.** Only simulations and small experiments exist.
- **How much ozone a real burst of rays destroys, and how cold it gets after an eruption larger than Tambora.** Only other models provide figures.
- **Sources we could not open:** Woods 1988 on ash columns, NRDC's 2001 study, NUKEMAP's code, Melosh & Collins 2005 on Meteor Crater (quoted via Boslough & Crawford) and Collins et al. 2017 on airbursts. For Brown et al. 2008 on Carancas we read only an extract.
- **Clouds and craters of tests outside the US**, apart from Tsar Bomba, which rests on a single website.

## Run it yourself

From the project folder after building:

```sh
./out/evidence_tests                      # every check. The two airbursts take several minutes
./out/evidence_tests nuclear              # only one part: airbursts, impacts, nuclear or sea
./out/evidence_tests table                # published value, simulator, name
uv run Art/evidence.py out/evidence_tests # draw the charts of this page again
```

If a model change makes a check fail, look at which way the number moved. If it moved closer to the evidence, tighten the check and update this page.
