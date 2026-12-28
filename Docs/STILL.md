# The Earth stops turning

Nothing known could do this. What follows from it is plain physics all the same, and the app works it out on the real map. The physics is in `ImpactCore` (`StillEarth`).

You choose how fast the Earth still turns in the end (0 to 99% of today) and how many years it takes (1 to 200). It slows evenly, as if somebody kept the same brake on all the time.

**On its own** the Earth slows by about 1.8 thousandths of a second in a day's length per century ([Stephenson et al. 2016](https://doi.org/10.1098/rspa.2016.0404)). At that rate it takes 200 million years until a day lasts 25 hours.

## Where the sea goes

The Earth is wider at the equator because it turns, and so is the sea. When it slows, the sea runs towards the poles.

`Rise = (1 + k − h) · (1 − t²) · ½ Ω² R² / g · (share of the poles) + pull of the moved water + a constant`

| Part | Value and source |
|---|---|
| `t` | Speed of the turning as a share of today's. Halving it already does three quarters of the whole |
| `½ Ω² R² / g` | 11,029 m between pole and equator, on a rigid Earth |
| `1 + k − h` = 0.687 | The solid Earth gives way as well, and at once: k = 0.29525, h = 0.6078 (IERS Conventions 2010; k also in [this paper](https://arxiv.org/abs/1604.04184), Table 1) |
| Pull of the moved water | It attracts more water and presses the ground down. In 60 orders of waves on a globe, as in [Farrell & Clark 1976](https://doi.org/10.1111/j.1365-246X.1976.tb01252.x), with the numbers for the Earth from [Farrell 1972](https://hpiers.obspm.fr/combinaison/documentation/articles/Farrel_Deformation_Earth_Surface_Loads.pdf), Table A2 |
| The constant | Chosen so that no water is lost or added |

The water moves to places where it then attracts more. The app goes round this until it stands still, at eight speeds, and reads between them.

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

Nobody has measured a slower Earth, so this can be compared with sums and other people's maps only.

## Left out

- **The rock flows.** Over thousands of years the solid Earth would turn into a ball as well, and the sea would come back most of the way. That is why the app stops at 200 years.
- **Weather.** Days that last for months would be deadly hot and nights deadly cold, and the winds would blow differently. The app does not say anything about temperature here.
- **Earthquakes and volcanoes** from ground that bends by kilometres. We know of no sound way to count them.
- **The way of the water.** The sea is always level at the speed of the moment. With a year or more to move, it is.
- **Ice.** Greenland and Antarctica keep theirs, although part of it would float off.
- **The magnetic field.** It comes from the liquid iron below, which would go on turning for a while.
- **A sudden stop**, with the air and the sea running on at 465 m/s at the equator.
