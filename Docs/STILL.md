# The Earth stops turning

Nothing known could stop the Earth spinning, yet what follows is straightforward physics that the app works out on the real map. The code sits in `ImpactCore`: `StillEarth` for a gradual slowdown, and `SuddenStop` and `Shell` for the first five days after an instant halt.

You choose how fast the Earth still turns in the end (0 to 99% of today) and how many years it takes (1 to 200). It slows evenly, as if somebody kept the same brake on all the time. Or it does so at once: see [below](#all-at-once).

**On its own**, the Earth slows by about 1.8 thousandths of a second in day length per century ([Stephenson et al. 2016](https://doi.org/10.1098/rspa.2016.0404)), at which rate a 25-hour day takes 200 million years.

## Where the sea goes

The Earth is wider at the equator because it turns, and so is the sea. When the spin slows, the sea runs towards the poles.

`Rise = (1 + k − h) · (1 − t²) · ½ Ω² R² / g · (share of the poles) + pull of the moved water + a constant`

| Part | Value and source |
|---|---|
| `t` | Speed of the turning as a share of today's. Halving it already does three quarters of the whole |
| `½ Ω² R² / g` | 11,029 m between pole and equator, on a rigid Earth |
| `1 + k − h` = 0.687 | The solid Earth gives way as well, and at once: k = 0.29525, h = 0.6078 (IERS Conventions 2010; k also in [this paper](https://arxiv.org/abs/1604.04184), Table 1) |
| Pull of the moved water | It attracts more water and presses the ground down. In 60 orders of waves on a globe, as in [Farrell & Clark 1976](https://doi.org/10.1111/j.1365-246X.1976.tb01252.x), with the numbers for the Earth from [Farrell 1972](https://hpiers.obspm.fr/combinaison/documentation/articles/Farrel_Deformation_Earth_Surface_Loads.pdf), Table A2 |
| The constant | Chosen so that no water is lost or added |

As water moves, it attracts even more water there. The app repeats that step until the sea stops moving, at eight speeds, and reads between them.

Land floods only once the sea has a way there. Low land behind mountains stays dry until the lowest pass is under water. The sea stays in one piece: the two polar oceans are still joined by a gap 1.7 km deep when the Earth stands still, so one level holds for both.

**The air** spreads out over the new sea in the same way and none of it is lost. Over the new sea its pressure is the same everywhere. Up on the old sea floor and on the mountains it gets thinner as in the US Standard Atmosphere 1976.

**A day** is counted from noon to noon. Going round the Sun adds one turn a year, so an Earth that stands still against the stars has a day as long as a year, and the Sun rises in the west.

## What it finds

| Place | When the Earth stands still |
|---|---|
| North Pole, equator | Sea level +5.8 km and −3.5 km, seen from the ground |
| London | Under 2.2 km of water. The sea arrives when a day lasts 24.2 hours |
| Moscow | Under 2.7 km, from a day of 24.6 hours |
| Berlin, Rome, New York | Under 2.4 km, 0.7 km and 0.5 km |
| Madrid, Tokyo | Dry, 150 m and 290 m above the sea |
| Singapore | 3.1 km above the sea. The air has 72 kPa, today 101 |
| Quito | 5.7 km above the sea |
| Land | 24.5% of the Earth, today 29.3%. 60 million km² are flooded and 35 million fall dry |
| People who live today where the sea will be | 625 million at a day of 25 hours, 1.15 billion at 30 hours, 1.31 billion in the end |
| People whose air gets thinner than in La Rinconada, the highest town there is | 67 million |

## Checked against

| What | Result |
|---|---|
| A rigid Earth whose water weighs nothing: pole against equator | 11,028 m. Half the square of the speed of the ground over gravity gives 11,029 |
| The pull of the water, added up piece by piece instead of by waves | Within 12 m of about 1,800 |
| Water in the sea today | 1,338 million km³. [NOAA](https://oceanservice.noaa.gov/facts/oceanwater.html): 1,335 |
| Water kept while it slows | To 5 parts in 10,000 |
| Land today | 29.3% (29.2% on the map of Natural Earth) |
| Weight gained at the equator | 0.35%, as in the textbooks |
| [Esri's map of 2010](https://www.esri.com/news/arcuser/0610/nospin.html) | The same belt of land and two polar oceans. Its Earth is rigid, which leaves two separate seas 1.4 km apart in level |

Because no slower Earth has ever been measured, these results can only be checked against other calculations and maps.

## Left out

- **The rock flows.** Over thousands of years the solid Earth would turn into a ball as well, and the sea would come back most of the way. That is why the app stops at 200 years.
- **Weather.** Months-long days would bake and months-long nights would freeze, with completely different winds. The app leaves temperature out here.
- **Earthquakes and volcanoes** from ground that bends by kilometres. We know of no sound way to count them.
- **The way of the water.** The model treats the sea as already settled at each speed, which holds when it has a year or more to move.
- **Ice.** Greenland and Antarctica keep their ice sheets, even though parts would float away.
- **The magnetic field.** It comes from liquid iron inside the Earth that would keep turning for a while.

## All at once

The ground stops from one moment to the next. Whatever is not part of the rock goes on to the east at the speed that the ground had: 465 m/s at the equator, 289 m/s in London, nothing at the poles. That is the end of every house and of almost everybody. The strongest earthquakes move the ground at a little over 1 m/s ([Wald et al. 1999](https://doi.org/10.1193/1.1586058)), and to be stopped at 30 m/s is like a fall from 46 metres. The app counts nobody as alive from there on, which is our own limit.

The model tracks the sea and atmosphere across the whole globe for the first five days:

| Part | How |
|---|---|
| The sea and the air | Two thin layers that move over the real map: the shallow water equations on a rotating ball, for a ground that turns at whatever speed is left |
| The grid | The six sides of a cube blown up to a ball, with 80 × 80 cells each (56 × 56 on phones and tablets). A cell is about 125 km wide |
| From cell to cell | HLLC flux ([Toro 2009](https://doi.org/10.1007/b79761)) with the depth at each edge put together as in [Audusse et al. 2004](https://doi.org/10.1137/S1064827503431090) so a still ocean stays strictly at rest over mountains, stepped with two-stage Heun |
| The start | Both layers begin at rest on today's spinning Earth, bulge included, before the ground halts beneath them |
| The air | At 15 °C all over, thinner with height. A mountain only stops the air below its top |
| Friction of the sea | Manning's n = 0.025, matching the tsunamis ([SEA.md](SEA.md)) |
| Friction of the air | The law of the wall, for land with a roughness of 0.5 m (Stull 1988) and for the sea 0.0024 m, which gives the drag in hurricanes that [Donelan et al. 2004](https://doi.org/10.1029/2004GL019460) measured |
| Wind near the ground | The slow air at the bottom gets thicker with time. Displayed wind is taken at 10 m |
| Dust | Lifted from dry open ground by [Kok et al. 2012](https://arxiv.org/abs/1201.4353), Equation 4.13, mixed evenly into that bottom layer, settling back out, and cut off once water arrives. Their data end at winds ten to twenty times weaker, and wet ground lifts less dust than dry |
| Light in the dust | Scatters as in a cloud ([Bohren 1987](https://doi.org/10.1119/1.15109)) and absorbs 3% of red, 6% of green and 12% of blue light per bounce, which creates the brown, red and black sky |
| Clouds from space | Drawn, but they run round the Earth as far as all of the air does on average |

| What it finds | |
|---|---|
| Energy of the sea's motion | 1.1 × 10²⁶ J, 65 times as much as the asteroid of Chicxulub brought |
| Land under water | 37% after an hour, 67% after three, 83% after six, 94% after twelve. Then it runs off: 76% after two days, 62% after five |
| London | The sea is there within ten minutes, 2.5 km deep after two hours, and stays. Wind of 290 m/s |
| New York, Madrid, Tokyo | 2.0 km, 3.8 km and 0.7 km of water at the worst |
| Lhasa | The sea never gets there, but the wind blows at 400 m/s |
| Dust in London | From the third second on nobody sees further than 200 m. A sixth of the daylight is left after a minute, and it is dark as night after five |
| The air runs on | A quarter of the way round the Earth in twelve hours, half of it in five days, and slower and slower |
| Warmer by friction | The sea by 22 °C and the air by 72 °C, if none of the heat gets away |
| People who live where the water stands two metres deep or more | 8.13 of 8.19 billion |

| Checked against | Result |
|---|---|
| Water and air at rest over the real relief of the Earth | Stay at rest to 0.0003 m/s |
| A ball of water that turns as one | Keeps 99% of its energy of motion or more per day |
| A small wave that runs round the globe, against its exact sum of Legendre functions | 9% off on the far side with 96 cells, 24% with 48 |
| The same stop with finer cells (96 instead of 80) | Land under water within one part in a hundred at every hour, London 2.4 instead of 2.5 km |
| Our own tsunami model, which works in another way on another grid | 75% of the land under water after 4.5 hours in one, 76% in the other. 94% at the worst in both |
| The level at which the sea comes to rest, against the slow way above | Closing in on it: see `Tests/ShellTests.cpp` |
| Water and air kept | To rounding |

**Left out here:** the heat of the friction goes into no wind and no steam, and the water does not feel the air. Waves, spray, rain and rubble are too small for cells of 125 km. The water over a town is that of its whole cell, laid over the real height of the town. The stop itself does nothing to the rock, which would certainly break.
