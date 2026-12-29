# The sky over your place

What you see *From your place* depends on the hour and the clouds, so you can set both, before you start and while you watch. They change the view and none of the numbers. The code is in `Source/Impactor/ImpactSky.cpp`, and that for the debris of a giant impact in `ImpactFalling.cpp` and `Source/ImpactCore/Private/Reentry.cpp`.

## The time of day

The clock goes by the Sun, which is highest at 12:00. For events that take less than three days, the hours pass as you watch.

A real event starts at the hour at which it happened, and on that day of the year:

| Event | Time in Greenwich | From |
|---|---|---|
| Chelyabinsk | 15 February 2013, 03:20 | [CNEOS](https://cneos.jpl.nasa.gov/fireballs/) |
| Tunguska | 30 June 1908, 00:14 | [Wikipedia](https://en.wikipedia.org/wiki/Tunguska_event) |
| Hiroshima | 5 August 1945, 23:15 (08:15 there, on the 6th) | [Wikipedia](https://en.wikipedia.org/wiki/Atomic_bombings_of_Hiroshima_and_Nagasaki) |
| Nagasaki | 9 August 1945, 02:02 (11:02 there) | [City of Nagasaki](https://nagasakipeace.jp/en/search/record/photo/part_2_01.html) |
| Castle Bravo | 28 February 1954, 18:45 | [Nuclear Weapon Archive](https://nuclearweaponarchive.org/Usa/Tests/Castle.html) |
| Tsar Bomba | 30 October 1961, 08:32 | [Nuclear Weapon Archive](https://nuclearweaponarchive.org/Russia/TsarBomba.html) |
| The ten earthquakes | to the minute | [USGS catalogue](https://earthquake.usgs.gov/fdsnws/event/1/) |
| Pinatubo | 15 June 1991, 05:42 | [USGS](https://pubs.usgs.gov/pinatubo/wolfe/) |

All others happen at 14:00 in March, when day and night are equally long, until you change that.

## The light

- **The Sun** gives 100,000 lux when it is high. On its way through the air it loses more blue than red, by the length of that way (Kasten & Young 1989, *Applied Optics* 28, 4735). That makes the evening red.
- **The Moon** is always full at night, or there would be nothing to see. It sends back 12% of the sunlight that falls on it (Allen 1976), which leaves a 400,000th of the light of day.
- **Clouds**: a sky that is all grey lets through a quarter of the light, and one half covered almost all of it, by G = G₀ (1 − 0.75 N³·⁴) ([Kasten & Czeplak 1980](https://doi.org/10.1016/0038-092X(80)90391-6)).
- **A fireball** is as bright as the model says, but only the part of its heat that eyes can see counts here. A black surface as hot as the Sun gives 92 lumens for each watt, one at 3,000 K 21, and one at 1,500 K less than a tenth of a lumen. So a mushroom cloud still glows at night, but no longer lights up the land.
- **Streets and windows**: 0.4 cd/m² on the street below a lamp, within the range of the European standard for road lighting (EN 13201-2), and 50 cd/m² for a lit window, which is our own estimate. Half of the windows are lit. Where houses have fallen it is dark.
- **Haze** makes far hills pale. The air holds as much of it as clean air over land in [Hess, Koepke & Schult 1998](https://www.cfa.harvard.edu/hitran/HITRAN2012/Aerosols/papers/hess_opac_1998.pdf): near the ground one sees 79 km. It scatters more blue light than red, so the sky stays blue.

An eye takes in a range from starlight to snow in the sun, and a screen cannot. So the picture is made brighter the darker it is: by the light to the power of −0.78. That number is ours. It leaves the night darker than the day, but lets you see the streets. The sky after sunset gets the same, so it fades over an hour or so. The first stars come out when the light is down to 3.4 lux, with the Sun six degrees below the horizon. When you look towards a low Sun, what counts is the average of the light on the ground and the light on a wall that faces the Sun, because half of what you see is lit like that. So the town gets darker then, as in a photograph.

## The clouds

*Some* covers 45% of the sky and *Overcast* all of it. They start 1 km up. How light finds its way through them follows from how much of it a cloud scatters and to which side (Henyey & Greenstein 1941). Their shapes are drawn: numbers in the shape of lumps (Worley 1996) and waves (Perlin 1985).

Close to an explosion the clouds are gone, because the hot air dries them up. How far that reaches comes from the model of the blast. Clouds do not weaken the heat flash in the numbers.

## When the debris of a giant impact comes down

An asteroid of some kilometres throws rock out of the atmosphere, and it falls back all over the Earth. Seen from below, this has three parts. The model says when each of them comes, and how strong it is.

1. **Shooting stars.** The first grains come one by one. How many there are comes from the model. Their paths are drawn.
2. **A sky that glows.** A grain that comes in at 7.5 km/s gets as hot as 1,570 K, when what it radiates is as much as the air heats it. How brightly the sky glows follows from the heat that reaches the ground and from how much of it can be seen at that temperature.
3. **Darkness.** Most of the grains are droplets of glass a quarter of a millimetre wide. They sink for three hours. Until then they take away the sunlight: by the area of all of them together, of which three tenths bounce light on. The three tenths are ours.

Rock thrown at 45 degrees rises to a quarter of the distance it covers. So what lands nearer than about 200 km from the crater never gets as high as those droplets, and there the app draws the sheet of rock that flies past instead.

For the asteroid that ended the dinosaurs, 8,600 km from where it hit:

| After | Light from the glowing sky | Sunlight that is left |
|---|---|---|
| 28 minutes | 449 lux, like a bright office | 70% |
| 35 minutes | 89 lux | 12% |
| 50 minutes | 0.04 lux | 0.01% |
| 90 minutes | none | less than a millionth |
| 4 hours 10 minutes | none | the droplets are down |

After that, soot and fine dust keep it dark for much longer: see [the dark years](DARK.md).

We know of nobody who has worked out how this would look, so there is nothing to compare it with. The heat has been compared: see [FLUID.md](FLUID.md).

## Under the ash of a volcano

How much light gets through comes from the ash above you, by [VOLCANOES.md](VOLCANOES.md). A volcano's cloud can darken the sky while it is still bright at the horizon. Lamps and windows are then lit as at night.

The same holds under the cloud of an asteroid. Once the blast has broken most of the windows, the app takes it that the power has failed as well. Then there is nothing left to be seen, and a line of text says that it is as dark as night under the cloud.

## What is tested

`air_tests` checks the light of a hot surface against the old definition of the candela, the light of 1/60 cm² of platinum as it freezes, and against sunlight, and that the droplets take some hours to come down. The `sky` pictures of `Tools/unreal.sh controls` show each case, and check that windows are lit at night.
