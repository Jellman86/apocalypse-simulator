# Storms from the Sun

The program follows a storm from the flash on the Sun to the last of the northern lights: which half of the Earth loses its radio, when the cloud of gas arrives, how far towards the equator the lights come, and how hard the storm pulls on long power lines. It is for education and exploration. Space weather services such as [NOAA's](https://www.swpc.noaa.gov) make the real forecasts.

You choose the class of the flare, the speed of the cloud, how strong its magnetic field is and whether it points south, the day and the hour, and how strong the Earth's own field is.

## The flare

X-rays thicken the lowest layer of the electric upper air. It then swallows the radio waves that would otherwise bounce off the layers above. Only the half of the Earth with the Sun in its sky is hit.

| Part | Method |
|---|---|
| Highest frequency that is lost | 10 × log₁₀(X-rays in W/m²) + 65 MHz with the Sun overhead, times the sine of its height to the power 0.75: [NOAA's D-RAP](https://swpc-drupal.woc.noaa.gov/content/global-d-region-absorption-prediction-documentation) |
| How long | The times in the same document, from 25 minutes for class M1 to nearly two hours for X10. We follow a flare until it is down to M1 |
| The ten minutes in which it brightens | **Drawn** |

Fast particles from the Sun that silence the radio over the poles for days are left out.

## The cloud

| Part | Method |
|---|---|
| Time on the way | 151.002 × 0.998625^v + 11.5981 hours, with v in km/s as it leaves the Sun: [Gopalswamy et al. 2005](https://doi.org/10.1029/2004JA010958), as given by [Gopalswamy et al. 2013](https://arxiv.org/abs/1310.8510) |
| Speed of the wind behind its front | 0.775 times its average speed on the way, less 40 km/s: Cliver et al. 1990, as quoted by [Watari & Detman 1998](https://angeo.copernicus.org/articles/16/370/1998/) |
| How long it takes to pass | It is a quarter of the way to the Sun thick: [Klein & Burlaga 1982](https://ntrs.nasa.gov/api/citations/19810019856/downloads/19810019856.pdf) |
| Its magnetic field | Grows and fades like half a wave while it passes. **This is our own assumption.** In real clouds it turns, and often points south for only half of the time |

A cloud whose field points north slides past and does little. Nobody can see which way it points until it reaches the probes one and a half million kilometres away, less than an hour before it is here.

Held against the five fast clouds whose speed was measured:

| Cloud | Speed, km/s | Here, hours | Measured |
|---|---|---|---|
| 28 October 2003 | 2,459 | 16.7 | 18.9 |
| 29 October 2003 | 2,029 | 20.9 | 19.7 |
| July 2000 | 1,670 | 26.8 | 27.9 |
| 26 October 2003 | 1,537 | 29.8 | 31.8 |
| July 2012, which missed | 3,050 | 13.9 | 18.6 |

The first four are from [Cliver et al. 2022](https://arxiv.org/abs/2205.09265), Table 5. The last is from their page 64 and [Liu et al. 2014](https://arxiv.org/abs/1405.6088). Above 2,500 km/s the formula is stretched and has the cloud arrive hours too early. For older storms, such as that of 1859, nobody measured the speed. The table gives the one that fits the time, so those are no test.

## The storm

The strength is the Dst index, in nanotesla (nT): how much weaker the storm makes the Earth's field at the equator. The cloud feeds it, and it dies away by itself.

| Part | Method |
|---|---|
| The number we show | [O'Brien & McPherron 2000](https://doi.org/10.1029/1998JA000437): feeding of 4.4 nT an hour for each mV/m above 0.49, dying away within 2.4 to 19 hours, faster the harder it is driven |
| The strongest it might be | [Burton et al. 1975](https://doi.org/10.1029/JA080i031p04204): 5.4 nT above 0.5, dying away in 7.7 hours |
| The weakest | 1.3 times less than the first, or 30 nT |

Both formulas were made from storms of up to about 300 nT. Beyond that they are stretched, and they come apart: for the storm of 1859 one says 930 nT and the other 1,770.

| Storm | Here, nT | Measured | Note |
|---|---|---|---|
| 1–2 September 1859 | 930 (715 to 1,772) | 949 | Field of the cloud set to match |
| 13–14 March 1989 | 589 (453 to 1,265) | 589 | Field of the cloud set to match |
| 10–11 May 2024 | 428 (329 to 926) | 412 | Speed and field as measured |
| 23 July 2012, had it hit | 794 (611 to 1,417) | | Speed and field as measured. [Liu et al. 2014](https://arxiv.org/abs/1405.6088) find 600 to 1,150 |

So only the third row is a real test, and one storm is not many.

**How often.** Six storms reached 406 nT in the 67 years to May 2024 ([Hayakawa et al. 2024](https://arxiv.org/abs/2407.07665)), and [Love et al. 2015](https://pubs.usgs.gov/publication/70155186) expect 1.13 storms of 850 nT in a century. We draw a straight line through the logarithms of these two. **That is our own assumption.** For the strength of 1989 it says every 26 years. There have been five such storms from 1859 to 2024, one in 33 years.

## The lights

| Part | Method |
|---|---|
| Magnetic latitude | A bar magnet through the middle of the Earth, from the [international reference field](https://www.ncei.noaa.gov/products/international-geomagnetic-reference-field) for 2025. The storms of the past use it too, though the magnetic poles have moved since |
| Edge of the lights | cos⁶(magnetic latitude) = (12 − Dst) / 2,200: [Cliver et al. 2022](https://arxiv.org/abs/2205.09265), Eq. 11, a fit to [Yokoyama et al. 1998](https://angeo.copernicus.org/articles/16/566/1998/) |
| How high they stand in your sky | Their tops are taken at 400 km. They follow the lines of the magnetic field, which lean towards the equator |
| Whether you see them | Only when the Sun is more than 6 degrees below the horizon. **Clouds and town lights are left out** |

The edge against where they were seen overhead, in degrees of magnetic latitude. The strengths and places are those of Cliver et al. 2022, and for 2024 of Hayakawa et al. 2024:

| Year | Here | Seen |
|---|---|---|
| 1859 | 29.4 | 25.1 |
| 1872 | 28.5 | 24.2 |
| 1903 | 37.6 | 44.1 |
| 1909 | 36.2 | 31.6 |
| 1921 | 30.2 | 27.1 |
| 1941 | 39.2 | 38.5 |
| 1989 | 36.3 | 37.5 |
| 2024 | 40.5 | 32.6 |

On average the lights came 2 degrees nearer to the equator than here, and a single storm can be out by 5 to 8.

**What is drawn.** Where the lights are, how high they reach, how bright they are against each other and which way they lean come from the numbers above. The folds of the curtains, their rays, their dance and the exact colours are drawn. Green at 100 to 150 km and red above 200 km are the colours of oxygen, as in reality. The night side is shown brighter than an eye would see it from space. At night the lights also light up the ground: 0.06 lux for bright ones of 100,000 rayleighs all over the sky, about a quarter of what a full Moon gives. That follows from what a rayleigh is ([Hunten, Roach & Chamberlain 1956](https://doi.org/10.1016/0021-9169(56)90111-8)), but which storm gives how many is drawn.

## The pull on power lines

The storm shakes the magnetic field, and a shaking field drives currents through anything long that conducts. The app gives the pull in volts for each kilometre of line.

| Part | Method |
|---|---|
| A storm that comes once in a century | 8 V/km at 60 degrees, falling to a tenth at 40 degrees, over ground of average resistance: [NERC benchmark](https://www.nerc.com/pa/Stand/Project201303GeomagneticDisturbanceMitigation/Benchmark_GMD_Event_Dec5_redline.pdf) |
| Other storms | We take the storm of 1989 for that one. The pattern moves with the edge of the lights and grows with the strength. **This is our own assumption.** [Simulations by the British Geological Survey](https://nora.nerc.ac.uk/id/eprint/519560/1/OR14004.pdf) move it by 10 to 15 degrees between 1989 and 1859 and let it grow 2.3 times. Here it is 7 and 1.6 |
| Range | Three times to both sides, for the ground |

The app does not say who loses power, or for how long. That depends on the real grid, on its operators, and on spare transformers. It also leaves out satellites and aircraft.

## A weaker shield

The Earth's field is not always as strong as today. About 41,000 years ago it fell to [around a tenth](https://doi.org/10.1126/sciadv.adq7275) for some centuries, while the magnetic poles wandered. You can set that.

The cosine of the edge goes with the strength of the field to the power −1/6: Siscoe & Chen 1975, as given by [Glassmeier et al. 2004](https://angeo.copernicus.org/articles/22/3669/2004/). For a storm like that of May 2024:

| Field, against today | Edge of the lights |
|---|---|
| 100% | 40° |
| 70% | 36° |
| 40% | 28° |
| 20% | 6° |
| 10% | the equator |

Two things are missing. The strength of the storm itself is left as it is: the first study has it grow in a weak field, the second has it shrink. And with a field that weak the Earth had several magnetic poles in odd places, where we keep today's two.

The often repeated claim that this time [changed the climate and killed off animals](https://doi.org/10.1126/science.abb8677) has been [strongly contested](https://doi.org/10.1126/science.abh1878). The app says nothing about it.

## Left out

- **Deaths.** Nobody is known to have been killed by a storm from the Sun directly.
- **The ozone layer.** Particles from the largest storms [upset it over the poles for about a year](https://doi.org/10.1038/srep45257).
- **Several clouds in a row**, which made the storms of 1859, 1989 and 2024 stronger. We send one.
- **Substorms.** Real lights flare up and fade several times in a night. Here they follow the strength of the storm.
- **The difference between midnight and noon.** The ring of lights is shifted towards the night side in reality.
