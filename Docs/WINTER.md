# After a nuclear war

Burning cities make smoke. If enough of it rises above the weather, it stays there for years and takes the sunlight away. The program works out how much soot the cities under its bombs would make, and shows the cold and dark years that large climate models find for that amount. It is for education and exploration.

**More is in dispute here than anywhere else in this program.** How much soot there is, and above all how much of it gets high enough, has been argued over for forty years. So the answer is always given as "from almost nothing to this much".

## The soot (`sootOf`)

[Toon et al. 2007](https://acp.copernicus.org/articles/7/1973/2007/), Eq. 5: people who live where it burns × 11 tonnes of things that burn for each × 1.6% that turns into soot × 0.8 that is not washed out by the rain over the fire.

| Part | Method |
|---|---|
| How far it burns | As far as the heat was at the edge of the 13 km² that burnt in Hiroshima. For larger bombs the study uses 13 km² for every 15 kt, which gives a little more: 5.3 km for 100 kt, where we have 4.8, and 16.6 km for 1 Mt, where we have 13.4 |
| People | [The map of 2025](PEOPLE.md). Where circles overlap, everybody counts once |
| Range | From 7 to 15 tonnes for each person, as in the study |

Against Table 13 of that study, 50 bombs of 15 kt on the fullest places of a country, in millions of tonnes:

| Country | Here | Theirs |
|---|---|---|
| China | 4.4 | 5.2 |
| India | 5.0 | 3.7 |
| Pakistan | 3.4 | 2.9 |
| Egypt | 3.3 | 2.6 |
| Iran | 2.0 | 2.4 |
| Brazil | 1.5 | 2.2 |
| Russia | 1.4 | 1.9 |
| Japan | 1.2 | 1.9 |
| United States | 1.0 | 1.2 |
| France | 0.9 | 1.1 |
| Argentina | 0.9 | 1.4 |
| United Kingdom | 0.8 | 0.9 |
| Israel | 0.6 | 0.9 |

That is 0.85 times theirs on average, with a scatter of 1.3 times. The map of people is another one, and 20 years newer.

## The cold (`SmokeRuns`, `Winter`)

[Xia et al. 2022](https://doi.org/10.1038/s43016-022-00573-0) show what a large climate model finds for 5, 16, 27, 37, 47 and 150 million tonnes of soot: temperature and sunlight, on farmland and at sea, month by month for 15 years. `Art/smoke.py` reads those lines off their Fig. 1, which is a drawing made of lines and so gives exact values. `Content/Data/Smoke.bin` holds them.

| Part | Method |
|---|---|
| Other amounts of soot | In a straight line between the runs. Above 150 million tonnes it stays as for 150 |
| When the war breaks out | On 15 May, because all of their runs begin then |
| How the cold is spread over the map | With [our own small climate model](VOLCANOES.md#haze-and-cold-haze-eruption-climate), which gets as much darker as theirs. Then all land is moved until the average over farmland agrees, and all sea until the average over the sea does |
| Where the farmland is | Where people live. **This is our own shortcut** |
| People without food | Table 1 of the study, as a share of the people it counts: at the end of the second year, if countries stop trading and the rest eat no more than they need |

The average over the whole world is not in what we read, so it is a test. [Coupe et al. 2019](https://climate.envsci.rutgers.edu/pdf/CoupeNWjgr.pdf) find 8.8 and 9.6 °C at the worst with two models, about two years after the war (read off their Fig. 7). Here it is 8.3 °C after 2.4 years.

The map can be held against their Fig. 9, in °C colder, for 150 million tonnes:

| Place | First winter, here | Theirs | Second summer, here | Theirs |
|---|---|---|---|---|
| Iowa | 7 | 10 to 15 | 14 | 20 to 30 |
| Ukraine | 10 | 7.5 to 15 | 18 | 15 to 25 |
| Central Siberia | 8 | 7.5 to 15 | 20 | 25 to 35 |
| Kazakhstan | 10 | 12.5 to 20 | 22 | 25 to 35 |
| The Sahara | 12 | 15 to 20 | 18 | 20 to 25 |
| India | 10 | 12.5 to 20 | 17 | 5 to 12.5 |
| The Amazon | 12 | 5 to 10 | 13 | 7.5 to 12.5 |
| Southern Africa | 12 | 5 to 7.5 | 14 | 7.5 to 10 |
| Australia | 8 | 7.5 to 10 | 10 | 5 to 10 |
| The North Pacific | 3 | 2.5 to 5 | 4 | 5 to 7.5 |

So the middle of the northern continents should be colder than the map shows, by up to a half, and the tropics less cold. We read their values off coloured maps. The app also counts the months that stay warm enough for crops at a place. For Iowa it finds 4 instead of the usual 7, and for the same reason the truth would be fewer.

## Those who doubt it

- [Reisner et al. 2018](https://doi.org/10.1002/2017JD027331), at Los Alamos, simulated the fire itself. They got 3.7 million tonnes of soot from 100 bombs on India and Pakistan, close to the others, but "the vast majority" stayed below 12 km, where rain washes it out. They found no nuclear winter.
- [Wagman et al. 2020](https://doi.org/10.1029/2020JD033056), at Livermore, found that it depends on how much there is to burn. With 1 g on each cm² the climate does not change. With 16 g it cools, for about 4 years and not for 8 to 15.
- The people behind the runs above [answered](https://doi.org/10.1029/2019JD030777) that the first of these had too little to burn, too much wind and no heat from the clouds.

## What the plans in this program would do

If all of the soot gets high up:

| Plan | Soot, million tonnes | Coldest, whole world |
|---|---|---|
| The US Air Force's list of 1956, 1,088 bombs | 25 (16 to 34) | about 3 °C |
| Square Leg 1980, 129 bombs on Britain | 5 (3 to 7) | about 0.9 °C |
| One bomb of 1 Mt on Detroit | 0.1 | too little to notice |

These burn the cities of today, not those of then.

## Left out

- **The ozone layer.** The hot soot destroys [up to three quarters of it](https://doi.org/10.1029/2021JD035079).
- **Radioactivity.** [Fallout](NUCLEAR.md) is worked out separately.
- **Rain.** The same runs have less than half of the usual rain on farmland after the largest war.
- **Fires in forests and oil fields.**
