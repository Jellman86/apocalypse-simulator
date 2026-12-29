# Roadmap: other apocalypses

Ideas for later versions, researched in December 2026. The first nine have been built since: [earthquakes](QUAKES.md), [exploding stars](STARS.md), [volcanoes](VOLCANOES.md), [what comes after a nuclear war](WINTER.md), [storms from the Sun](SUN.md), [a passing star](ORBITS.md), [an Earth that stops turning](STILL.md), [a Sun that dims or goes out](OLDSUN.md) (so far by choosing brightness rather than a future date), and [a Moon that comes closer](MOON.md) (so far without breaking up). [The dark years after a large asteroid](DARK.md) and [a comet in pieces](COMET.md) are built as well. None of the remaining entries is in the app yet, and current work is tracked in [PLAN.md](PLAN.md).

"Our sum" marks quick arithmetic that has not been reviewed, and papers read only in part are listed in [What could not be checked](#what-could-not-be-checked).

## In short

We looked at about 30 ways the world could end or be badly hurt, and eleven are worth having. They are in order, judged by how good they are to play with, how honestly they can be worked out, and how much work they take.

1. **A great earthquake and its tsunami.** Nearly done already. The app has the sea, the shaking and the people, and its tests already contain the published formula for a slipping fault, checked against Japan in 2011.
2. **An exploding star.** One scenario covers both gamma-ray bursts and supernovae: slide the star closer to see a flash in the sky followed by years of ozone loss and sunburn within minutes.
3. **A supervolcano.** Ash over half a continent, then a cold summer. It needs a small climate model, and that model is the key to five other events.
4. **What comes after the nuclear war.** Smoke, cold and hunger, which takes little extra work once the climate model exists.
5. **A giant solar storm.** Northern lights over Spain and grid strain: vivid and real, though it kills almost nobody directly.
6. **A passing star throws the Earth out.** The orbits are exact science. The freezing afterwards uses the climate model.
7. **The Earth stops turning.** Impossible, but what follows is plain physics: the sea runs to the poles and London ends up under more than 2 km of water.
8. **The Sun changes.** Brightens with age, dims, or goes out.
9. **The Moon comes closer.** Giant tides first, then tidal break-up.
10. **A lake that breathes out gas.** Small, local and historically real.
11. **A pandemic.** Engaging to explore, though not physics.

**Build first: the earthquake, the exploding star and the supervolcano**, in that order. The earthquake is cheap and best tested, and the exploding star covers two famous disasters in one event. The supervolcano brings the climate model.

**Spectacular but hard: the Moon.** Tides hundreds of metres high on real coasts, then the Moon torn into a ring and falling as rock. The tides can be done well, while the break-up is the hard part.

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
| **Climate by latitude** | Heat in, heat out and heat moved towards the poles, for land and sea separately, day by day over years | 3, 4, 6, 7, 8, and the cold after a large asteroid, which the app leaves out today |
| **Rays, ozone and sunburn** | How much radiation arrives, how much ozone it destroys, how strong the sun is at the ground | 2, 4, 5 |
| **Orbits** | A handful of bodies pulling on each other | 6, 9 |
| **Magnetic latitude** | The published map of the Earth's magnetic field | 5 |

**The climate model** rests on a single equation from [Spiegel, Menou & Scharf 2009](https://arxiv.org/abs/0807.4180), Eq. 1:

`C dT/dt − d/dx [ D (1 − x²) dT/dx ] + I = S (1 − A)`

- `x` is the sine of latitude and `T` is temperature.
- `C` is how much heat the ground or sea holds, and `D` how well heat moves towards the poles.
- `I` is heat lost to space, `S` sunlight and `A` the share of it reflected.

The authors report that it matches the Earth's real temperature by latitude, except around Antarctica, and roughly the seasons. It can fall into a frozen state and stay there.

This model gives a temperature for a latitude, not weather for a town, and the app should say so. For a volcano or a war, larger models have been run, and their results can be used to check this one.

## 1. A great earthquake and its tsunami

**You choose** a place on a fault, the magnitude (7 to 9.5) and how deep it is. A second kind is a landslide into the sea, by volume (1 to 3,000 km³).

**You see** the sea floor jump by metres and the shaking spread out as a ring. Then the wave crosses the real ocean. From your place: how many seconds until the shaking, how strong it is, then how many minutes until the water, how high and how far inland.

**Numbers.** Your place: shaking on the 12-step scale, arrival and height of the wave. World: people in each shaking zone, deaths from shaking, coast flooded. The app does not count people drowned today, so that stays blank until there is a sourced model.

**Physics**
- **Sea floor:** [Okada 1985](https://doi.org/10.1785/bssa0750041135), a formula for how a slipping fault lifts the ground. The app has it in `Tests/EvidenceTests.cpp` and it passes Okada's own check.
- **Where the faults are:** [Slab2](https://doi.org/10.1126/science.aat4723) from the US Geological Survey, a depth map of all active subduction zones.
- **Size of the fault for a magnitude:** [Strasser et al. 2010](https://doi.org/10.1785/gssrl.81.6.941).
- **Deaths from shaking:** [Jaiswal & Wald 2010](https://doi.org/10.1193/1.3480331) give a death rate for each level of shaking and each country, fitted to earthquakes from 1973 to 2007.

**Well known:** the lift, the wave and its arrival. **Disputed:** how large a given fault can go. [McCaffrey 2008](https://doi.org/10.1130/g24402a.1) argues that no subduction zone can be ruled out for magnitude 9.

**Landslides are far less certain.** For La Palma, [Ward & Day 2001](https://doi.org/10.1029/2001gl013110) predicted 20 to 25 m waves in Florida from 500 km³, while [Løvholt et al. 2008](https://doi.org/10.1029/2007jc004603) note much smaller later estimates and doubts that such a collapse happens all at once. They also needed a model in which short waves spread out. The app's sea does not have that, so it would show landslide waves too high far away.

**Check against:** Japan 2011 and Sumatra 2004, both in the tests now. Deep-sea heights for 2011 come out at 1.04 times those measured. For landslides, the Storegga slide off Norway: [about 3,000 km³, with 10 to 20 m on the Norwegian coast, over 12 m in Shetland and 3 to 6 m in Scotland](https://spiral.imperial.ac.uk/entities/publication/8dffbc98-f1cb-4883-b61d-abe0ee6c52fe).

**Reuse:** sea, relief, shaking scale, people, arrival times. **New:** move the fault formula into the core, add the fault map, and add a shaking rule for a long fault. The rule in use now measures from a point, which is wrong for a break 500 km long.

**The look** comes straight from modelled ground uplift and waves.

**Work: small** for earthquakes, medium for landslides.

**How likely:** [one to three magnitude 9 earthquakes per century](https://doi.org/10.1130/g24402a.1).

## 2. An exploding star

One event with a choice of star, because they all do the same thing: rays hit the top of the air, and the ozone layer suffers.

**You choose** the source type, distance, and date and hour (which decide which hemisphere faces it).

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
- **Your place, our sum:** noon in Madrid in June jumps from UV index 10 to 19 at 38% loss, and 28 at 55% loss.
- **Supernova at 10 parsecs:** about 40 times as bright as the full Moon, from the [average brightness of the commonest kind](https://arxiv.org/abs/1403.5755). As a test, the same sum for Betelgeuse at 200 parsecs gives a tenth of the full Moon. [Published forecasts](https://www.astronomy.com/science/when-betelgeuse-goes-supernova-what-will-it-look-like-from-earth/) say about a ninth.
- **Deaths:** blank. Nobody has a sound way to turn lost ozone into deaths.

**Physics**
- **Energy arriving:** emitted energy divided by `4 π d²`.
- **Ozone lost:** grows with the energy per square metre to the power of about 0.3 ([Brunton et al. 2023](https://arxiv.org/abs/2210.11622), from the runs of Thomas et al.). It hardly matters whether the energy comes in a second or in months ([Ejzak et al. 2007](https://arxiv.org/abs/astro-ph/0604556)).
- **Flash at the ground:** [0.2% to 4% arrives as ultraviolet light](https://arxiv.org/abs/astro-ph/0308311).
- **Sunburn:** `UV index = 12.5 × cos(sun's angle)^2.42 × (ozone/300)^−1.23`, from [Madronich 2007](https://doi.org/10.1111/j.1751-1097.2007.00200.x), as printed in [Vasi & Stefu 2022](https://doi.org/10.2478/awutp-2022-0008). It was fitted to normal ozone, so large losses go beyond its data.
- **X-ray supernovae:** lethal out to `14 parsecs × (energy / 10⁴⁹ erg)^½` ([Brunton et al.](https://arxiv.org/abs/2210.11622), Eq. 4).

**Disputed, and the app should show it**
- The deadly distance for a supernova was put at [8 parsecs](https://arxiv.org/abs/astro-ph/0211361) in 2003 and at [20](https://arxiv.org/abs/2301.05757) in 2023. A chemistry and climate model of 2024 found the opposite: [the air protects us well, and the ozone loss is about what our own chemicals did](https://doi.org/10.1038/s43247-024-01490-9). Show a low and a high value.
- [Piran & Jimenez 2014](https://arxiv.org/abs/1409.2506) quote a loss of 68% for a burst ten times weaker than the one above. That does not fit the averages printed by Thomas et al. Use the original.

**Check against:** the Thomas et al. runs above, plus the real October 2022 burst that [measurably disturbed the upper atmosphere](https://arxiv.org/abs/2210.15284).

**Reuse:** globe, day/night lighting, stars, map layers and local pages. **New:** the small ozone module and a latitude-by-month loss table from Thomas et al.

**The look:** the star's place and brightness, the lit half and the ozone map come from the model. The colour of the flash needs its own source.

**Work: medium.** The sums are quick, while the real work is in the tables and the view of the sky.

**How likely:** supernovae within a distance `D` occur at roughly [2 per million years × (D / 100 parsecs)³](https://arxiv.org/abs/1102.2830), or once every 60 million years within 20 parsecs. For gamma-ray bursts, [a 50% chance of one lethal event over the past 500 million years](https://arxiv.org/abs/1409.2506).

## 3. A supervolcano

**You choose** a volcano (Yellowstone, Toba, Taupo, Campi Flegrei or anywhere), magma volume (1 to 5,000 km³), duration (hours to a month), sulphur load (1 to 1,000 million tonnes) and season.

**You see** a column rise and spread into an umbrella wider than a country. Ash falls over days. Then a thin veil goes round the world in weeks and the globe cools for years. From your place: the hour the sky goes dark, the depth of ash, whether roofs hold, then next summer's temperature.

**Numbers**
- **Yellowstone, 330 km³ of magma:** [decimetres to metres of ash in the northern Rockies, centimetres to decimetres in the northern Midwest, millimetres to centimetres on the coasts](https://doi.org/10.1002/2014gc005469). The cloud pushes ash more than 1,500 km even against the wind.
- **World:** cooling, sunlight loss, people under more than 10 cm of ash, and roof collapses.

**Physics**
- **Height of the column:** `H = 0.345 × (kg per second)^0.226` km, fitted to 130 eruptions ([Aubry et al. 2023](https://nora.nerc.ac.uk/536196/)).
- **Ash:** grains carried by the wind while they fall and spread, as in [Bonadonna et al. 2005](https://doi.org/10.1029/2003jb002896), plus umbrella-cloud spreading for giant eruptions ([Costa et al. 2013](https://doi.org/10.1002/grl.50942), [Mastin et al. 2014](https://doi.org/10.1002/2014gc005469)).
- **Veil:** [Easy Volcanic Aerosol](https://doi.org/10.5194/gmd-9-4049-2016) or its height-aware [successor](https://doi.org/10.1029/2019jd031303).
- **Cooling:** the climate model above.

**Disputed: how cold it gets.** Cooling hinges on unmeasured haze droplet sizes in giant eruptions:

| Study | Toba, 74,000 years ago |
|---|---|
| [Timmreck et al. 2010](https://doi.org/10.1029/2010gl045464) | 3.5 °C colder worldwide, up to 12 °C in some places, for 9 to 10 years |
| [McGraw et al. 2024](https://doi.org/10.1175/jcli-d-23-0116.1) | Unlikely to exceed 1.5 °C, however large the eruption |

So droplet size should be a slider, or the result a range.

**Check against:** Pinatubo 1991, with [about 20 million tonnes of sulphur dioxide](https://science.nasa.gov/earth/earth-observatory/volcanos-and-climate-change/) and [roughly 0.5 °C of cooling](https://pubs.usgs.gov/pinatubo/self/). For ash, the published Yellowstone maps.

**Reuse:** roof-collapse deaths (already based on volcanic ash), cloud solver for the column, population grid, and NOAA monthly winds from the same archive as `Art/damp.py`. **New:** falling ash, aerosol veil and climate model.

**Leave blank at first:** glowing avalanches near the volcano. They kill most people close by, and the app should say they are missing.

**The look:** ash cover, umbrella cloud and dimmed Sun come from the model, though the column needs steady heat rather than a bomb's single hot ball.

**Work: medium to large.** Each piece is well understood, but there are three of them.

**How likely:** somewhere in the world, [once in about 17,000 years, with a range of 5,200 to 48,000](https://doi.org/10.1016/j.epsl.2017.11.015). Yellowstone: [1 in 730,000 per year](https://www.usgs.gov/observatories/yvo/news/so-when-will-next-eruption-yellowstone-happen), and perhaps never again.

## 4. What comes after the nuclear war

This is a button on the results of a war: **"What comes after"**. It is not a separate event.

**You choose** how much of each city burns, what share of smoke climbs high, and the month.

**You see** smoke rise from the burnt cities, join into a belt and close over the hemisphere. Temperature falls on the map month by month. Your place gets its summer temperature and sunlight for the next ten years.

**Numbers**, from [Xia et al. 2022](https://doi.org/10.1038/s43016-022-00573-0):

| Smoke high up | Cooling over farmland | Sunlight lost there | Deaths, mostly hunger |
|---|---|---|---|
| 5 million tonnes | 1.5 °C | 10 W/m² | |
| 150 million tonnes | 14.8 °C | 130 W/m² | More than 5 billion |

Xia et al. put a war between India and Pakistan at more than 2 billion dead. A later sunburn problem follows: [75% of the ozone lost worldwide at the worst](https://doi.org/10.1029/2021jd035079).

**Physics.** The app can work out the smoke from its own bombs and its own map of people. [Toon et al. 2019](https://doi.org/10.1126/sciadv.aay5478) take 13 km² burnt for 15 kt, in step with the yield, 11,000 kg of things that burn per person, and 2% of what burns turning into soot. As a test: 100 bombs of 15 kt on cities with 20,000 people per km² give 5.7 million tonnes. The well-known figure for that war is 5.

**Disputed, more than anything else here**
- [Reisner et al. 2018](https://doi.org/10.1002/2017jd027331) at Los Alamos found no nuclear winter for India–Pakistan, to which [Robock et al.](https://doi.org/10.1029/2019jd030777) replied that they had burnt a suburb with a golf course.
- [Wagman et al. 2020](https://doi.org/10.1029/2020jd033056), at Livermore, found that it depends on the fuel. With 1 g/cm² nothing happens to the climate. With 16 g/cm² it cools, for about 4 years and not 8 to 15.
- [Tarshish & Romps 2022](https://doi.org/10.1029/2022jd036667) found smoke only climbs high enough in damp air.
- In 2025 the [US National Academies](https://www.nationalacademies.org/news/potential-environmental-effects-of-nuclear-war-new-report) highlighted large uncertainties at every step.

So the answer must be a range that includes "almost nothing". For large wars, two climate models agree on [frost in summer over much of the north](https://doi.org/10.1029/2019jd030509), once 150 million tonnes are up there.

**Reuse:** wars, burnt areas, people. **New:** smoke from people, and the climate model. Hunger should be shown as the published figure, not calculated.

**The look:** veil opacity and spread follow the model.

**Work: small** once the climate model exists.

**How likely:** no sound estimate exists, so show none.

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

Our sum from the [American grid standard](https://www.nerc.com/pa/Stand/Project201303GeomagneticDisturbanceMitigation/Benchmark_GMD_Event_Dec5_redline.pdf): 8 volts per km scaled from 1 at 60° down to 0.1 at 40° over standard ground (real rock changes it severalfold).

**Physics**
- **Magnetic latitude:** the free [international reference field](https://www.ncei.noaa.gov/products/international-geomagnetic-reference-field).
- **How far the lights reach:** [Blake et al. 2021](https://doi.org/10.1029/2020ja028284), whose simulated Carrington storm reaches 35.5° magnetic latitude.
- **Particles and ozone:** [Sukhodolov et al. 2017](https://doi.org/10.1038/srep45257) for the storm of the year 774. It upset the polar stratosphere for at least a year, but it was no catastrophe.

**Known and disputed**
- **1859:** [866 to 964](https://pubs.usgs.gov/publication/70257808) on the usual scale, against [589 in 1989](https://arxiv.org/abs/2205.09265).
- **The storm of 774:** [at least 5 times](https://doi.org/10.1038/ncomms9611) or [40 to 50 times](https://doi.org/10.1038/srep45257) stronger than any measured storm, depending on the study.
- **How large the Sun can go:** flares of 10³⁴ erg on Sun-like stars appear [once a century](https://doi.org/10.1126/science.adl5441) in one survey and [once in 6,000 years](https://arxiv.org/abs/2205.09265) in another.
- **Weak shield:** claims that the excursion 42,000 years ago [altered climate and life](https://doi.org/10.1126/science.abb8677) have been [strongly contested](https://doi.org/10.1126/science.abh1878).

**Leave blank:** who loses power and who dies, since real grid layouts are private. One study priced a blackout across [two thirds of the USA at $41.5 billion a day](https://www.jbs.cam.ac.uk/insight/2017/severe-space-weather), which can be quoted rather than calculated.

**Check against:** March 1989 and 1859 aurora sightings down to about 25° magnetic latitude.

**Reuse:** globe, layers and local pages. **New:** magnetic latitude and aurora rendering.

**The look:** where the lights are and how strong they are come from the model. The curtains and rays would be drawn, and must be labelled as such.

**Work: small to medium.**

**How likely:** for a Carrington storm in the next ten years, [0.5 to 1.9%](https://doi.org/10.1038/s41598-019-38918-8) or [about 12%](https://doi.org/10.1029/2011sw000734).

## 6. A passing star

A star pulls the Earth out of its orbit. A rogue planet or a black hole is the same sum with a dark visitor.

**You choose** visitor mass (0.01 to 10 times the Sun, bright or dark), speed (5 to 100 km/s), closest distance (0.2 to 100 times the Earth–Sun distance) and direction.

**You see** a new star. At 30 km/s, a star like the Sun is as bright as Jupiter ten thousand years before, close to a full Moon 160 years before, and a second Sun in the last years. The planets start to swerve, and then the Earth's path bends. The Earth ends up nearer, further, on a long oval, following the other star, or alone. After that the clock runs on and the Earth freezes or bakes.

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
- **Freezing:** the climate model plus sea-ice growth. [Abbot & Switzer 2011](https://arxiv.org/abs/1102.1108) found that a lone planet keeps liquid water under ice only if it has about 3.5 times the Earth's mass, so ours would freeze solid over up to a million years.

**Check against:** [Raymond et al. 2024](https://arxiv.org/abs/2311.12171) (12,000 flybys within 100 au, where all eight planets keep near-present orbits in 92% of runs).

**Reuse:** stars, globe, local pages and time charts. **New:** orbits, solar-system view, and frost and ice on the globe.

**The look:** paths, star brightness, sunlight and ice cover all come from the model.

**Work: medium** after the climate model. The new view of the solar system is most of it.

**How likely:** a pass within 100 au has [about a 1% chance per billion years](https://arxiv.org/abs/2311.12171), and the Earth is ejected in 6 of 10,000 of those cases, or 1 in 170,000 per billion years overall.

## 7. The Earth stops turning

**You choose** a slow stop (day length growing from 24 hours to a year) or a sudden stop.

**You see, slow stop:** the turning Earth bulges at the middle, and the sea bulges with it. As it slows, the sea drains to the poles. The coast moves on the real map until there are two polar oceans and one belt of land around the equator. In the end a day lasts a year.

**You see, sudden stop:** the ground stops and the air does not. It moves east at 465 m/s at the equator, 354 in Madrid and 290 in London. The sea follows.

**Numbers for the slow stop.** Our sum on the app's relief map with constant water volume:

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

**Physics.** The sea sits level in combined gravity and spin. Removing `½ Ω² R² cos²(latitude)` shifts equilibrium sea level by 11 km from pole to equator, and the rest is counting water. The sudden stop is an ordinary start for the sea model, with a current of `Ω R cos(latitude)`.

**Well known:** the final sea, for as long as the rock keeps its shape. **Left out:** the rock gives way too. At once it springs back a little, which leaves about 70% of the changes above (Love numbers of the Earth, `1 + k₂ − h₂` ≈ 0.69). The app should count this. Over thousands of years it would lose the rest of its bulge, and then the sea would come back. **Impossible:** something would have to take away 2 × 10²⁹ joules, enough to boil away all the sea about 60 times. The app should say that this part is magic.

**Check against:** [Esri's 2010 map](https://www.esri.com/news/arcuser/0610/nospin.html) of two polar oceans and one equatorial belt.

**Reuse:** relief, sea and people, so it can count who ends up under water. **New:** very little for the slow stop. The sudden one needs a wind model that goes round the globe, because the present one works in rings around one point.

**The look** is all from the model, and it is one of the best pictures in this list.

**Work: small** for the slow stop, medium for the sudden one.

## 8. The Sun changes

**You choose** a date up to 7.6 billion years ahead, or set sunlight (0 to 150%) and carbon dioxide directly. At 0% the Sun goes out.

**You see** the ice go, the sea steam, the land turn brown, and at last a red Sun filling the sky. Turned the other way, ice creeps from the poles. Past a certain point it closes over the equator by itself: snowball Earth.

**Numbers**

| When | What | Source |
|---|---|---|
| Every 110 million years | The Sun gets 1% brighter | [Schröder & Smith 2008](https://arxiv.org/abs/0801.4031) |
| 1.08 ± 0.14 billion years | Oxygen falls below 1% of today's | [Ozaki & Reinhard 2021](https://arxiv.org/abs/2103.02694) |
| Not before 1 billion years, at 10% more sunlight | The sea can boil away | [Leconte et al. 2013](https://arxiv.org/abs/1312.3337) |
| 7.6 billion years | The Sun is 256 times as wide and swallows the Earth | Schröder & Smith |

**Disputed:** the runaway-boiling threshold, which an [older cloud-free model](https://doi.org/10.1016/0019-1035(88)90116-9) placed at 40% brighter. On the cold side, global sea ice did reach all latitudes [twice, once for 58 million years](https://doi.org/10.1126/sciadv.1600983), and needed roughly a hundred times today's carbon dioxide to thaw.

**Check against:** today's latitude temperatures and the published milestones above.

**Reuse:** globe and local pages. **New:** the climate model brought in by volcanoes.

**The look:** ice, heat, and the Sun's size and colour come from the model. Plants and deserts would be drawn.

**Work: small** once the climate model exists. Near boiling, the simple heat equation breaks down in hot, wet air, so the app should follow published limits there.

**How likely:** certain.

## 9. The Moon comes closer

The spectacular one.

**You choose** lunar distance (384,000 km down to 10,000 km) via slider or slow spiral.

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
- **Breaking up:** inside roughly 2.9 Earth radii a loose body shreds apart, though a rigid body survives closer.
- **Rain of rock:** our falling-debris sky-heating model. By our sum, just 0.15% of the Moon's mass falling in delivers enough heat to boil the oceans.

**Well known:** tides and orbits. **Hard:** the break-up. Moon-formation research shows [100,000 to a million SPH particles can still get major features wrong](https://arxiv.org/abs/2210.01814) and that it takes 10 million or more. That cannot run live and needs precomputed clips or a simplified rule with a clear note.

**Check against:** real present-day tide gauges worldwide.

**Reuse:** sea, falling debris, orbits from event 6. **New:** the pull of the tide, gravity between pieces of rock, a ring.

**The look:** ocean, Moon and ring all come from the model.

**Work: large.** Tides alone are medium and work well on their own.

**How likely:** impossible without removing roughly 8 × 10²⁹ joules of orbital energy.

## 10. A lake that breathes out gas

In 1986 Lake Nyos in Cameroon let out about [1 km³ of carbon dioxide](https://pubs.usgs.gov/of/1987/0097/report.pdf). It ran down the valleys at night and killed about 1,700 people.

**You choose** the lake (Nyos, Monoun, Kivu, or anywhere as a what-if), gas volume (0.01 to 300 km³) and wind.

**You see** a layer of heavy gas pour down real valleys like water. From your place: how deep it is, how strong, and whether you wake up.

**Numbers.** Nyos blanketed about 29 km². Lake Kivu is the major hazard, with [300 km³ of carbon dioxide, 60 km³ of methane and two million residents on its shore](https://doi.org/10.1029/2004gc000892), and that study warned it could approach saturation this century.

**Physics:** the same kind of equations as the app's sea, for a thin layer of heavy gas that mixes with air: [TWODEE-2](https://doi.org/10.1016/j.cageo.2007.12.017). A newer version was [tested on Nyos against the share of people killed in each village](https://nhess.copernicus.org/articles/17/861/2017/). Lethal doses of carbon dioxide come from the [UK's safety regulator](https://www.hse.gov.uk/carboncapture/major-hazard.htm).

**Well known:** what happened and how the gas flows. **Disputed:** what sets it off, and the volume.

**Reuse:** water solver, people, deaths. **New:** mixing with air, and land heights finer than the app's 18 km cells. The [Copernicus map](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) at 30 or 90 m is free.

**The look:** the gas is invisible. Colouring it by strength is honest if the app says so.

**Work: medium.** **How likely:** happened twice in two years across two of the three known lakes.

## 11. A pandemic

**You choose** where it starts, how easily it spreads, how long people carry it unnoticed, how many die, and when flights stop.

**You see** the map light up city by city. From your place: the week it arrives, the week it peaks, how many are ill.

**Physics:** none, but well-tested sums. People move between being well, infected and recovered in each place. Travel on the ground can be worked out [from the map of people alone](https://arxiv.org/abs/1111.0586). Air travel sets the pace between continents: [Brockmann & Helbing 2013](https://doi.org/10.1126/science.1245200) predicted arrival times from flights. [Balcan et al. 2009](https://doi.org/10.1073/pnas.0906910106) joined the two.

**Check against:** arrival times of the flu of 2009 and of SARS in 2003. For size, [1918: 500 million infected and at least 50 million dead](https://archive.cdc.gov/www_cdc_gov/flu/pandemic-resources/1918-pandemic-h1n1.html).

**Weak spots:** how people behave decides the result, and no formula gives that. Good flight data costs money. The free set of [OpenFlights](https://openflights.org/data.php) is from 2014, and by its own words "of historical value only".

**Reuse:** people and map. **New:** the rest. **The look:** colours on a map and nothing else.

**Work: medium.** Ranked last because it leaves physics behind, and not yet decided on.

## Small additions to what exists

- **A broken comet**, [built since](COMET.md). Shoemaker-Levy 9 struck Jupiter in 1994 as [21 pieces over a week](https://science.nasa.gov/science-news/news-articles/the-lasting-impacts-comet-shoemaker-levy-9). The app can already add up many bombs. Doing the same for asteroids gives a string of impacts around the turning Earth.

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
- **Clock.** Today the clock runs over one day, and it needs to reach from seconds to billions of years, with words such as "three winters later".
- **Map colours.** Show only what the event has. New ones: ozone and sunburn, sunlight, temperature that can also fall, ash, new coastline, northern lights.
- **Results.** They speak of the first day. Later deaths need their own line, and most of the time that line must be blank and say why.
- **A view of the sky** from your place, plus a solar-system view.
- **In the code,** the three kinds are fixed in `EKind`, and much of the code asks "is it nuclear?". Before the fourth event, each kind should describe itself: its settings, its colours, its clock and its story.

## What could not be checked

- **Read only as an abstract or a search extract**, because the publisher refused automated reading. The numbers quoted here appear there: Mastin 2014, Timmreck 2010, McGraw 2024, Coupe 2019, Reisner 2018, Wagman 2020, Tarshish 2022, Bardeen 2021, Blake 2021, Sukhodolov 2017, Christoudias 2024, Mekhaldi 2015, Moriña 2019, Jaiswal 2010, McCaffrey 2008, Slab2, Rougier 2018, Riley 2012, Oughton 2017, Brockmann 2013, Hill 2014 (Storegga), the National Academies report of 2025, and the USGS and NASA pages on Yellowstone and Pinatubo.
- **Xia 2022:** table values come from the authors' preprint, and death tolls from the published abstract.
- **Known only by their listing or through others:** Strasser 2010, Costa 2013, Ward & Day 2001 (via Løvholt) and Madronich 2007 (via Vasi & Stefu). Read these directly before writing code.
- **The grid standard** is the draft of December 2014, because the link to the final version was dead. Check the table against the current one.
- **Not looked up:** haze-to-sunlight conversion, skin-burning UV fraction during a gamma-ray flash, aircraft radiation dose in a 774-class storm, and the OpenFlights licence.
- **Marked "our sum"** flags quick slider-range arithmetic that has not been reviewed.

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
