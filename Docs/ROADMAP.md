# Roadmap: other apocalypses

Ideas for later versions, researched in December 2026. The first nine have been built since: [earthquakes](QUAKES.md),
[exploding stars](STARS.md), [volcanoes](VOLCANOES.md), [what comes after a nuclear war](WINTER.md), [storms from the Sun](SUN.md), [a passing star](ORBITS.md),
[an Earth that stops turning](STILL.md), [a Sun that dims or goes out](OLDSUN.md), so far without the date: one chooses how bright the Sun is, and [a Moon that comes closer](MOON.md), so far without its breaking up. So have [the dark years after a large asteroid](DARK.md) and [a comet in pieces](COMET.md). None of the others is in the app yet. What is being built now is in
[PLAN.md](PLAN.md).

"Our sum" marks rough arithmetic that nobody has checked. Papers that could only be read in part are listed in
[What could not be checked](#what-could-not-be-checked).

## In short

About 30 ways the world could end or be badly hurt were looked at. Eleven are worth having. They are in order, judged by how good they are to play with, how honestly they can be worked out, and how much work they take.

1. **A great earthquake and its tsunami.** Nearly done already. The app has the sea, the shaking and the people, and its tests already contain the published formula for a slipping fault, checked against Japan in 2011.
2. **An exploding star.** One event covers both the gamma-ray burst and the supernova. You slide the star closer. There is a flash in the sky, then years of a damaged ozone layer and sunburn within minutes.
3. **A supervolcano.** Ash over half a continent, then a cold summer. It needs a small climate model, and that model is the key to five other events.
4. **What comes after the nuclear war.** Smoke, cold and hunger. Little work once the climate model exists.
5. **A giant solar storm.** Northern lights over Spain and power cuts. Beautiful and real, but it kills almost nobody directly.
6. **A passing star throws the Earth out.** The orbits are exact science. The freezing afterwards uses the climate model.
7. **The Earth stops turning.** Impossible, but what follows is plain physics: the sea runs to the poles and London ends up under more than 2 km of water.
8. **The Sun changes.** It grows old, dims or goes out.
9. **The Moon comes closer.** Giant tides, then it breaks up.
10. **A lake that breathes out gas.** Small, local and true.
11. **A pandemic.** Good to play with, but not physics.

**Build first: the earthquake, the exploding star and the supervolcano**, in that order. The first is cheap and the best tested. The second covers two famous ones in a single event. The third brings the climate model.

**Spectacular but hard: the Moon.** Tides hundreds of metres high on real coasts, then the Moon torn into a ring and falling as rock. The tides can be done well. The breaking up is the hard part.

## Contents

- [Scores](#scores)
- [Four new parts do most of the work](#four-new-parts-do-most-of-the-work)
- Events [1](#1-a-great-earthquake-and-its-tsunami), [2](#2-an-exploding-star), [3](#3-a-supervolcano), [4](#4-what-comes-after-the-nuclear-war), [5](#5-a-giant-solar-storm), [6](#6-a-passing-star), [7](#7-the-earth-stops-turning), [8](#8-the-sun-changes), [9](#9-the-moon-comes-closer), [10](#10-a-lake-that-breathes-out-gas), [11](#11-a-pandemic)
- [Small additions to what exists](#small-additions-to-what-exists)
- [Dropped, and why](#dropped-and-why)
- [What the interface needs](#what-the-interface-needs)
- [What could not be checked](#what-could-not-be-checked)
- [Sources](#sources)

## Scores

Fun and honesty are a judgement, out of 5. "Honest" means how well published physics covers what the user sees.

| | Event | Fun | Honest | Work | Runs live? | How likely |
|---|---|---|---|---|---|---|
| 1 | Great earthquake | 4 | 5 | Small | Yes, sea in the background as now | One to three of magnitude 9 per century |
| 2 | Exploding star | 4 | 4 | Medium | Yes | Within 20 parsecs: about once in 60 million years |
| 3 | Supervolcano | 5 | 3 | Medium to large | Yes | About once in 17,000 years somewhere |
| 4 | After the war | 4 | 3 | Small after 3, else medium | Yes | Nobody can say |
| 5 | Solar storm | 3 | 4 | Small to medium | Yes | Estimates run from 0.5% to 12% per decade |
| 6 | Passing star | 5 | 4 | Medium after 3 | Yes | Earth thrown out: 1 in 170,000 per billion years |
| 7 | Earth stops turning | 5 | 4 after the miracle | Small (slow stop), medium (sudden) | Yes | Impossible |
| 8 | The Sun changes | 4 | 3 | Small after 3 | Yes | Certain, in about a billion years |
| 9 | The Moon comes closer | 5 | 3 | Large | Tides yes, break-up needs tables | Impossible without a cause |
| 10 | Gas lake | 3 | 4 | Medium | Yes | Happened in 1984 and 1986 |
| 11 | Pandemic | 4 | 3 | Medium | Yes | Certain to happen again, size unknown |

"Runs live" is a judgement from the size of the sums. Nothing was built or timed.

## Four new parts do most of the work

The events fall into families. Each family needs one new piece of physics in `ImpactCore`.

| New part | What it is | Serves |
|---|---|---|
| **Climate by latitude** | Heat in, heat out and heat moved towards the poles, for land and sea separately, day by day for years | 3, 4, 6, 7, 8, and the cold after a large asteroid, which the app leaves out today |
| **Rays, ozone and sunburn** | How much radiation arrives, how much ozone it destroys, how strong the sun is at the ground | 2, 4, 5 |
| **Orbits** | A handful of bodies pulling on each other | 6, 9 |
| **Magnetic latitude** | The published map of the Earth's field | 5 |

**The climate model** is one equation, in [Spiegel, Menou & Scharf 2009](https://arxiv.org/abs/0807.4180), Eq. 1:

`C dT/dt − d/dx [ D (1 − x²) dT/dx ] + I = S (1 − A)`

- `x` is the sine of latitude and `T` the temperature.
- `C` is how much heat the ground or sea holds, and `D` how well heat moves towards the poles.
- `I` is heat lost to space, `S` sunlight and `A` the share of it reflected.

The authors report that it matches the Earth's real temperature by latitude, except around Antarctica, and roughly the seasons. It can fall into a frozen state and stay there.

It gives a temperature for a latitude, not weather for a town. The app should say so. For a volcano or a war, larger models have been run, and their results can be used to check this one.

## 1. A great earthquake and its tsunami

**You choose** a place on a fault, the magnitude (7 to 9.5) and how deep it is. A second kind is a landslide into the sea, by volume (1 to 3,000 km³).

**You see** the sea floor jump by metres and the shaking spread out as a ring. Then the wave crosses the real ocean. From your place: how many seconds until the shaking, how strong it is, then how many minutes until the water, how high and how far inland.

**Numbers.** Your place: shaking on the 12-step scale, arrival and height of the wave. World: people in each shaking zone, deaths from shaking, coast flooded. The app does not count people drowned today, so that stays blank until there is a sourced model.

**Physics**
- **Sea floor:** [Okada 1985](https://doi.org/10.1785/bssa0750041135), a formula for how a slipping fault lifts the ground. The app has it in `Tests/EvidenceTests.cpp` and it passes Okada's own check.
- **Where the faults are:** [Slab2](https://doi.org/10.1126/science.aat4723) from the US Geological Survey, a map in depth of all active subduction zones.
- **Size of the fault for a magnitude:** [Strasser et al. 2010](https://doi.org/10.1785/gssrl.81.6.941).
- **Deaths from shaking:** [Jaiswal & Wald 2010](https://doi.org/10.1193/1.3480331) give a death rate for each level of shaking and each country, fitted to earthquakes from 1973 to 2007.

**Well known:** the lift, the wave and its arrival. **Disputed:** how large a given fault can go. [McCaffrey 2008](https://doi.org/10.1130/g24402a.1) argues that no subduction zone can be ruled out for magnitude 9.

**Landslides are far less certain.** For La Palma, [Ward & Day 2001](https://doi.org/10.1029/2001gl013110) had waves of 20 to 25 m in Florida from 500 km³. [Løvholt et al. 2008](https://doi.org/10.1029/2007jc004603) report that others found much smaller waves, and that many experts think a slide that size in one go is unlikely. They also needed a model in which short waves spread out. The app's sea does not have that, so it would show landslide waves too high far away.

**Check against:** Japan 2011 and Sumatra 2004, both in the tests now. Deep-sea heights for 2011 come out at 1.04 times those measured. For landslides, the Storegga slide off Norway: [about 3,000 km³, with 10 to 20 m on the Norwegian coast, over 12 m in Shetland and 3 to 6 m in Scotland](https://spiral.imperial.ac.uk/entities/publication/8dffbc98-f1cb-4883-b61d-abe0ee6c52fe).

**Reuse:** sea, relief, shaking scale, people, arrival times. **New:** move the fault formula into the core, add the fault map, and add a shaking rule for a long fault. The rule in use now measures from a point, which is wrong for a break 500 km long.

**The look** comes from the model: ground heights and waves are both calculated.

**Work: small** for earthquakes, medium for landslides.

**How likely:** [one to three of magnitude 9 per century](https://doi.org/10.1130/g24402a.1).

## 2. An exploding star

One event with a choice of star, because they all do the same thing: rays hit the top of the air, and the ozone layer suffers.

**You choose** the kind and the distance, plus the date and hour, which decide which half of the Earth faces it.

| Kind | Slider | Where it starts to be deadly |
|---|---|---|
| Gamma-ray burst pointed at us | 0.1 to 10 kiloparsecs (300 to 33,000 light years) | [About 2 kiloparsecs](https://arxiv.org/abs/astro-ph/0505472) |
| Supernova | 5 to 200 parsecs (16 to 650 light years) | 8 to 20 parsecs, [up to 50 for a rare kind bright in X-rays](https://arxiv.org/abs/2210.11622) |
| Two neutron stars colliding | 1 to 100 parsecs | [About 11 parsecs](https://arxiv.org/abs/2310.11627) |
| Magnetar flare, like the one of 2004 | 0.5 to 50 parsecs | About 1 to 4 parsecs (our sum, from the [energy measured](https://arxiv.org/abs/astro-ph/0503030)) |

**You see**
- **Gamma-ray burst.** For some ten seconds the half of the Earth facing it is lit from above. The other half notices nothing. In the weeks after, a map of lost ozone spreads from there, and for years the sun burns.
- **Supernova.** A new star, bright by day. It fades over months. X-rays may follow within months or years, and cosmic rays after hundreds to thousands of years.

**Numbers**
- **Burst at 2 kiloparsecs** (100 kJ on each square metre): [38% of the world's ozone lost, up to 74% in places, at least 10% still missing after 5 to 7 years, back to normal after 10 to 12](https://arxiv.org/abs/astro-ph/0505472). DNA damage reaches 16 times the usual yearly average.
- **Your place, our sum:** noon in Madrid in June goes from a UV index of 10 to 19 with 38% lost, and to 28 with 55% lost.
- **Supernova at 10 parsecs:** about 40 times as bright as the full Moon, from the [average brightness of the commonest kind](https://arxiv.org/abs/1403.5755). As a test, the same sum for Betelgeuse at 200 parsecs gives a tenth of the full Moon. [Published forecasts](https://www.astronomy.com/science/when-betelgeuse-goes-supernova-what-will-it-look-like-from-earth/) say about a ninth.
- **Deaths:** blank. Nobody has a sound way to turn lost ozone into deaths.

**Physics**
- **Energy arriving:** the energy sent out over `4 π d²`.
- **Ozone lost:** grows with the energy per square metre to the power of about 0.3 ([Brunton et al. 2023](https://arxiv.org/abs/2210.11622), from the runs of Thomas et al.). It hardly matters whether the energy comes in a second or in months ([Ejzak et al. 2007](https://arxiv.org/abs/astro-ph/0604556)).
- **Flash at the ground:** [between 0.2% and 4% arrives as ultraviolet light](https://arxiv.org/abs/astro-ph/0308311).
- **Sunburn:** `UV index = 12.5 × cos(sun's angle)^2.42 × (ozone/300)^−1.23`, from [Madronich 2007](https://doi.org/10.1111/j.1751-1097.2007.00200.x), as printed in [Vasi & Stefu 2022](https://doi.org/10.2478/awutp-2022-0008). It was fitted to normal ozone, so large losses go beyond its data.
- **X-ray supernovae:** deadly out to `14 parsecs × (energy / 10⁴⁹ erg)^½` ([Brunton et al.](https://arxiv.org/abs/2210.11622), Eq. 4).

**Disputed, and the app should show it**
- The deadly distance for a supernova was put at [8 parsecs](https://arxiv.org/abs/astro-ph/0211361) in 2003 and at [20](https://arxiv.org/abs/2301.05757) in 2023. A chemistry and climate model of 2024 found the opposite: [the air protects us well, and the ozone loss is about what our own chemicals did](https://doi.org/10.1038/s43247-024-01490-9). Show a low and a high value.
- [Piran & Jimenez 2014](https://arxiv.org/abs/1409.2506) quote a loss of 68% for a burst ten times weaker than the one above. That does not fit the averages printed by Thomas et al. Use the original.

**Check against:** the ozone runs above. In the real sky, the burst of October 2022 [disturbed the upper air measurably](https://arxiv.org/abs/2210.15284).

**Reuse:** globe, day and night, stars, layers and place results. **New:** the ozone part, which is small, and a table of ozone loss by latitude and month taken from Thomas et al.

**The look:** the star's place and brightness, the lit half and the ozone map come from the model. The colour of the flash needs its own source.

**Work: medium.** The sums are quick. The work is in the tables and the view of the sky.

**How likely:** supernovae within a distance `D` come about [2 per million years × (D / 100 parsecs)³](https://arxiv.org/abs/1102.2830), so one within 20 parsecs every 60 million years. For bursts, [a 50% chance that a deadly one happened in the last 500 million years](https://arxiv.org/abs/1409.2506).

## 3. A supervolcano

**You choose** a volcano (Yellowstone, Toba, Taupo, Campi Flegrei or anywhere), the volume of magma (1 to 5,000 km³), how long it lasts (hours to a month), the sulphur (1 to 1,000 million tonnes) and the season.

**You see** a column rise and spread into an umbrella wider than a country. Ash falls over days. Then a thin veil goes round the world in weeks and the globe cools for years. From your place: the hour the sky goes dark, the depth of ash, whether roofs hold, then next summer's temperature.

**Numbers**
- **Yellowstone, 330 km³ of magma:** [decimetres to metres of ash in the northern Rockies, centimetres to decimetres in the northern Midwest, millimetres to centimetres on the coasts](https://doi.org/10.1002/2014gc005469). The cloud pushes ash more than 1,500 km even against the wind.
- **World:** cooling, sunlight lost, people under more than 10 cm of ash, roofs lost.

**Physics**
- **Height of the column:** `H = 0.345 × (kg per second)^0.226` km, fitted to 130 eruptions ([Aubry et al. 2023](https://nora.nerc.ac.uk/536196/)).
- **Ash:** grains carried by the wind while they fall and spread, as in [Bonadonna et al. 2005](https://doi.org/10.1029/2003jb002896). Large eruptions also need the umbrella to push outwards ([Costa et al. 2013](https://doi.org/10.1002/grl.50942), [Mastin et al. 2014](https://doi.org/10.1002/2014gc005469)).
- **Veil:** [Easy Volcanic Aerosol](https://doi.org/10.5194/gmd-9-4049-2016), a small published model of how the haze spreads by latitude, or its [successor](https://doi.org/10.1029/2019jd031303), which includes the height of the eruption.
- **Cooling:** the climate model above.

**Disputed: how cold it gets.** Everything depends on the size of the haze droplets, and nobody measured them for a giant eruption.

| Study | Toba, 74,000 years ago |
|---|---|
| [Timmreck et al. 2010](https://doi.org/10.1029/2010gl045464) | 3.5 °C colder worldwide, up to 12 °C in some places, for 9 to 10 years |
| [McGraw et al. 2024](https://doi.org/10.1175/jcli-d-23-0116.1) | Unlikely to exceed 1.5 °C, however large the eruption |

So droplet size should be a slider, or the result a range.

**Check against:** Pinatubo 1991, with [about 20 million tonnes of sulphur dioxide](https://science.nasa.gov/earth/earth-observatory/volcanos-and-climate-change/) and [roughly 0.5 °C of cooling](https://pubs.usgs.gov/pinatubo/self/). For ash, the published Yellowstone maps.

**Reuse:** debris thickness and its deaths on roofs (the app's rule already comes from volcanic ash), the cloud simulation for the column, people. NOAA's long-term average winds come from the same free archive as `Art/damp.py`. **New:** falling ash, the veil and the climate.

**Leave blank at first:** glowing avalanches near the volcano. They kill most people close by, and the app should say they are missing.

**The look:** ash cover, the umbrella and the dimmed sun come from the model. The column needs a steady source of heat, where today's cloud starts from one hot ball.

**Work: medium to large.** Each part is known, but there are three of them.

**How likely:** somewhere in the world, [once in about 17,000 years, with a range of 5,200 to 48,000](https://doi.org/10.1016/j.epsl.2017.11.015). Yellowstone: [1 in 730,000 per year](https://www.usgs.gov/observatories/yvo/news/so-when-will-next-eruption-yellowstone-happen), and perhaps never again.

## 4. What comes after the nuclear war

This is not a new event. It is a button on the results of a war: **"What comes after"**.

**You choose** how much of each city burns, how much of the smoke gets high up, and the month.

**You see** smoke rise from the burnt cities, join into a belt and close over the hemisphere. Temperature falls on the map month by month. Your place gets its summer temperature and sunlight for the next ten years.

**Numbers**, from [Xia et al. 2022](https://doi.org/10.1038/s43016-022-00573-0):

| Smoke high up | Cooling over farmland | Sunlight lost there | Deaths, mostly hunger |
|---|---|---|---|
| 5 million tonnes | 1.5 °C | 10 W/m² | |
| 150 million tonnes | 14.8 °C | 130 W/m² | More than 5 billion |

They put a war between India and Pakistan at more than 2 billion dead. A later sunburn problem follows: [75% of the ozone lost worldwide at the worst](https://doi.org/10.1029/2021jd035079).

**Physics.** The app can work out the smoke from its own bombs and its own map of people. [Toon et al. 2019](https://doi.org/10.1126/sciadv.aay5478) take 13 km² burnt for 15 kt, in step with the yield, 11,000 kg of things that burn per person, and 2% of what burns turning into soot. As a test: 100 bombs of 15 kt on cities with 20,000 people per km² give 5.7 million tonnes. The well-known figure for that war is 5.

**Disputed, more than anything else here**
- [Reisner et al. 2018](https://doi.org/10.1002/2017jd027331), at Los Alamos, found no nuclear winter for the India and Pakistan case. [Robock et al.](https://doi.org/10.1029/2019jd030777) answered that they had burnt a suburb with a golf course.
- [Wagman et al. 2020](https://doi.org/10.1029/2020jd033056), at Livermore, found that it depends on the fuel. With 1 g/cm² nothing happens to the climate. With 16 g/cm² it cools, for about 4 years and not 8 to 15.
- [Tarshish & Romps 2022](https://doi.org/10.1029/2022jd036667) found that the smoke reaches that height only if the air is damp.
- The [US National Academies](https://www.nationalacademies.org/news/potential-environmental-effects-of-nuclear-war-new-report) reported large gaps at every step in 2025.

So the answer must be a range that includes "almost nothing". For large wars, two climate models agree on [frost in summer over much of the north](https://doi.org/10.1029/2019jd030509), once 150 million tonnes are up there.

**Reuse:** wars, burnt areas, people. **New:** smoke from people, and the climate model. Hunger should be shown as the published figure, not calculated.

**The look:** the veil's thickness and spread come from the model.

**Work: small** once the climate model exists.

**How likely:** no sound figure exists, so give none.

## 5. A giant solar storm

**You choose** the strength (from 1989 to several times the Carrington storm of 1859), the hour, and how strong the Earth's magnetic shield is (100% down to 5%). The last one covers a reversal of the magnetic field, which is too slow to be an event of its own.

**You see** a flare. The sunlit half loses radio at once. Fast particles follow, and a day or so later the northern lights spread down the globe. From your place: whether you see them, how high in the sky, and how strong the current in the power lines would be.

**Numbers**

| Place | Magnetic latitude | Pull on power lines in a once-a-century storm |
|---|---|---|
| Edinburgh | 58° | 6.5 volts per km |
| London | 53° | 3.7 |
| New York | 50° | 2.4 |
| Madrid | 43° | 1.3 |

That is our sum from the [American grid standard](https://www.nerc.com/pa/Stand/Project201303GeomagneticDisturbanceMitigation/Benchmark_GMD_Event_Dec5_redline.pdf): 8 volts per km, times a factor that falls from 1 at 60° to 0.1 at 40°, over standard ground. Real ground changes it several times over.

**Physics**
- **Magnetic latitude:** the [international reference field](https://www.ncei.noaa.gov/products/international-geomagnetic-reference-field), free to use.
- **How far the lights reach:** [Blake et al. 2021](https://doi.org/10.1029/2020ja028284). Their simulated Carrington storm brings them to 35.5° magnetic latitude.
- **Particles and ozone:** [Sukhodolov et al. 2017](https://doi.org/10.1038/srep45257) for the storm of the year 774. It upset the polar stratosphere for at least a year, but it was no catastrophe.

**Known and disputed**
- **1859:** a strength of [866 to 964 on the usual scale](https://pubs.usgs.gov/publication/70257808), against [589 in 1989](https://arxiv.org/abs/2205.09265).
- **The storm of 774:** [at least 5 times](https://doi.org/10.1038/ncomms9611) or [40 to 50 times](https://doi.org/10.1038/srep45257) stronger than any measured, depending on the study.
- **How large the Sun can go:** other Sun-like stars have flares of 10³⁴ erg [once a century](https://doi.org/10.1126/science.adl5441) in one count and [once in 6,000 years](https://arxiv.org/abs/2205.09265) in another.
- **Weak shield:** a claim that the reversal 42,000 years ago [changed the climate and life](https://doi.org/10.1126/science.abb8677) has been [strongly contested](https://doi.org/10.1126/science.abh1878).

**Leave blank:** who loses power and who dies. That needs the real grid, which is not public. One study priced a blackout of [two thirds of the USA at $41.5 billion a day](https://www.jbs.cam.ac.uk/insight/2017/severe-space-weather). It can be quoted, not calculated.

**Check against:** March 1989, and where the lights were seen in 1859, down to about 25° magnetic latitude.

**Reuse:** globe, layers, place. **New:** magnetic latitude and the lights.

**The look:** where the lights are and how strong comes from the model. The curtains and rays would be drawn, and must be labelled so.

**Work: small to medium.**

**How likely:** for a Carrington storm in the next ten years, [0.5 to 1.9%](https://doi.org/10.1038/s41598-019-38918-8) or [about 12%](https://doi.org/10.1029/2011sw000734).

## 6. A passing star

A star pulls the Earth out of its orbit. A rogue planet or a black hole is the same sum with a dark visitor.

**You choose** the visitor (0.01 to 10 times the Sun's mass, bright or dark), its speed (5 to 100 km/s), how close it comes (0.2 to 100 times the Earth's distance from the Sun) and the direction.

**You see** a new star. At 30 km/s, a star like the Sun is as bright as Jupiter ten thousand years before, close to a full Moon 160 years before, and a second Sun in the last years. The planets start to swerve. Then the Earth's path bends. It ends up nearer, further, on a long oval, following the other star, or alone. After that the clock runs on and the Earth freezes or bakes.

**How close is close enough?** Our own quick sum: Sun, star and Earth only, with 200 to 400 random cases for each row. `Orbits` in `ImpactCore`, with all planets and the Moon and checked against REBOUND, finds a little more: 41% instead of 32% at 0.8 au, and 45% instead of 24% for the slow star at 0.7 au. In 2 or 3 of 100 cases the Moon falls on the Earth.

| Star | Closest distance to the Sun | Earth leaves the Sun | If it stays, how oval its orbit becomes (now 0.017) |
|---|---|---|---|
| Like the Sun, 30 km/s | 0.2 au | 76% | 0.81 |
| | 0.8 au | 32% | 0.57 |
| | 1.6 au | 9% | 0.28 |
| | 2.5 au | under 1% | 0.13 |
| | 3.4 au | none | 0.05 |
| | 8.2 au | none | 0.001 |
| Like the Sun, 10 km/s | 0.7 au | 24% | 0.47 |
| | 2.6 au | none | 0.03 |
| Red dwarf, 0.3 Suns, 30 km/s | 0.3 au | 22% | 0.59 |
| | 1.1 au | 5% | 0.22 |
| | 2.0 au | none | 0.08 |

One au is the distance from the Earth to the Sun. So a star like the Sun must come within about 2.5 au, well inside the orbit of Jupiter, to take the Earth directly. From further out it can still upset the giant planets, which then upset us over millions of years.

The slider should set this closest distance, not where the star was aimed. The Sun pulls slow stars in: one at 10 km/s that is aimed 5 au wide passes at 0.7.

**Numbers for your place** if the Earth is thrown out: days until frost, until −50 °C, until the harbour freezes. In a simple sum with air and a little soil, the average reaches 0 °C after about 10 days. With the warmth of the sea shared out, it takes about 5 months. Land falls first and coasts last. In the end only heat from inside the Earth is left, about 36 K, and the air itself lies on the ground as a frozen layer about 10 m thick.

**Physics**
- **Orbits:** Newton's gravity, with a method for close passes such as [IAS15](https://arxiv.org/abs/1409.4779). Starting places from [NASA's published elements](https://ssd.jpl.nasa.gov/planets/approx_pos.html). This is exact.
- **Freezing:** the climate model, then ice growing on the sea. [Abbot & Switzer 2011](https://arxiv.org/abs/1102.1108) found that a lone planet keeps a sea under its ice only if it has about 3.5 times the Earth's mass. So ours would freeze through, over up to a million years.

**Check against:** [Raymond et al. 2024](https://arxiv.org/abs/2311.12171), 12,000 runs of a star passing within 100 au. All eight planets survive on orbits like today's in 92% of them.

**Reuse:** stars, globe, place, chart through time. **New:** orbits, a view of the solar system, frost and ice on the globe.

**The look:** paths, brightness of the star, sunlight and ice cover all come from the model.

**Work: medium** after the climate model. The new view of the solar system is most of it.

**How likely:** a star within 100 au has a chance of [about 1% per billion years](https://arxiv.org/abs/2311.12171). Given that, the Earth is thrown out in 6 of 10,000 cases. Together: 1 in 170,000 per billion years.

## 7. The Earth stops turning

**You choose** a slow stop (the length of the day from 24 hours to a year) or a sudden one.

**You see, slow stop:** the turning Earth bulges at the middle, and the sea bulges with it. As it slows, the sea drains to the poles. The coast moves on the real map until there are two polar oceans and one belt of land around the equator. In the end a day lasts a year.

**You see, sudden stop:** the ground stops and the air does not. It moves east at 465 m/s at the equator, 354 in Madrid and 290 in London. The sea follows.

**Numbers for the slow stop.** Our sum, from the app's own relief map with the same amount of water:

| Place | Sea level changes by | The town is then |
|---|---|---|
| North Pole | +6.8 to +7.6 km | under 11 to 12 km of water |
| Moscow | +3.4 to +3.7 km | under 3.2 to 3.5 km |
| London | +2.6 to +2.8 km | under 2.6 to 2.8 km |
| New York | +0.5 km | under 0.5 km |
| Madrid | +0.4 to +0.5 km | dry, by about 200 m |
| Tokyo | −0.4 to −0.5 km | dry |
| Singapore | −4.1 to −4.8 km | dry and 4.2 to 4.8 km above the sea, in thin air |

The range is without and with the pull of the moved water itself.

**Physics.** The sea lies level in gravity plus spin. Take away the spin, `½ Ω² R² cos²(latitude)`, and the level changes by 11 km between pole and equator. The rest is counting water. The sudden stop is an ordinary start for the sea model, with a current of `Ω R cos(latitude)`.

**Well known:** the final sea, for as long as the rock keeps its shape. **Left out:** the rock gives way too. At once it springs back a little, which leaves about 70% of the changes above (Love numbers of the Earth, `1 + k₂ − h₂` ≈ 0.69). The app should count this. Over thousands of years it would lose the rest of its bulge, and then the sea would come back. **Impossible:** something would have to take away 2 × 10²⁹ joules, enough to boil away all the sea about 60 times. The app should say that this part is magic.

**Check against:** [Esri's map of 2010](https://www.esri.com/news/arcuser/0610/nospin.html), with two polar oceans and one continent between them.

**Reuse:** relief, sea and people, so it can count who ends up under water. **New:** very little for the slow stop. The sudden one needs a wind model that goes round the globe, because the present one works in rings around one point.

**The look** is all from the model, and it is one of the best pictures in this list.

**Work: small** for the slow stop, medium for the sudden one.

## 8. The Sun changes

**You choose** the date, from today to 7.6 billion years ahead, or simply how bright the Sun is (0 to 150%) and how much carbon dioxide there is. At 0% the Sun goes out.

**You see** the ice go, the sea steam, the land turn brown, and at last a red Sun filling the sky. Turned the other way, ice creeps from the poles. Past a certain point it closes over the equator by itself: snowball Earth.

**Numbers**

| When | What | Source |
|---|---|---|
| Every 110 million years | The Sun gets 1% brighter | [Schröder & Smith 2008](https://arxiv.org/abs/0801.4031) |
| 1.08 ± 0.14 billion years | Oxygen falls below 1% of today's | [Ozaki & Reinhard 2021](https://arxiv.org/abs/2103.02694) |
| Not before 1 billion years, at 10% more sunlight | The sea can boil away | [Leconte et al. 2013](https://arxiv.org/abs/1312.3337) |
| 7.6 billion years | The Sun is 256 times as wide and swallows the Earth | Schröder & Smith |

**Disputed:** the limit for boiling. An [older model without clouds](https://doi.org/10.1016/0019-1035(88)90116-9) put it at 40% more sunlight. For the snowball, ice did reach the sea at all latitudes [twice, once for 58 million years](https://doi.org/10.1126/sciadv.1600983), and it took carbon dioxide at about a hundred times today's level to end it.

**Check against:** today's temperatures by latitude, and the published limits above.

**Reuse:** almost nothing but the globe and your place. **New:** the climate model, which the volcano brings.

**The look:** ice, heat, and the Sun's size and colour come from the model. Plants and deserts would be drawn.

**Work: small** after the climate model. The simple equation is weak in hot, wet air, so near boiling the app should follow the published limits.

**How likely:** certain.

## 9. The Moon comes closer

The spectacular one.

**You choose** how close the Moon is (384,000 km down to 10,000 km), as a slider or as a slow spiral.

**You see** the Moon grow and the tides with it. The first towns flood at every high tide, then whole plains twice a day. At about 42,000 km the Moon hangs still over one side of the world. At about 18,400 km the Earth pulls it apart and it spreads into a ring. Then rock falls.

| Distance | A month lasts | Tide in an ideal ocean | Width in the sky |
|---|---|---|---|
| 384,400 km, today | 27 days | 0.5 m | 1 × |
| 100,000 km | 3.6 days | 30 m | 4 × |
| 60,000 km | 40 hours | 140 m | 6 × |
| 40,000 km | 22 hours | 475 m | 10 × |
| 18,400 km | 7 hours | 4.9 km | 21 × |

These are our sums: the tide grows with one over the distance cubed. On the real sea floor the tide would be very different from place to place, and that is why it is worth simulating.

**Physics**
- **Tides:** the sea model with the Moon's pull added. [Egbert 2001](https://ntrs.nasa.gov/citations/20020034755) got today's tides within 5 cm in the open sea that way. They needed the water's own gravity, a drag from waves inside the sea, and cells of 1/12 of a degree. The app's cells are about eight times larger. [MOON.md](MOON.md) says how close it comes.
- **Breaking up:** inside about 2.9 Earth radii a loose body cannot hold together. A solid one may last until it is closer.
- **Rain of rock:** the app's model of falling debris heating the sky. Our sum: 0.15% of the Moon coming down brings enough heat to boil away the sea.

**Well known:** tides and orbits. **Hard:** the break-up. Published work on the Moon's birth finds that [common simulations of 100,000 to a million particles can get even large features wrong](https://arxiv.org/abs/2210.01814), and that it takes 10 million or more. That cannot run live. It needs films worked out beforehand, or a simple rule and an honest note.

**Check against:** measured tides of today at any port.

**Reuse:** sea, falling debris, orbits from event 6. **New:** the pull of the tide, gravity between pieces of rock, a ring.

**The look:** water, Moon and ring from the model.

**Work: large.** The tides alone are medium and make a good event by themselves.

**How likely:** it cannot happen. The Moon would have to lose about 8 × 10²⁹ joules.

## 10. A lake that breathes out gas

In 1986 Lake Nyos in Cameroon let out about [1 km³ of carbon dioxide](https://pubs.usgs.gov/of/1987/0097/report.pdf). It ran down the valleys at night and killed about 1,700 people.

**You choose** the lake (Nyos, Monoun, Kivu, or anywhere as a what-if), the amount of gas (0.01 to 300 km³) and the wind.

**You see** a layer of heavy gas pour down real valleys like water. From your place: how deep it is, how strong, and whether you wake up.

**Numbers.** Nyos: about 29 km² covered. Kivu is the real danger: [300 km³ of carbon dioxide, 60 km³ of methane and two million people on its shore](https://doi.org/10.1029/2004gc000892). That study expected it to come close to saturation within this century.

**Physics:** the same kind of equations as the app's sea, for a thin layer of heavy gas that mixes with air: [TWODEE-2](https://doi.org/10.1016/j.cageo.2007.12.017). A newer version was [tested on Nyos against the share of people killed in each village](https://nhess.copernicus.org/articles/17/861/2017/). Lethal doses of carbon dioxide come from the [UK's safety regulator](https://www.hse.gov.uk/carboncapture/major-hazard.htm).

**Well known:** what happened and how the gas flows. **Disputed:** what sets it off, and the volume.

**Reuse:** water solver, people, deaths. **New:** mixing with air, and land heights finer than the app's 18 km cells. The [Copernicus map](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) at 30 or 90 m is free.

**The look:** the gas is invisible. Colouring it by strength is honest if the app says so.

**Work: medium.** **How likely:** it happened twice in two years, at two of the three lakes.

## 11. A pandemic

**You choose** where it starts, how easily it spreads, how long people carry it unnoticed, how many die, and when flights stop.

**You see** the map light up city by city. From your place: the week it arrives, the week it peaks, how many are ill.

**Physics:** none, but well-tested sums. People move between being well, infected and recovered in each place. Travel on the ground can be worked out [from the map of people alone](https://arxiv.org/abs/1111.0586). Air travel sets the pace between continents: [Brockmann & Helbing 2013](https://doi.org/10.1126/science.1245200) predicted arrival times from flights. [Balcan et al. 2009](https://doi.org/10.1073/pnas.0906910106) joined the two.

**Check against:** arrival times of the flu of 2009 and of SARS in 2003. For size, [1918: 500 million infected and at least 50 million dead](https://archive.cdc.gov/www_cdc_gov/flu/pandemic-resources/1918-pandemic-h1n1.html).

**Weak spots:** how people behave decides the result, and no formula gives that. Good flight data costs money. The free set of [OpenFlights](https://openflights.org/data.php) is from 2014, and by its own words "of historical value only".

**Reuse:** people and map. **New:** the rest. **The look:** colours on a map and nothing else.

**Work: medium.** It is last because it breaks the rule that everything comes from physics. Not decided yet.

## Small additions to what exists

- **A broken comet**, [built since](COMET.md). Shoemaker-Levy 9 hit Jupiter in 1994 as [21 pieces over a week](https://science.nasa.gov/science-news/news-articles/the-lasting-impacts-comet-shoemaker-levy-9). The app can already add up many bombs. Doing the same for asteroids gives a string of impacts around the turning Earth.

## Dropped, and why

| Idea | Why not |
|---|---|
| Magnetic field reversal by itself | Very slow (the last one took [thousands of years](https://www.nsf.gov/news/earths-last-magnetic-field-reversal-took-far)), and it hurts satellites and power lines more than people. The danger is a weak shield and a giant solar storm together, so it is a slider in event 5 |
| Magnetar flare by itself | The same as event 2 |
| Rogue planet, black hole | The same as event 6 |
| Flood basalts | Too slow to watch. The Siberian eruptions went on [before, during and after the extinction](https://doi.org/10.1126/sciadv.1500470) |
| Oxygen loss | A line in event 8. By itself there is nothing to see |
| Seas without oxygen, poison gas from the sea | No simple tested model of where and how much |
| Interstellar dust cloud | [May have happened 2 to 3 million years ago](https://doi.org/10.1038/s41550-024-02279-8), but the effect on climate is unknown |
| Comet shower | Millions of years of ordinary impacts. The app has those |
| A star torn apart, or our galaxy's black hole waking up | Too far away to matter here |
| Vacuum decay | No warning and nothing to see. [Not expected for at least 10⁶⁵ years](https://arxiv.org/abs/1707.08124) |
| Strangelets | [Cosmic rays have hit the Moon for billions of years, and it is still there](https://arxiv.org/abs/hep-ph/9910333) |
| Hypercane, a storm over a very hot sea | Needs [water near 50 °C](https://en.wikipedia.org/wiki/Hypercane) and has never been seen. Perhaps later, as a result of an impact |
| All the ice melts | Honest and useful, but slow, and the app's land cells are too coarse for coasts |
| Satellites colliding in a chain | Nobody on the ground is hurt |
| Robots, nanotechnology, aliens | No published physics |

## What the interface needs

- **Start screen.** Three boxes become a list in groups: *From space*, *From the Earth*, *From people*, *Impossible, but what if*. Real events move inside each kind, or the list gets too long.
- **Place.** Many events have no point where they hit. "Where it happens" must be optional, or become a date and an hour, which decide the side of the Earth that faces the sky.
- **Clock.** It runs over one day now. It needs to reach from seconds to billions of years, with words such as "three winters later".
- **Map colours.** Show only what the event has. New ones: ozone and sunburn, sunlight, temperature that can also fall, ash, new coastline, northern lights.
- **Results.** They speak of the first day. Later deaths need their own line, and most of the time that line must be blank and say why.
- **A view of the sky** from your place, and one of the solar system.
- **In the code,** the three kinds are fixed in `EKind`, and much asks "is it nuclear?". Before the fourth event, each kind should describe itself: its settings, its colours, its clock and its story.

## What could not be checked

- **Read only as an abstract or a search extract**, because the publisher refused automated reading. The numbers quoted here appear there: Mastin 2014, Timmreck 2010, McGraw 2024, Coupe 2019, Reisner 2018, Wagman 2020, Tarshish 2022, Bardeen 2021, Blake 2021, Sukhodolov 2017, Christoudias 2024, Mekhaldi 2015, Moriña 2019, Jaiswal 2010, McCaffrey 2008, Slab2, Rougier 2018, Riley 2012, Oughton 2017, Brockmann 2013, Hill 2014 (Storegga), the National Academies report of 2025, and the USGS and NASA pages on Yellowstone and Pinatubo.
- **Xia 2022:** the table comes from the authors' preprint. The deaths are from the published abstract.
- **Known only by their listing or through others:** Strasser 2010, Costa 2013, Ward & Day 2001 (through Løvholt), Madronich 2007 (through Vasi & Stefu). Read them before writing code.
- **The grid standard** is the draft of December 2014, because the link to the final version was dead. Check the table against the current one.
- **Not looked up:** the step from haze to lost sunlight, the share of ultraviolet that burns skin during the flash, the radiation dose in aircraft during a storm like that of 774, and the licence of the OpenFlights data.
- **Marked "our sum"** means quick arithmetic to find sensible ranges for the sliders. It has not been reviewed.

## Sources

**Earthquakes and landslides**
- Okada 1985, [doi:10.1785/bssa0750041135](https://doi.org/10.1785/bssa0750041135)
- Hayes et al. 2018, Slab2, [doi:10.1126/science.aat4723](https://doi.org/10.1126/science.aat4723), [data](https://doi.org/10.5066/F7PV6JNV)
- Strasser et al. 2010, [doi:10.1785/gssrl.81.6.941](https://doi.org/10.1785/gssrl.81.6.941)
- Jaiswal & Wald 2010, [doi:10.1193/1.3480331](https://doi.org/10.1193/1.3480331)
- McCaffrey 2008, [doi:10.1130/g24402a.1](https://doi.org/10.1130/g24402a.1)
- Ward & Day 2001, [doi:10.1029/2001gl013110](https://doi.org/10.1029/2001gl013110)
- Løvholt et al. 2008, [doi:10.1029/2007jc004603](https://doi.org/10.1029/2007jc004603)
- Hill et al. 2014, Storegga, [Imperial College](https://spiral.imperial.ac.uk/entities/publication/8dffbc98-f1cb-4883-b61d-abe0ee6c52fe)

**Exploding stars**
- Thomas et al. 2005, [astro-ph/0505472](https://arxiv.org/abs/astro-ph/0505472)
- Ejzak et al. 2007, [astro-ph/0604556](https://arxiv.org/abs/astro-ph/0604556)
- Smith, Scalo & Wheeler 2004, [astro-ph/0308311](https://arxiv.org/abs/astro-ph/0308311)
- Piran & Jimenez 2014, [arXiv:1409.2506](https://arxiv.org/abs/1409.2506)
- Gehrels et al. 2003, [astro-ph/0211361](https://arxiv.org/abs/astro-ph/0211361)
- Thomas & Yelland 2023, [arXiv:2301.05757](https://arxiv.org/abs/2301.05757)
- Brunton et al. 2023, [arXiv:2210.11622](https://arxiv.org/abs/2210.11622)
- Christoudias et al. 2024, [doi:10.1038/s43247-024-01490-9](https://doi.org/10.1038/s43247-024-01490-9)
- Perkins et al. 2024, [arXiv:2310.11627](https://arxiv.org/abs/2310.11627)
- Melott & Thomas 2011, [arXiv:1102.2830](https://arxiv.org/abs/1102.2830)
- Palmer et al. 2005, magnetar, [astro-ph/0503030](https://arxiv.org/abs/astro-ph/0503030)
- Richardson et al. 2014, brightness, [arXiv:1403.5755](https://arxiv.org/abs/1403.5755)
- Astronomy magazine, Betelgeuse, [article](https://www.astronomy.com/science/when-betelgeuse-goes-supernova-what-will-it-look-like-from-earth/)
- Hayes & Gallagher 2022, [arXiv:2210.15284](https://arxiv.org/abs/2210.15284)
- Madronich 2007, [doi:10.1111/j.1751-1097.2007.00200.x](https://doi.org/10.1111/j.1751-1097.2007.00200.x)
- Vasi & Stefu 2022, [doi:10.2478/awutp-2022-0008](https://doi.org/10.2478/awutp-2022-0008)

**Volcanoes**
- Mastin et al. 2014, [doi:10.1002/2014gc005469](https://doi.org/10.1002/2014gc005469)
- Aubry et al. 2023, [NERC archive](https://nora.nerc.ac.uk/536196/)
- Bonadonna et al. 2005, [doi:10.1029/2003jb002896](https://doi.org/10.1029/2003jb002896)
- Costa et al. 2013, [doi:10.1002/grl.50942](https://doi.org/10.1002/grl.50942)
- Toohey et al. 2016, Easy Volcanic Aerosol, [doi:10.5194/gmd-9-4049-2016](https://doi.org/10.5194/gmd-9-4049-2016)
- Aubry et al. 2020, EVA_H, [doi:10.1029/2019jd031303](https://doi.org/10.1029/2019jd031303)
- Timmreck et al. 2010, [doi:10.1029/2010gl045464](https://doi.org/10.1029/2010gl045464)
- McGraw et al. 2024, [doi:10.1175/jcli-d-23-0116.1](https://doi.org/10.1175/jcli-d-23-0116.1)
- Rougier et al. 2018, [doi:10.1016/j.epsl.2017.11.015](https://doi.org/10.1016/j.epsl.2017.11.015)
- USGS on Yellowstone, [page](https://www.usgs.gov/observatories/yvo/news/so-when-will-next-eruption-yellowstone-happen)
- Self et al., Pinatubo, [USGS](https://pubs.usgs.gov/pinatubo/self/), and [NASA on volcanoes and climate](https://science.nasa.gov/earth/earth-observatory/volcanos-and-climate-change/)
- Burgess & Bowring 2015, [doi:10.1126/sciadv.1500470](https://doi.org/10.1126/sciadv.1500470)

**After a nuclear war**
- Xia et al. 2022, [doi:10.1038/s43016-022-00573-0](https://doi.org/10.1038/s43016-022-00573-0), [preprint](https://doi.org/10.21203/rs.3.rs-830419/v1)
- Toon et al. 2019, [doi:10.1126/sciadv.aay5478](https://doi.org/10.1126/sciadv.aay5478)
- Coupe et al. 2019, [doi:10.1029/2019jd030509](https://doi.org/10.1029/2019jd030509)
- Robock et al. 2007, [doi:10.1029/2006jd008235](https://doi.org/10.1029/2006jd008235)
- Reisner et al. 2018, [doi:10.1002/2017jd027331](https://doi.org/10.1002/2017jd027331), and the [comment on it](https://doi.org/10.1029/2019jd030777)
- Wagman et al. 2020, [doi:10.1029/2020jd033056](https://doi.org/10.1029/2020jd033056)
- Tarshish & Romps 2022, [doi:10.1029/2022jd036667](https://doi.org/10.1029/2022jd036667)
- Bardeen et al. 2021, [doi:10.1029/2021jd035079](https://doi.org/10.1029/2021jd035079)
- National Academies 2025, [summary](https://www.nationalacademies.org/news/potential-environmental-effects-of-nuclear-war-new-report)

**Solar storms and the magnetic field**
- Cliver et al. 2022, review, [arXiv:2205.09265](https://arxiv.org/abs/2205.09265)
- Love et al. 2024, [USGS](https://pubs.usgs.gov/publication/70257808)
- Blake et al. 2021, [doi:10.1029/2020ja028284](https://doi.org/10.1029/2020ja028284)
- Pulkkinen et al. 2012, [doi:10.1029/2011sw000750](https://doi.org/10.1029/2011sw000750)
- NERC benchmark, draft of December 2014, [PDF](https://www.nerc.com/pa/Stand/Project201303GeomagneticDisturbanceMitigation/Benchmark_GMD_Event_Dec5_redline.pdf)
- Sukhodolov et al. 2017, [doi:10.1038/srep45257](https://doi.org/10.1038/srep45257)
- Mekhaldi et al. 2015, [doi:10.1038/ncomms9611](https://doi.org/10.1038/ncomms9611)
- Vasilyev et al. 2024, [doi:10.1126/science.adl5441](https://doi.org/10.1126/science.adl5441)
- Moriña et al. 2019, [doi:10.1038/s41598-019-38918-8](https://doi.org/10.1038/s41598-019-38918-8)
- Riley 2012, [doi:10.1029/2011sw000734](https://doi.org/10.1029/2011sw000734)
- Oughton et al. 2017, [doi:10.1002/2016sw001491](https://doi.org/10.1002/2016sw001491), [summary](https://www.jbs.cam.ac.uk/insight/2017/severe-space-weather)
- Cooper et al. 2021, [doi:10.1126/science.abb8677](https://doi.org/10.1126/science.abb8677), and the [comment by Hawks](https://doi.org/10.1126/science.abh1878)
- International Geomagnetic Reference Field, [NOAA](https://www.ncei.noaa.gov/products/international-geomagnetic-reference-field)

**Orbits, climate and the Sun**
- Raymond et al. 2024, [arXiv:2311.12171](https://arxiv.org/abs/2311.12171)
- Kaib & Raymond 2025, [arXiv:2505.04737](https://arxiv.org/abs/2505.04737)
- Rein & Spiegel 2015, [arXiv:1409.4779](https://arxiv.org/abs/1409.4779)
- Planet positions, [NASA JPL](https://ssd.jpl.nasa.gov/planets/approx_pos.html)
- Abbot & Switzer 2011, [arXiv:1102.1108](https://arxiv.org/abs/1102.1108)
- Spiegel, Menou & Scharf 2009, [arXiv:0807.4180](https://arxiv.org/abs/0807.4180)
- Schröder & Smith 2008, [arXiv:0801.4031](https://arxiv.org/abs/0801.4031)
- Leconte et al. 2013, [arXiv:1312.3337](https://arxiv.org/abs/1312.3337)
- Ozaki & Reinhard 2021, [arXiv:2103.02694](https://arxiv.org/abs/2103.02694)
- Kasting 1988, [doi:10.1016/0019-1035(88)90116-9](https://doi.org/10.1016/0019-1035(88)90116-9)
- Hoffman et al. 2017, [doi:10.1126/sciadv.1600983](https://doi.org/10.1126/sciadv.1600983)

**Moon and spin**
- Egbert 2001, tides, [final report to NASA](https://ntrs.nasa.gov/citations/20020034755)
- Kegerreis et al. 2022, [arXiv:2210.01814](https://arxiv.org/abs/2210.01814)
- The limit of 2.9 Earth radii, [arXiv:1608.08959](https://arxiv.org/abs/1608.08959)
- Fraczek 2010, If the Earth stood still, [Esri](https://www.esri.com/news/arcuser/0610/nospin.html)

**Gas lakes**
- US Geological Survey 1987, Lake Nyos, [report 87-97](https://pubs.usgs.gov/of/1987/0097/report.pdf)
- Kling et al. 1987, [doi:10.1126/science.236.4798.169](https://doi.org/10.1126/science.236.4798.169)
- Schmid et al. 2005, Lake Kivu, [doi:10.1029/2004gc000892](https://doi.org/10.1029/2004gc000892)
- Folch et al. 2009, TWODEE-2, [doi:10.1016/j.cageo.2007.12.017](https://doi.org/10.1016/j.cageo.2007.12.017)
- Folch et al. 2017, [NHESS 17, 861](https://nhess.copernicus.org/articles/17/861/2017/)
- Health and Safety Executive, [carbon dioxide](https://www.hse.gov.uk/carboncapture/major-hazard.htm)
- Copernicus land heights, [ESA](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM)

**Pandemics**
- Brockmann & Helbing 2013, [doi:10.1126/science.1245200](https://doi.org/10.1126/science.1245200)
- Balcan et al. 2009, [doi:10.1073/pnas.0906910106](https://doi.org/10.1073/pnas.0906910106)
- Simini et al. 2012, [arXiv:1111.0586](https://arxiv.org/abs/1111.0586)
- 1918, [CDC](https://archive.cdc.gov/www_cdc_gov/flu/pandemic-resources/1918-pandemic-h1n1.html)
- OpenFlights, [data page](https://openflights.org/data.php)

**Dropped ideas**
- Opher et al. 2024, [doi:10.1038/s41550-024-02279-8](https://doi.org/10.1038/s41550-024-02279-8)
- Andreassen, Frost & Schwartz 2018, [arXiv:1707.08124](https://arxiv.org/abs/1707.08124)
- Jaffe et al. 2000, [hep-ph/9910333](https://arxiv.org/abs/hep-ph/9910333)
- NASA on Shoemaker-Levy 9, [article](https://science.nasa.gov/science-news/news-articles/the-lasting-impacts-comet-shoemaker-levy-9)
