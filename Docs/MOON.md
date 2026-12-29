# The Moon comes closer

Nothing we know of could move the Moon like this. The app moves it anyway, to a distance and in a time that you choose, and works out what the sea does. The physics is in `ImpactCore`: `NearMoon` (where the Moon is, what it looks like, how hard it pulls) and `Tides` (the sea).

You choose the Moon's final distance (20,000 to 384,400 km, centre to centre), how many days the approach takes, and your location. The simulation then runs for nine more days.

## Where it goes

- **It comes nearer by the same share every hour** and then stays on a circle. At every moment it runs round the Earth as fast as a moon at that distance does: `T = 2π √(d³ / GM)`.
- **It starts full**, at noon in Greenwich in the middle of June, on the path that the Sun takes through the sky, 23.44° against the equator. The real path is tilted by 5° against that, which is left out.
- **At 42,336 km it hangs still.** Any closer and it orbits faster than the Earth turns, so it rises in the west.
- **At 18,400 km the Earth would pull it to pieces** if it were a loose heap (Roche's limit, `d = 2.44 R (ρ_Earth / ρ_Moon)^(1/3)`). The app stops at 20,000 km.

## The pull

Still water that covers the globe would rise, at an angle θ from the point below the Moon, by the sum over n = 2, 3 and 4 of

`R · m · (R / d)^(n+1) · γ_n · P_n(cos θ)`

([Agnew 2007](https://booksite.elsevier.com/brochures/geophysics/PDFs/00056.pdf), equation 4), where m is the Moon's mass relative to the Earth's. The factor γ accounts for the solid ground flexing with the tide: 0.6948 for n = 2 (Agnew), 0.801 for n = 3 (IERS Conventions 2010, section 6.2 and 7.1), and 0.87 for n = 4 (our own guess, which shifts results by a few per cent at 20,000 km). The Sun pulls in the same way.

Tidal pull grows with the cube of closeness, and faster still at very close range once n = 3 and 4 kick in. At half the distance the pull is eight times as strong. The app gives how high it would lift the sea below the Moon: 59 times as high as today at 100,000 km and about 10,000 times at 20,000 km.

## The sea

This uses the water model from [the tsunamis](SEA.md), on a globe of 576 by 288 cells of up to 70 km. The poles of that grid lie in Greenland and Antarctica, where there is no sea. Alongside the Moon's pull, the model adds:

- **Friction on the sea floor**, matching the tsunami model.
- **Waves inside the sea.** A tide that runs over a rough floor loses energy to waves between the layers of the water. That is equation 2 of Jayne & St Laurent 2001 (*Geophysical Research Letters* 28, 811), with their numbers and the roughness that the map of the sea floor gives.
- **The pull of the water on itself**, using the same sums as for [an Earth that stops turning](STILL.md): where the water piles up it attracts more, and it pushes the ground down.
- **Land that floods and falls dry.** A cell is land or sea, whichever fills more of it. Whether your street gets wet is then read from the finer map of heights, 1 to 2 km, with the level of the sea in the cells around it.

## Does it get today's tides right?

At the Moon's current distance, the same untuned model must match real tide gauges. `tide_tests today` checks the twice-daily lunar tide (M2) against 278 gauges close to the deep sea from [TICON](https://doi.org/10.1594/PANGAEA.896587) (CC BY 4.0):

| | Here | Measured |
|---|---|---|
| Share of the tide at those gauges that the model explains | 85% | |
| Height of the tide there | × 0.87, scatter × 1.6 | |
| All 709 gauges, with those in bays and rivers | × 0.67, scatter × 2.3 | |
| Work that the Moon does on the sea | 2.9 TW | 2.4 to 2.5 TW ([Egbert & Ray 2001](https://ntrs.nasa.gov/citations/20020034755)) |
| The Moon moves away | 3.6 cm a year | 3.8 cm |
| The day gets longer | 1.9 ms a century | 2.3 ms |

Funnel-shaped inlets like the Bristol Channel or Bay of Fundy come out far too low because 70 km cells cannot resolve them.

## What comes out

Twelve days, with the Moon in place after three days, on 70 km cells as the app runs:

| | 100,000 km | 60,000 km | 42,336 km | 20,000 km |
|---|---|---|---|---|
| Width in the sky (0.52° today) | 2.1° | 3.7° | 5.5° | 14.7° |
| Once round | 87 hours | 40 hours | 23.9 hours | 7.8 hours |
| Comes past every | 33 hours | 59 hours | never: it hangs still | 11.5 hours, rising in the west |
| Pull on a sea that had time to follow | +15 / −7 m | +74 / −33 m | +223 / −93 m | +2,630 / −903 m |
| The rock goes up and down by | 19 m | 88 m | 254 m | 2.6 km |
| Land flooded at some time | 3.1% | 7.8% | 15% | 75% |
| People where the water gets more than 2 m deep | 1.2 billion | 2.7 billion | 3.0 billion | 7.0 billion |
| Work of the Moon on the sea | 9.5 PW | 61 PW | 150 PW | 21,000 PW |
| Length of a day, after a year | +0.08 s | +0.7 s | +0.8 s | about +10 s |
| The Moon, after a year | 78 m further away | 440 m further away | 105 m nearer | 16 km nearer |

The highest water in some cities, and how often it came in those twelve days:

| | 100,000 km | 60,000 km | 42,336 km | 20,000 km |
|---|---|---|---|---|
| London | dry | 40 m, 5 times | 50 m, 4 times | 574 m, once |
| New York | 28 m, 12 times | 76 m, 7 times | 73 m, twice | 706 m, twice |
| Tokyo | 1 m at most | 135 m, 9 times | 247 m, 8 times | 995 m, 3 times |
| Singapore | dry | 108 m, twice | 190 m, once | 1,017 m, once |
| Sydney | dry | 33 m, 6 times | 140 m, 12 times | 1,109 m, 27 times |
| Mumbai | 21 m, 8 times | 199 m, 4 times | 30 m, 8 times | 1,535 m, twice |
| Rio de Janeiro | dry | dry | 196 m, 10 times | 806 m, twice |

Madrid, Moscow, Berlin and Cairo stay dry down to 42,336 km.

**A finer grid hardly changes the whole, but it does change single cities.** For a Moon at 60,000 km:

| Cells | Land flooded | People where the water gets more than 2 m deep |
|---|---|---|
| 140 km | 7.5% | 2.69 billion |
| 70 km (the app) | 7.8% | 2.72 billion |
| 35 km | 8.0% | 2.79 billion |

London gets 40 m of water in the app and 33 m at 35 km, Mumbai 199 and 223 m. New York and Tokyo change by a few metres. So take the figure for one city as a rough guide, and the map as a whole as better than that.

## Days, months and heat

- **The Earth and the Moon.** The water that the Moon has piled up is not right below it, and pulls back on the Moon. The app adds up that pull over the whole sea at every step: the part along the Moon's path speeds the Moon up or slows it down, and the part around the Earth's axis brakes the Earth or drives it. Further out than 42,336 km the Earth is braked and the Moon moves away, as today.
- **Nearer than 42,336 km**, the Moon orbits faster than the Earth turns, so tidal drag pulls it backwards and makes its orbit sink. If its orbit sat over the equator, the Earth would gain that spin and days would shorten by about 40 seconds per year at 20,000 km. Because the orbit tilts 23.4°, the Moon also swings north and south, and those north-south waves still brake the Earth: at 25,000 km the first effect wins (days shorten by about 5 seconds), while at 20,000 km braking wins. There the rate swings from about 1 to 24 seconds per year from one orbit to the next, so the app reports a single figure.
- **Where it hangs still**, at 42,336 km, no wave runs round the Earth. The water still pulls at the Moon a little, one way or the other, depending on where the continents are. Close to that distance the Moon needs more than twelve days to pass over every place once, and then the app says that it does not know.
- **The heat** of all that friction goes into the sea. The app says how much warmer a year of it would make the water if none of the heat got away. In truth most of it would get away, so that is an upper bound.

## What you see

- **The Moon** has its true size and place in the sky. Its colours and heights are those of the [CGI Moon Kit](https://svs.gsfc.nasa.gov/4720) (NASA's Scientific Visualization Studio, from Lunar Reconnaissance Orbiter). It gets darker away from full moon as measured (Allen 1976, as in Krisciunas & Schaefer 1991, equation 9).
- **Moonlight on the ground.** What the air lets through is after [Janiczek & DeYoung 1987](https://archive.org/details/DTIC_ADA182110). At 20,000 km a full moon shines several hundred times brighter than today, roughly like a lit room at night, and the scene brightens at night the way human eyes adapt.
- **Eclipses.** A close Moon looks far wider than the Sun and eclipses it often. Its shadow on the Earth is that of a sphere of the Moon's size at its distance.

## What is left out

- Rivers, narrow bays and dykes.
- Changes in wind, clouds and rain caused by giant tides.
- Earthquakes and volcanoes. Solid ground moves up and down by over two kilometres at 20,000 km and something would surely break, though no tested model can say what.
- What could move the Moon in the first place, and tidal effects on the Moon itself.
