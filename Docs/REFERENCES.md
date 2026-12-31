# References

The app is built on published work, and says which. You can find the sources in two places:

- **On the page of each model**, beside the number it gives, with a link where the paper has one: [asteroids](PHYSICS.md), [a comet in pieces](COMET.md), [the rock simulation](FLUID.md), [tsunamis](SEA.md), [the dark years](DARK.md), [nuclear explosions](NUCLEAR.md), [war plans](SCENARIOS.md), [the years after a war](WINTER.md), [deaths](DEATHS.md), [where people live](PEOPLE.md), [earthquakes](QUAKES.md), [volcanoes](VOLCANOES.md), [exploding stars](STARS.md), [solar storms](SUN.md), [a Sun that goes out](OLDSUN.md), [passing stars](ORBITS.md), [an Earth that stops turning](STILL.md), [a closer Moon](MOON.md), [the sky](SKY.md) and [sound](SOUND.md). [The evidence page](EVIDENCE.md) sets the app's numbers beside measurements and other studies.
- **In the code**, in a comment beside the line that uses it, with the number of the equation or table where there is one.

An AI model read the papers and wrote the code from them. [The evidence page](EVIDENCE.md) says how well the results match what was measured, and where they do not.

The works below are used in the code but are not on any of those pages.

## Fluids, air and rock

| Work | Used for |
|---|---|
| Benz 1986 (granite), Benz 1987 (iron) and Marinova 2011 (olivine), as listed in [Reinhardt & Stadel 2017](https://arxiv.org/abs/1701.08296) | How rock and iron behave under pressure |
| Monaghan 1992 | Viscosity of the rock simulation |
| Strang 1968, *SIAM J. Numer. Anal.* 5, 506 | Steps in time of the blast simulation |
| Van Leer 1977, *J. Comput. Phys.* 23, 263 | Sharp shock fronts |
| Botta, Klein, Langenberg & Lützenkirchen 2004, *J. Comput. Phys.* 196, 539 | Air that stays at rest until something moves it |
| [Robertson & Hemingway 1995](https://pubs.usgs.gov/of/1995/0622/report.pdf), USGS Open-File Report 95-622 | How much heat rock holds |
| Trenberth & Smith 2005, *J. Climate* 18, 864 | What the whole atmosphere weighs |
| Hairer, Nørsett & Wanner 1993, chapter II.14 | Steps in time of the orbits |

## Mushroom clouds and smoke

| Work | Used for |
|---|---|
| Rodi 1987, *J. Geophys. Res.* 92, 5305 | Turbulence where warm air lies on top |
| Owen 1964, *J. Fluid Mech.* 20, 225 | How hard blowing sand scours the ground |
| Mirels 1984, *AIAA J.* 22, 1582, as in Gaj & Small 1991, DNA-TR-90-71 | The dusty layer behind a blast |
| Gillette 1988, *J. Geophys. Res.* 93, 12645 | How easily soil blows away |
| Vincenti & Kruger 1965, *Introduction to Physical Gas Dynamics* | Air so hot that its atoms fall apart |
| National Research Council 2005, *Effects of Nuclear Earth-Penetrator and Other Weapons* | Dust raised by low explosions |
| Briggs 1975 | How smoke from fires rises and bends |
| Massie & Hunten 1981, as in Hu, Seager & Bains 2012, *Astrophysical Journal* 761, 166 | How fast the high air mixes |
| Diaz & Rigby 2022, *Shock Waves* 32, 553 | How the blast of the largest bombs fades beyond 2,000 km |

## Earthquakes and tsunamis

| Work | Used for |
|---|---|
| Aki & Richards 2002, Eq. 4.32 | The weaker first waves of an earthquake |
| Eshelby 1957 | How far each part of a fault slips |
| Kennett & Engdahl 1991, *Geophys. J. Int.* 105, 429 | Speed of the waves through the Earth |
| Somerville et al. 1999, *Seismol. Res. Lett.* 70, 59 | How long the slip takes |
| Koshimura et al. 2009 | Deaths by depth of water |
| Plafker 1969, USGS Professional Paper 543-I | Alaska in 1964 |
| Mori et al. 2011, *Geophys. Res. Lett.* 38, L00G14 | Japan in 2011 |
| Jones et al. 2008, USGS Open-File Report 2008-1150 | The ShakeOut scenario for California |

## Sky, stars and the Sun

| Work | Used for |
|---|---|
| Boteler 2019, *Space Weather* 17, 1427 | The storm of 1989 over Quebec |
| Thomson et al. 2014, British Geological Survey OR/14/004 | The pull on power lines |
| North American Electric Reliability Corporation 2014, *Benchmark Geomagnetic Disturbance Event Description* | The same |
| Inan et al. 2007, *Geophys. Res. Lett.* 34, L08103 | The flare of a distant star in 2004 |
| Joyce et al. 2020, *Astrophysical Journal* 902, 63 | How far away Betelgeuse is |
| Karavana-Papadimou et al. 2013, *Global NEST Journal* 15, 152 | Ozone by month and place |
| IAU 2015, resolution B3 | Mass and size of the Sun |
| Petit & Luzum 2010, *IERS Conventions* | How rock gives way to the tides |
| Allen 1976, *Astrophysical Quantities*, section 66 | How bright each phase of the Moon is |
| Williams & Kasting 1997, *Icarus* 129, 254 | Heat held by the air over land |
| Niemeier & Timmreck 2015, *Atmos. Chem. Phys.* 15, 9129 | Cooling after a very large eruption |
| CIE 1924 and CIE 1931 | How bright, and what colour, glowing rock looks to the eye |
| Moon & Spencer 1942 | Brightness of an overcast sky |

## Sound

| Work | Used for |
|---|---|
| [Lonzaga et al. 2022](https://ntrs.nasa.gov/citations/20220007177), NASA/TM-20220007177 | How a boom changes on its way |
| [Plotkin, Maglieri & Sullivan 2005](https://ntrs.nasa.gov/citations/20050182123), after Crow 1969 | Ripples behind the front of a blast |
| [ReVelle 1976](https://doi.org/10.1029/JA081i007p01217), Eq. 8 | Blasts that come down from high up |
| [Anderson & Hough 1984](https://doi.org/10.1785/BSSA0740051969) | Fast shaking that the ground swallows |
| Brune 1970, Cook 1971 | The rumble of an earthquake |
| [Aaronson & Hartmann 2014](https://doi.org/10.1121/1.4861243) | Which ear hears it first |
| [Seidman et al. 2017](https://doi.org/10.1177/0194599817715250) | Wind in the ears |
| [Marsaglia 2003](https://doi.org/10.18637/jss.v008.i14) | Random numbers that are the same everywhere |

## People and weather

| Work | Used for |
|---|---|
| Firth et al. 2008 | How high up anybody can live |
| [West et al. 1983](https://doi.org/10.1152/jappl.1983.55.3.678) | Air pressure on Mount Everest |
| [Turner et al. 2009](https://doi.org/10.1029/2009JD012104) | Cold at the coldest station with people |
| Wurman et al. 2007 | The strongest wind measured in a tornado |

## Events on the page "In reality"

| Work | Used for |
|---|---|
| Boyarkina et al. 1964 and Jenniskens et al. 2019, *Icarus* 327, 4 | Tunguska |
| Gersonde et al. 1997, *Nature* 390, 357, and Shuvalov & Gersonde 2014, *Meteoritics & Planetary Science* 49, 1171 | Eltanin |
| Krinov 1949, as quoted in [arXiv:2206.13930](https://arxiv.org/abs/2206.13930) | How far away Tunguska was heard |
| Newhall, Hendley & Stauffer 1997, USGS Fact Sheet 113-97, and Newhall & Punongbayan 1996, *Fire and Mud* | Pinatubo |
| Raible et al. 2016, *WIREs Climate Change* 7, 569 | Tambora |
| Nesvorny et al. [2021](https://arxiv.org/abs/2107.03458) and [2024](https://arxiv.org/abs/2404.18805) | How often asteroids hit |

## Drawing and geometry

| Work | Used for |
|---|---|
| Eberly 2002, [*Triangulation by Ear Clipping*](https://www.geometrictools.com/Documentation/TriangulationByEarClipping.pdf) | Turning outlines of houses into surfaces |
| Van Oosterom & Strackee 1983 | Areas on a globe |
| Perlin 1985 | Irregular shapes in clouds and ground |

A source that is missing or wrong is a mistake. [Please tell us](https://github.com/Jellman86/common-apocalypse-simulator/issues).
