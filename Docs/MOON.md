# The Moon comes closer

Nothing we know of could move the Moon like this. The app moves it anyway, to a distance and in a time that you choose, and works out what the sea does. The physics is in `ImpactCore`: `NearMoon` (where the Moon is, what it looks like, how hard it pulls) and `Tides` (the sea).

You choose how far away the Moon ends up (20,000 to 384,400 km, from middle to middle), how many days it takes to get there, and your place. The simulation then goes on for nine more days.

## Where it goes

- **It comes nearer by the same share every hour** and then stays on a circle. At every moment it runs round the Earth as fast as a moon at that distance does: `T = 2π √(d³ / GM)`.
- **It starts full**, at noon in Greenwich in the middle of June, on the path that the Sun takes through the sky, 23.44° against the equator. The real path is tilted by 5° against that, which is left out.
- **At 42,336 km it hangs still.** Nearer than that it goes round faster than the Earth turns, and rises in the west.
- **At 18,400 km the Earth would pull it to pieces**, if it were a loose heap: `d = 2.44 R (ρ_Earth / ρ_Moon)^(1/3)`, Roche's limit. The app stops at 20,000 km.

## The pull

Still water that covers the globe would rise, at an angle θ from the point below the Moon, by the sum over n = 2, 3 and 4 of

`R · m · (R / d)^(n+1) · γ_n · P_n(cos θ)`

([Agnew 2007](https://booksite.elsevier.com/brochures/geophysics/PDFs/00056.pdf), equation 4), with the Moon's mass m against that of the Earth. γ allows for the ground, which follows the pull as well: 0.6948 for n = 2 (Agnew), 0.801 for n = 3 (IERS Conventions 2010, section 6.2 and 7.1) and 0.87 for n = 4 (our own guess, it matters by a few per cent at 20,000 km). The Sun pulls in the same way.

The pull grows with the cube of the nearness, and very close by even faster, because the terms with n = 3 and 4 come in. At half the distance it is eight times as strong. The app gives how high it would lift the sea below the Moon: 59 times as high as today at 100,000 km, and about 10,000 times at 20,000 km.

## The sea

It is the water model of [the tsunamis](SEA.md), on a globe of 576 by 288 cells of up to 70 km. The poles of that grid lie in Greenland and in Antarctica, where there is no sea. To the pull come:

- **Friction on the sea floor**, as for the tsunamis.
- **Waves inside the sea.** A tide that runs over a rough floor loses energy to waves between the layers of the water. That is equation 2 of Jayne & St Laurent 2001 (*Geophysical Research Letters* 28, 811), with their numbers and the roughness that the map of the sea floor gives.
- **The pull of the water on itself**, out of the same sums as for [an Earth that stops turning](STILL.md): where the water piles up it attracts more, and it pushes the ground down.
- **Land that floods and falls dry.** A cell is land or sea, whichever fills more of it. Whether your street gets wet is then read from the finer map of heights, 1 to 2 km, with the level of the sea in the cells around it.

## Does it get today's tides right?

With the Moon where it is, the same model has to give the tides that gauges measure. Nothing was adjusted to make it do so. `tide_tests today` compares it with 278 gauges close to the deep sea, out of [TICON](https://doi.org/10.1594/PANGAEA.896587) (CC BY 4.0), for the tide that comes twice a day (M2):

| | Here | Measured |
|---|---|---|
| Share of the tide at those gauges that the model explains | 85% | |
| Height of the tide there | × 0.87, scatter × 1.6 | |
| All 709 gauges, with those in bays and rivers | × 0.67, scatter × 2.3 | |
| Work that the Moon does on the sea | 2.9 TW | 2.4 to 2.5 TW ([Egbert & Ray 2001](https://ntrs.nasa.gov/citations/20020034755)) |
| The Moon moves away | 3.6 cm a year | 3.8 cm |
| The day gets longer | 1.9 ms a century | 2.3 ms |

Tides in funnels such as the Bristol Channel or the Bay of Fundy are far too low here, because cells of 70 km do not show the funnel.

## What comes out

Twelve days, with the Moon there after three of them, on cells of 70 km, as the app does it:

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
| Singapore | dry | 106 m, twice | 185 m, once | 1,000 m, once |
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

- **The Earth and the Moon.** The water that the Moon has piled up is not right below it, and pulls back at it. The app adds up that pull over the whole sea at every step: the part along the Moon's path speeds the Moon up or slows it down, and the part around the Earth's axis brakes the Earth or drives it. Further out than 42,336 km the Earth is braked and the Moon goes away, as today.
- **Nearer than 42,336 km** the Moon runs round faster than the Earth turns. The water holds it back, and it sinks. If its path lay over the equator, the Earth would gain what the Moon loses, and days would get shorter: by about 40 seconds in a year at 20,000 km. But the path is tilted by 23.4°, so that the Moon also swings from north to south and back, and the waves that this makes brake the Earth. At 25,000 km the first of the two wins (about 5 seconds shorter), at 20,000 km the second. There the change differs from one round of the Moon to the next, from about 1 to 24 seconds in a year, so the app gives one figure only.
- **Where it hangs still**, at 42,336 km, no wave runs round the Earth. The water still pulls at the Moon a little, one way or the other, depending on where the continents are. Close to that distance the Moon needs more than twelve days to pass over every place once, and then the app says that it does not know.
- **The heat** of all that friction goes into the sea. The app says how much warmer a year of it would make the water if none of the heat got away. In truth most of it would get away, so that is an upper bound.

## What you see

- **The Moon** has its true size and place in the sky. Its colours and heights are those of the [CGI Moon Kit](https://svs.gsfc.nasa.gov/4720) (NASA's Scientific Visualization Studio, from Lunar Reconnaissance Orbiter). It gets darker away from full moon as measured (Allen 1976, as in Krisciunas & Schaefer 1991, equation 9).
- **Moonlight on the ground.** What the air lets through is after [Janiczek & DeYoung 1987](https://archive.org/details/DTIC_ADA182110). A full moon at 20,000 km is several hundred times as bright as ours, about like a room lit in the evening. The picture is brightened at night as eyes would do it.
- **Eclipses.** A near Moon is far wider than the Sun and hides it often. The shadow on the Earth is that of a ball of the Moon's size at its distance.

## What is left out

- Rivers, narrow bays and dykes.
- Wind, clouds and rain, which would change with such a sea.
- Earthquakes and volcanoes. The ground goes up and down by more than two kilometres at 20,000 km, and something would surely break, but nobody has a tested way to say what.
- What it would take to move the Moon, and what happens to the Moon itself.
