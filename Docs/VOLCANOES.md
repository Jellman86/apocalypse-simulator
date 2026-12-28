# Volcanoes

The program sends up a column of ash, lets the usual winds of the month carry it away, covers the ground with it, spreads a haze around the world and works out how much colder the next years get. It is for education and exploration. Do not use it for emergency planning.

Nothing here was fitted to the eruptions it is compared with, except the usual amount of sulphur, which is a line through two of them.

You choose how much molten rock comes out, for how long, in which month and where. Four are ready to watch:

| | Molten rock | Lasts | Sulphur dioxide | Blown out as ash |
|---|---|---|---|---|
| Pinatubo, 15 June 1991 | 5 km³ | 9 hours | 18 million tonnes ([EVA](https://doi.org/10.5194/gmd-9-4049-2016)) | 40% |
| Tambora, 10 April 1815 | 41 km³ ([a study of 2004](https://www.research.ed.ac.uk/en/publications/magma-volume-volatile-emissions-and-stratospheric-aerosols-from-t/)) | 24 hours | 56 million tonnes ([Toohey & Sigl 2017](https://essd.copernicus.org/articles/9/809/2017/)) | 56% |
| Toba, about 74,000 years ago | 5,300 km³ ([Costa et al. 2014](https://doi.org/10.3389/feart.2014.00016)) | 15 hours | 1,300 million tonnes, the middle of 470 ([Crick et al. 2021](https://cp.copernicus.org/articles/17/2119/2021/)) and 3,500 | 72% |
| Yellowstone, which has not happened | 1,000 km³, as [640,000 years ago](https://www.usgs.gov/volcanoes/yellowstone/summary-eruption-history) | 3 days, one of the cases of [Mastin et al. 2014](https://doi.org/10.1002/2014GC005469) | 460 million tonnes, from the line below | 33%, as in that study |

## The column (`AshColumn`, `Eruption`)

| Part | Method |
|---|---|
| Height | 345 m × (kg of ash a second)^0.226: [Aubry et al. 2023](https://nora.nerc.ac.uk/536196/), from 130 eruptions |
| Shape, speed and heat | The equations of Woods 1988 (*Bulletin of Volcanology* 50, 169) for a column that draws in air from the side, from 1,100 K and 4% of water. It draws in 0.09 of its own speed, and less in the jet at the foot. Measured values go from 0.05 to 0.17 ([a study of 2023](https://par.nsf.gov/servlets/purl/10497178)). We could read how the model works in [Woods & Kienle](https://avo.alaska.edu/pdfs/B2047_p101to106.pdf), but not the paper of 1988 itself |
| Columns that are too heavy to rise | Above about 2 × 10¹⁰ kg a second the jet falls back. Then the ash rises off the glowing flows, over all the ground that they cover |
| How fast its top climbs | 0.6 times as fast as the column behind it ([Bhamidipati & Woods 2017](https://doi.org/10.1017/jfm.2017.762)) |

Two ways to the height of the column. Neither knows of the other:

| Ash, kg a second | By the equations | By the 130 eruptions |
|---|---|---|
| 10⁶ | 9.2 km | 7.8 km |
| 10⁷ | 14.5 km | 13.2 km |
| 10⁸ | 22.1 km | 22.2 km |
| 10⁹ | 37.5 km | 37.3 km |
| 2 × 10⁹ | 43.6 km | 43.6 km |

## Where the ash goes (`AshFall`)

The top of the column spreads out as a flat cloud under its own weight. The program follows 160,000 grains through that cloud, the wind and the fall to the ground.

| Part | Method |
|---|---|
| The flat cloud | Eq. 4 of [Costa et al. 2014](https://doi.org/10.3389/feart.2014.00016), until the turning of the Earth holds it back |
| Winds and their usual scatter | By month, place and height: the [NCEP/NCAR reanalysis](https://psl.noaa.gov/data/gridded/data.ncep.reanalysis.html). Every grain gets a wind of its own, which gives the average over many days |
| Sizes of the grains | Table 1 of Costa et al. |
| How fast they fall | Wilson & Huang 1979, as given in [Mastin et al. 2016](https://acp.copernicus.org/articles/16/9399/2016/) |
| Fine ash that sticks together | Half of it as in Mastin et al. 2016, and half as in Costa et al. 2014. They disagree, and the range that is given is the distance between them |

Against measurements:

| | Here | Measured or foretold | Source |
|---|---|---|---|
| Toba, 56 layers of its ash from Malaysia to Arabia | 1.2 times as thick on average. 64% within a factor of 5 | | Costa et al. 2014 |
| Toba, ground with 5 mm or more | 32 million km² | 40 million km² | Costa et al. 2014 |
| St Helens 1980, thickest at 290 km | a middle of 10 kg/m² on single days, from 3 to 19 | 5 cm, loose | [USGS](https://pubs.usgs.gov/gip/msh/ash.html) |
| Pinatubo, radius of the cloud after 3, 6 and 9 hours | 178, 283 and 371 km | 275, 309 and 550 km | [USGS](https://pubs.usgs.gov/pinatubo/self/) |
| Yellowstone, ash in Billings | 31 to 115 cm by month | a few cm to over 1 m | [Mastin et al. 2014](https://news.agu.org/press-release/yellowstone-supereruption-would-send-ash-across-north-america/) |
| the same in Minneapolis and Des Moines | 3 to 6 cm | a few cm | same |
| the same in New York and Washington | 0.3 to 17 mm | mm or less | same |

Real ash comes down on one day, with one wind. That gives a narrower strip with more ash in it. The program shows the average of many days, because nobody knows the day.

## Glowing flows

Hot ash and gas that run over the ground kill everybody in their way. Their area and reach are the usual ones for their volume, from 41 real eruptions in [FlowDat](https://doi.org/10.5066/P13CMDC2) of the US Geological Survey:

- area: 409 km² × (volume in km³)^0.483, and real ones scatter by three times to both sides
- reach: 27 km × (volume in km³)^0.158, with a scatter of 1.6 times

| | Here | Measured |
|---|---|---|
| Pinatubo, area | 695 km², from 232 to 2,086 | [400 km²](https://pubs.usgs.gov/pinatubo/wescott/) |
| Pinatubo, reach | 32 km | 12 to 16 km |
| Toba, area | 14,000 km² | 20,000 to 30,000 km² once, of which 7,100 are left |
| Toba, reach | 86 km | 79 to 92 km |

The map draws the area as a circle. Real flows follow the valleys, and the program does not.

## How often

| Rock | One this big or bigger, somewhere on Earth | From |
|---|---|---|
| 0.04 km³ | every 1.6 years | [Papale 2018](https://doi.org/10.1038/s41598-018-25286-y), Table 2 |
| 0.4 km³ | every 11 years | the same |
| 4 km³, like Pinatubo | every 70 years | the same |
| 40 km³, like Tambora | every 670 years | one or two in a thousand years: [Newhall et al. 2018](https://doi.org/10.1130/GES01513.1) |
| 400 km³ | every 17,000 years, or 5,200 to 48,000 | [Rougier et al. 2018](https://doi.org/10.1016/j.epsl.2017.11.015) |

In between, the program draws straight lines through the logarithms. For more than 400 km³ it only says that such eruptions are rarer. The studies do not agree on the largest ones: Papale has 2,700 and 78,000 years for the last two rows.

## Who dies

| Part | Method |
|---|---|
| In the flows | Everybody |
| Under roofs | By the weight of the ash, for houses of medium strength: Eq. 34 of Rumpf et al. 2017, the same as for [debris of an asteroid](DEATHS.md). At most 7.8%, as in that formula |
| What the ash does to roads and houses | [USGS on roads](https://volcanoes.usgs.gov/volcanic_ash/roads_highways.html) and [on buildings](https://volcanoes.usgs.gov/volcanic_ash/buildings.html) |

With the people of today, if nobody left:

| | Killed | Range | In fact |
|---|---|---|---|
| Pinatubo | 9,400 | 6,600 to 300,000 | [189 under roofs](https://pubs.usgs.gov/pinatubo/), after 200,000 people had got away |
| Tambora | 50,000 | 30,000 to 110,000 | over 71,000, most of them by hunger and disease ([Oppenheimer 2003](https://doi.org/10.1191/0309133303pp379ra)) |
| Toba | 8.3 million | 5.1 to 15 million | nobody knows |
| Yellowstone | 58,000 | 38,000 to 110,000 | |

Mudflows, waves in the sea, sickness and hunger are not counted. In real eruptions they have often killed the most.

## Haze and cold (`Haze`, `Eruption`, `Climate`)

| Part | Method |
|---|---|
| Sulphur, unless you say otherwise | 6.7 million tonnes of sulphur dioxide × (rock in km³)^0.612. **Our own line** through Pinatubo and Toba. It gives 65 for Tambora, where the ice says 56, and 64 for Samalas in 1257, where it says 119 |
| How the haze forms, spreads and rains out | Three boxes, the tropics and the two sides: [EVA, Toohey et al. 2016](https://doi.org/10.5194/gmd-9-4049-2016) |
| How much sunlight it takes away | Two families of climate models disagree by three times. The program takes the middle, and gives both as the range: [Enger et al. 2024](https://arxiv.org/abs/2404.01675) |
| How deep the haze looks | 20 W/m² for an optical depth of 1. Studies have from 17 to 25: [IPCC 2021](https://www.ipcc.ch/report/ar6/wg1/chapter/chapter-7/), Sect. 7.3.4.6 |
| How the air cools | A map of heat that flows between air, land, sea and deep sea, in cells of 5 degrees: [Spiegel et al. 2009](https://arxiv.org/abs/0807.4180), with the average numbers of 16 large climate models from [Geoffroy et al. 2013](https://doi.org/10.1175/jcli-d-12-00195.1) |
| Months in which crops grow | Warmer than 5 °C on average |

Given the loss of sunlight that the large models had, it cools as follows:

| Sulphur dioxide | Here | Large climate models |
|---|---|---|
| Pinatubo | 0.41 °C | 0.5 °C, measured |
| 26 million tonnes, near the equator | 0.79 °C | 0.95 °C |
| 400 million | 4.7 °C | 5.0 °C |
| 1,629 million | 7.7 °C | 8.4 °C |
| 3,000 million | 8.1 °C | 8.9 °C |
| 1,629 million, at 56° north | 5.2 °C | 6.8 °C |
| 1,700 million, by another model | 2.4 °C | 3.5 °C |
| 100 times Pinatubo, by a third | 8.2 °C | 10.7 °C |

That is about 0.8 times as much on average, so expect the real cold to be somewhat worse than what is shown.

With its own middle course for the sunlight, the program gives 0.4 °C (0.25 to 0.56) for Pinatubo, 1.0 °C (0.55 to 1.9) for Tambora and 4.4 °C (2.5 to 7.9) for Toba. The world cooled by [0.5 °C](https://pubs.usgs.gov/fs/1997/fs113-97/) after Pinatubo, and the tropics and the north by [0.4 to 0.8 °C](https://cp.copernicus.org/preprints/cp-2016-78/cp-2016-78.pdf) after Tambora.

There is no weather in this map, and no change in the winds or the sea currents. The change from summer to winter is too small in it: 0.6 of the real one over land and 0.5 over the sea. So the difference between a cold summer and a cold winter will be too small as well.

At the height of the last ice age the world was about 6 °C colder than before industry ([Tierney et al. 2020](https://doi.org/10.1038/s41586-020-2617-x)).

**How long it lasts.** The cold counts as over when the world is less than 0.2 °C colder than usual. Two ordinary years can differ by as much: around the trend of 21 years, [NASA's temperatures](https://data.giss.nasa.gov/gistemp/) since 1880 scatter by 0.1 °C. The program gives 5.2 years for Pinatubo, 9.4 for Tambora, 12.6 for Yellowstone and 15 for Toba. That is too long. After Pinatubo it was [almost two years](https://science.nasa.gov/earth/earth-observer/global-effects-of-mount-pinatubo-1510/). The sea in the model takes too long to warm up again. The app says so under *In reality*.

## What you see

| Part | Method |
|---|---|
| The cloud over the volcano | The column and the flat cloud from the equations above, and the ash inside it from the grains |
| The veil of ash downwind, and the ash on the ground | The same grains, wherever they are at that moment |
| Darkness under it | Light that bounces about between grains, and is swallowed a little each time ([Bohren 1987](https://doi.org/10.1119/1.15109)). "Dark" means less light than when dusk has ended |
| Light from beyond its edge | How much of the sky is still open, from the height of the cloud and the distance to its edge. That 15% of daylight comes from the sky, and that air dims light by 63% every 37 km, is **our own estimate**. It gives about 5 lux in the middle of an eclipse whose shadow is 200 km wide |
| The haze | From its optical depth |
| Billows, colours, the glow at the foot of the column | **Drawn** |
| Lightning in the ash | **Drawn**, at chance places and about 80 flashes a minute of your own time, however fast the clock runs. Real ash clouds do flash: over Hunga Tonga in 2022 more than 2,600 times a minute ([Van Eaton et al. 2023](https://doi.org/10.1029/2022GL102341)) |
