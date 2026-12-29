# The years after an asteroid

A large asteroid sets forests alight, throws up fine rock and brings sulphur. What rises above the weather cannot be rained out, so it stays there for years, dims the Sun and cools the Earth. The program works out how much gets up there, follows how it clumps and sinks, and works out global temperatures for 25 years. `Veil.h` has the code. This model is for education and exploration.

**How much gets up there is known only within a factor of ten or more.** Everything therefore runs three times: for the least, the most, and halfway between them by factors.

## How much there is (`veilOf`)

Nothing is worked out for airbursts or impacts below 200 million tonnes of TNT. Larger impacts follow [Toon, Bardeen and Garcia 2016](https://acp.copernicus.org/articles/16/13185/2016/):

| Part | Method |
|---|---|
| Land on fire | Where the fireball lights dry leaves, and where the sky glows with more than 12.5 kW/m², which wood needs ([Melosh et al. 1990](https://doi.org/10.1038/343251a0)). Both come from the program's own model of the impact |
| Soot | 3.7 kg of plant carbon per average square metre of land ([IPCC 2013](https://www.ipcc.ch/report/ar5/wg1/), chapter 6). Mass fires turn 3% into soot (sixty times more than ordinary wildfires), and a fifth rains out over the fire |
| Sulphur | 3.1% of the asteroid. Under Yucatan the ground is full of gypsum. For the asteroid that killed the dinosaurs, simulations found 325 billion tonnes of sulphur in all ([Artemieva et al. 2017](https://doi.org/10.1002/2017GL074879)), and what is left in the rock today says 67 ([Rodiouchkina et al. 2025](https://doi.org/10.1038/s41467-024-55145-6)). Those give the high and low limits, unless the asteroid itself brings more. Other asteroids hitting Yucatan scale with their energy to the power 2/3, because the gypsum lies in the top 3 km of rock. Smaller ones that do not punch through that layer, below about 3 km across at 20 km/s, release sulphur in step with their energy. For all but that one asteroid this is our own estimate |
| Fine rock | 360 tonnes for each million tonnes of TNT: finer than a thousandth of a millimetre, and what is left after a tenth got above the weather |
| Condensed rock vapour | From zero up to 70% of the asteroid's mass, in grains 20 millionths of a millimetre across |
| Into the sea | Only the share of the energy that reaches the sea floor counts. An asteroid that is small next to the sea depth throws up next to nothing |

## How it darkens (`Veil`)

One column of air, 13 to 73 km high, stands for the whole world. In it are 30 layers and 42 sizes of grains.

| Part | Method |
|---|---|
| Clumping | Grains collide through jostling (Fuchs, as in Seinfeld and Pandis 2006) and because larger grains fall faster, in mass-conserving steps ([Jacobson et al. 1994](https://doi.org/10.1016/1352-2310(94)90280-1)) |
| Shape | Acid, rock and condensed vapour clump into compact balls. Soot stays fluffy: air slows it more, and light still finds every speck of it ([Sorensen 2011](https://doi.org/10.1080/02786826.2011.560909)) |
| Sinking and mixing | Weight against the drag of the thin air, and mixing by the winds as in [Hu, Seager and Bains 2012](https://arxiv.org/abs/1210.6885), Table 2. What leaves at the bottom is rained out |
| Sulphur | Its gas turns into acid within about 35 days, as after Pinatubo. But the air can only turn so much of it each year |
| Light | For eight colours, how much each grain scatters and takes up (Bohren and Huffman 1983), tracked through all layers at three solar heights ([Joseph et al. 1976](https://doi.org/10.1175/1520-0469(1976)033<2452:TDEAFR>2.0.CO;2)). Soot absorbs 7.5 m² of green light per gram ([Bond and Bergstrom 2006](https://doi.org/10.1080/02786820500421521)) |
| Heat | What the haze takes in, it sends out again, upwards and downwards. It also holds back some of the Earth's own heat. Both as in grey air, with the measured numbers for [acid](https://doi.org/10.1364/AO.14.000208) (Palmer and Williams 1975) and granite (Toon et al. 1977) |

One limit is chosen rather than derived: **the air turns at most 20 million million kilogrammes of sulphur dioxide into acid in a year.** We set it so Chicxulub's sulphur lasts as long as in Tabor et al. 2020 without modelling the full atmospheric chemistry. It makes no difference for asteroids up to about 5 km.

The light and the heat go into the same map of the Earth's temperature that is used [for a passing star](ORBITS.md) and [for a Sun that dims](OLDSUN.md). Nothing in it was changed for this.

## Tested against others

Nothing was fitted to these temperatures. How much colder the world is, year by year, on average, in degrees:

| | Here | Theirs | |
|---|---|---|---|
| Pinatubo 1991, 9 million tonnes of sulphur | 0.3, 0.5, 0.3 | 0.5 at the worst | measured, [Soden et al. 2002](https://doi.org/10.1126/science.296.5568.727) |
| 5 million tonnes of soot | 0.3, 0.7, 0.8 | 0.9 at the worst | [Coupe et al. 2019](https://climate.envsci.rutgers.edu/pdf/CoupeNWjgr.pdf) and [Xia et al. 2022](WINTER.md) |
| 27 million tonnes of soot | 1.6, 3.3, 3.8 | 3.3 at the worst | the same |
| 150 million tonnes of soot | 4.5, 8.6, 8.6, 7.0 | 8.8 and 9.6 at the worst | the same, two models |
| Chicxulub's sulphur, 325 billion tonnes | 4.4, 8.4, 10.8, 12.2, 13.1, 13.8, 13.2, 8.4, 5.2, 3.2 | 4.6, 9.3, 11.9, 13.4, 13.3, 10.7, 7.4, 4.5, 3.0, 2.2 | [Tabor et al. 2020](https://doi.org/10.1029/2019GL085572), read off Fig. 2 |
| Chicxulub's soot, 20.8 billion tonnes | 4.5, 9.8, 10.2, 8.4, 6.3, 4.5 | 6.2, 12.7, 15.9, 14.9, 12.0, 8.4 | the same |
| Chicxulub's dust, 2 million million tonnes | 1.4, 1.7, 1.0 | 4.5, 2.3, 1.2 | the same |

Other Chicxulub models run colder than Tabor's: 27 degrees in [Brugger et al. 2017](https://publications.pik-potsdam.de/pubman/item/item_21282_4/component/file_21283/7402oa.pdf) and 24 in Senel et al. 2023 (compared in [Morgan et al. 2022](https://par.nsf.gov/servlets/purl/10349743)), where ours gives 13. **So for the largest asteroids the true winter could well be twice as cold as shown.**

Other outputs from the same runs:

- Pinatubo's acid peaks at 16 million tonnes here, while about 30 were measured. Some of our acid starts as low as 13 km and is lost early.
- Under Chicxulub's soot it is too dark for plants for 9 months. Tabor et al. find more than a year.
- Under its sulphur 42% of the light is left in the first year. Theirs is 43%.
- More than about 1,500 million tonnes of soot makes little difference. It clumps faster, and what is dark already cannot get darker. [Bardeen et al. 2017](https://doi.org/10.1073/pnas.1708980114) found the same.

Results for stony asteroids hitting central France at 20 km/s:

| Across | Coldest year of the world: least, best, most |
|---|---|
| 300 m | 0.0, 0.3, 1.0 °C colder |
| 500 m | 0.4, 1.0, 1.7 |
| 1 km | 1.8, 2.2, 3.3 |
| 2 km | 4.0, 3.8, 6.3 |
| 5 km | 5.2, 5.4, 9.2 |
| 10 km | 8.8, 10.2, 11.0 |

Into the gypsum of Yucatan, a 1 km asteroid cools the Earth by 2.2, 3.2 and 3.8 °C, a 5 km one by 5.3, 6.1 and 9.1 °C, and an asteroid that leaves a Chicxulub-sized crater cools it by 13 °C in all three cases. At that size the ground sulphur matters little, because the asteroid's own 280 billion tonnes and the soot do most of the cooling.

**The worst year for farmers is not always the first.** Soot hits hardest straight away by blocking sunlight, while sulphur takes years to turn into acid. With the low soot estimate for Chicxulub, five of Lyon's usual nine growing months stay warm and bright enough for crops in year one, and none do in year five. The app reports the first year, plus the worst year whenever those differ.

For a 2 km asteroid, the middle case is less cold than the low one. More dust also holds back more of the Earth's heat.

A study of an asteroid 500 m across ([Dai & Timmermann 2025](https://doi.org/10.1126/sciadv.adq5399)) found up to 4 °C with 400 million tonnes of dust in the air, the most that it tried. Here 500 m makes 0.4 to 1.7 °C, because less dust gets up. The app mentions that study next to its own number.

## Where it stops

- **Nothing is worked out for impacts so large that they fill the air with steam.** Turning 5.15 × 10¹⁸ kg of sea water into steam, equal to the [mass of the whole atmosphere](https://ui.adsabs.harvard.edu/abs/2005JCli...18..864T/abstract), takes 1.3 × 10²⁵ J. Above that energy the app notes that the years afterwards are not simulated.
- One column for the whole Earth. In truth the haze takes weeks to spread, and it is thicker in some places than in others.
- The soot that the sun can reach is put at 40 to 70 km from the start, because the sun heats it and carries it up. The climb itself is not worked out.
- No clouds, rain or winds that change. Large climate models find much less rain.
- Impacts always occur in mid-June.
- Cold and famine deaths are not counted. Harvests would fail well before the coldest year, and food effects were modelled [for a nuclear war](WINTER.md) rather than here.
- Water thrown up by ocean impacts, ozone loss and acid rain are left out.
- For the least and the most the program changes the amounts only. The climate itself could be off by half as well, as the table shows.
