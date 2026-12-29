# Earthquakes

The program breaks a fault, works out how hard the ground shakes everywhere, moves the land and the sea floor, follows the tsunami and counts who the shaking kills. It is for education and exploration. Do not use it for emergency planning.

Nothing here was fitted to the earthquakes it is compared with. The formulas are those of the papers below, with the numbers those papers give.

## What breaks (`Quake`)

| Part | Method |
|---|---|
| Size of the fault | Usual length and width for the magnitude: [Thingbaijam et al. 2017](https://doi.org/10.1785/0120170017), Table 1. Between plates the area is that of [Allen & Hayes 2017](https://doi.org/10.1785/0120160255), and never wider than 196 km |
| Slip | Whatever gives the magnitude with that area ([Hanks & Kanamori 1979](https://doi.org/10.1029/JB084iB05p02348)). The rock's stiffness is 30 GPa in the crust and 40 GPa between plates |
| Shape between plates | [Slab2](https://doi.org/10.5066/F7PV6JNV), the US Geological Survey's map of how deep each plate lies. The part that breaks follows it, down to 50 km, where plates begin to slide without sticking |
| Shape elsewhere | One flat piece. Its slope is the usual one for its kind ([Anderson 1951](https://books.google.com/books/about/The_Dynamics_of_Faulting_and_Dyke_Format.html?id=pnYPAQAAIAAJ)) until you change it |
| Slip from place to place | Falls off smoothly towards the edges. Real earthquakes are patchy, and nobody can tell beforehand where the patches will be |
| Speed of the break | 0.72 of the speed of shear waves, 2.5 km/s ([Geller 1976](https://authors.library.caltech.edu/records/7e14q-dh164)) |
| Energy | That of the waves: [Gutenberg & Richter 1956](https://doi.org/10.4401/ag-5590) |
| Aftershocks | How many to expect of each magnitude: [Reasenberg & Jones 1989](https://doi.org/10.1126/science.243.4895.1173), with their average for California |

### Which way a fault runs

Faults near the edge of two plates mostly run along it and move the way the plates do. So the program looks for the nearest edge within 250 km in the map of [Bird 2003](https://doi.org/10.1029/2001GC000252) (made into a file by [Hugo Ahlenius](https://github.com/fraxen/tectonicplates)) and takes its direction and the way the plates move there. Where one side is pushed up over the other, it slopes down towards the higher land, which is what such faults pile up. The page with the settings says how far away the edge is, and you can change all of it.

Nothing was fitted, so real earthquakes can test it. This is how far the direction is off:

| Earthquake | Off by |
|---|---|
| San Francisco 1906 | 3° |
| Nepal 2015 | 5° |
| Kobe 1995 | 17° |
| Haiti 2010 | 18° |
| Sichuan 2008, 317 km from the edge | 19° |
| ShakeOut, an exercise in southern California | 20° |
| Turkey 2023 | 27° |

Further than 250 km from any edge the direction is a guess, and the page says so. There it starts with a fault that slides sideways, because that kind needs the fewest guesses.

How strong an earthquake can get also depends on the edge. [Bird & Kagan 2004](https://doi.org/10.1785/0120030107) give the magnitude above which earthquakes on each kind become very rare: 7.6 where a continent is torn apart, 8.0 where two slide past each other on land, 8.5 where two continents collide, and 9.6 where one plate dives under another. You can choose a stronger one, and the page tells you that it hardly ever happens.

## How hard the ground shakes

The scale is Modified Mercalli, from 1 to 12, though these formulas stop at 10.

| Part | Method |
|---|---|
| Earthquakes in the crust | [Allen et al. 2012](https://doi.org/10.1007/s10950-012-9278-7), Eqs. 2, 3 and 6, by the distance to the fault. Its data end below magnitude 8. Beyond that it falls again close to the fault, so there we take the strongest of all magnitudes up to this one |
| Earthquakes between plates | Peak acceleration from [Abrahamson et al. 2016](https://doi.org/10.1193/051712EQS188MR), Eqs. 1 to 4, on ground of medium stiffness, turned into intensity with [Worden et al. 2012](https://doi.org/10.1785/0120110156), Eq. 3 |
| When it comes | Speeds of the model [iasp91](https://doi.org/10.1111/j.1365-246X.1991.tb06724.x), along the crust or down to the mantle and along that, whichever is quicker |

Soil, hills and the way the fault breaks are left out. They change the shaking by a step or more from one street to the next, and the range that is given covers that.

## How far the land moves

Each piece of the fault moves the surface as in [Okada 1985](https://doi.org/10.1785/BSSA0750041135), Eqs. 25 to 30, and the pieces are added up. The Earth is taken as flat and equally stiff everywhere for this.

`Tests/QuakeTests.cpp` checks it against the numbers that Okada printed (his Table 2).

## Who dies

The US Geological Survey keeps a curve for every country that says what share of the people died at each intensity in past earthquakes ([Jaiswal & Wald 2010](https://doi.org/10.1193/1.3480331), numbers of [PAGER](https://github.com/usgs/pager) 2.2). We use those with the people who live there today ([PEOPLE.md](PEOPLE.md)). Most of the dead are always in the few places that are shaken harder than their neighbours, so the share is averaged over the scatter of the shaking.

Only shaking is counted. Tsunamis, landslides and fires are not, because how many die in those depends on what people do.

Twenty earthquakes since 1995, with the place, magnitude, depth and direction that the US Geological Survey measured, and today's people:

| Earthquake | Magnitude | Killed | Model | Range |
|---|---|---|---|---|
| Kobe 1995 | 6.9 | 6,434 | 2,400 | 550 to 10,000 |
| Izmit 1999 | 7.6 | 17,118 | 73,000 | 16,000 to 340,000 |
| Taiwan 1999 | 7.7 | 2,297 | 1,600 | 350 to 7,600 |
| Gujarat 2001 | 7.7 | 20,005 | 24,000 | 3,300 to 170,000 |
| Bam 2003 | 6.6 | 31,000 | 16,000 | 1,300 to 190,000 |
| Kashmir 2005 | 7.6 | 76,213 | 310,000 | 30,000 to 3,200,000 |
| Yogyakarta 2006 | 6.3 | 6,234 | 510 | **92 to 2,800** |
| Sichuan 2008 | 7.9 | 87,652 | 89,000 | 12,000 to 670,000 |
| L'Aquila 2009 | 6.3 | 309 | 440 | 63 to 3,200 |
| Haiti 2010 | 7.0 | 316,000 | 130,000 | 11,000 to 1,600,000 |
| Chile 2010 | 8.8 | 402 | 2,200 | **500 to 9,600** |
| Christchurch 2011 | 6.1 | 185 | 4 | **1 to 10** |
| Tohoku 2011 | 9.1 | 1,474 without the tsunami | 2,400 | 550 to 10,000 |
| Nepal 2015 | 7.8 | 8,957 | 26,000 | 2,200 to 300,000 |
| Ecuador 2016 | 7.8 | 663 | 5,300 | **1,200 to 24,000** |
| Kumamoto 2016 | 7.0 | 273 | 2,300 | **540 to 10,000** |
| Kaikoura 2016 | 7.8 | 2 | 1 | 1 to 4 |
| Sulawesi 2018 | 7.5 | 4,340, tsunami included | 2,500 | 450 to 14,000 |
| Turkey and Syria 2023 | 7.8 | 56,697 in two earthquakes | 29,000 | 6,300 to 140,000 |
| Morocco 2023 | 6.8 | 2,946 | 1,800 | 160 to 20,000 |

On average the model is right (0.97 times the real number), but any single one is off by a factor of about 4. Fifteen of the twenty lie within the range that the program prints. In Nepal and at Kaikoura the break ran away from where it began, along the fault to one side, and the program has it run that way too. The deaths are from [NOAA's list of significant earthquakes](https://doi.org/10.7289/V5TD9V7K).

## Tsunamis

The sea floor rises and sinks with the land, piece by piece as the fault breaks, and the water does what it does in [SEA.md](SEA.md). On a computer the grid has 2304 x 1152 cells, 17 km wide. On an iPad they are twice as wide.

Eight earthquakes between plates, against the highest waves that [NOAA](https://doi.org/10.7289/V5PN93H7) lists for deep-sea recorders and open coasts (`Tests/tsunamis.tsv`). The place where each one started, its magnitude and the length that broke are the measured ones. The rest is what the program expects of any earthquake of that magnitude there, so it does not know which parts slipped most.

The simulated height over the measured one, on average, and the number of places:

| Earthquake | Deep sea | Coasts beyond 1,000 km | Coasts within 1,000 km |
|---|---|---|---|
| Chile 1960, 9.5 | | 1.53 (22) | 0.33 (1) |
| Alaska 1964, 9.2 | | 0.72 (20) | 0.18 (1) |
| Indian Ocean 2004, 9.1 | | 0.53 (109) | 0.57 (34) |
| Chile 2010, 8.8 | 0.88 (6) | 0.35 (5) | 0.33 (19) |
| Japan 2011, 9.1 | 1.19 (26) | 0.82 (55) | 0.73 (4) |
| Chile 2014, 8.2 | 1.10 (2) | | 0.76 (7) |
| Chile 2015, 8.3 | 0.92 (4) | | 0.48 (13) |
| Kamchatka 2025, 8.8 | 0.64 (10) | 0.44 (1) | 0.56 (18) |

- **In the deep sea** the waves are right on average, and those of a single earthquake are between a third too low and a fifth too high. That is the best measure of the earthquake itself.
- **On far coasts** half of the 212 places lie within the range that the program prints. Single places are off by a factor of 1.3 to 2.8.
- **On coasts close to the earthquake** the simulated waves are on average half as high as the real ones, and for some earthquakes a third. The grid is too coarse for the bays that raise them, and a real earthquake has patches that slip far more than the average.
- **Islands right above the fault** can rise together with the sea. The program then shows no wave there, although waves come back later from elsewhere. In 2004 that left out seven places on the Andaman and Nicobar Islands and off Sumatra, which are not in the table.

A grid of 3456 columns raises the waves on coasts nearby by a tenth to a fifth, for more than three times the work.

## How often

`quakesPerYear` counts from the catalogue of the [USGS](https://earthquake.usgs.gov/fdsnws/event/1/): 1976 to 2025 for magnitudes up to 8.5, and the five of 9 and more since 1900. In those 50 years there were 7,030 of magnitude 6 or more, 696 of 7 or more, and 40 of 8 or more. Between the steps the number falls evenly on a logarithmic scale. A few numbers change by a percent when the USGS revises old earthquakes.

## What else is left out

- Liquid soil, landslides, fires, dams and power stations.
- Buildings that were made to withstand earthquakes, beyond what the average for the country says about them.
- Slow earthquakes that shake little and still raise a large tsunami.
- One earthquake setting off the next. In 2023 a second one of magnitude 7.5 followed in Turkey nine hours after the first.
