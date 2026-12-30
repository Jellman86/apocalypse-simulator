# Who lives there

`People` counts how many people live within any distance of any place. It reads `Content/Data/People.bin`, a global grid with cells of 30 arc seconds (about 900 m across), built by `Art/people.py`.

## Source

[GHS-POP R2023A](https://doi.org/10.2905/2FF68A52-5B5B-4A22-8F40-C41DA8332CFE) by the European Commission's Joint Research Centre (JRC), for the year 2025. It takes census counts from [GPWv4.11](https://doi.org/10.7927/H4JW8BX5) and spreads them over the buildings satellites see in each area. The figures for 2025 are a projection.

- Citation: Schiavina M., Freire S., Carioli A., MacManus K. (2023): *GHS-POP R2023A - GHS population grid multitemporal (1975-2030)*. European Commission, Joint Research Centre.
- Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), as the JRC states [for its public copy](https://registry.opendata.aws/ghs-pop/). The [EU data portal](https://data.europa.eu/data/datasets/2ff68a52-5b5b-4a22-8f40-c41da8332cfe?locale=en) points to the Commission's reuse notice, which [comes down to the same licence](https://commission.europa.eu/legal-notice_en).
- Our changes: counts are rounded and compressed, and the two columns past the 180th meridian are added to the columns they overlap.

## Method

- **Rounding.** A cell can hold 0, 4, 8, 14, 21 people and so on up to 286,000. The steps are twice the square root of the count, but at least 5%. What rounding adds to one cell is taken off the next.
- **Compression.** The world is divided into tiles of 64 x 64 cells, and only populated tiles are stored. Each is packed with a range asymmetric numeral system ([Duda 2013](https://arxiv.org/abs/1311.2540)), where the likelihood of a count depends on the cells to the west and north. The file is 22.3 MB and ends with a checksum.
- **Counting.** People are assumed to be spread evenly within each cell. A cell cut by a circle is counted by the share of its area inside, so totals rise smoothly even within one cell. Whole tiles and 8 x 8 blocks that sit completely inside the circle are added in one step, which is fast and leaves the answer unchanged.

## On the map

**Colour the map by: People** shows where everybody lives, brighter where more live on each square kilometre. Then it follows the clock: red for those who have been killed by the moment shown, blue for those who are hurt. It does so in dots: where one person in ten is killed, one dot in ten is red. A blend of the colours would hide an earthquake that kills one in a hundred. The counters beside it are for the whole world. `Course` in [Course.h](../Source/ImpactCore/Public/ImpactCore/Course.h) does the sums.

- **Who.** The chances are those of [DEATHS.md](DEATHS.md) for each kind of event, so the map and the Damage page agree. Near a bomb a cell counts as nine smaller ones, because there everything changes within a few hundred metres. A cell's colour is the mix of its people: half red where half of them are killed.
- **When.** People count as killed once half of those who die at their place have done so. For bombs it follows the light, the radiation and the blast of each one, so whoever the first bomb kills does not wait for the second. For an asteroid the flash, the shaking, the blast, the glowing sky and the falling debris each have a time. For an earthquake it is when the strong waves arrive, and for a volcano when enough ash lies on the roofs. The ash flows of a volcano have no time in the model, so everybody under them is counted from the start.
- **Later deaths come early.** Burns, radiation and injuries kill over days or weeks. Those people turn red with the blast.
- **Hurt.** Only the study of nuclear explosions gives numbers for the injured, so other events have none.
- **Left out.** Tsunamis, fallout, famine, cold and disease have no numbers for deaths place by place. Neither have the events around the Sun, the Moon and other stars. The map then shows who lives there and says that the app does not work out more.

`course_tests` compares the sums with the older counts, which are made in another way:

| | `Course` | Counted before |
|---|---|---|
| 800 kt over Paris, killed | 1.911 million | 1.912 million |
| The same, hurt | 2.427 million | 2.425 million |
| 0.1 kt on the ground in Paris, killed | 11,874 | 11,936 |
| The same, hurt | 3,391 | 3,375 |
| 1,088 bombs of a 1956 war plan, killed | 74.64 million | 74.73 million |
| 60 m of rock on Paris | 1.268 million | 1.265 million |
| 2 km of rock on Beijing | 75.54 million | 75.34 million |
| Kobe, 1995 | 2,375 | 2,376 |
| Pinatubo, if nobody had left | 9,446 | 9,425 |

One bomb takes 15 ms, the war half a second and a comet in 20 pieces four seconds, on an Apple M5.

## Accuracy

Difference from the original grid caused by rounding:

| | Change |
|---|---|
| World | -0.006% |
| 162 countries and territories with over a million people | 0.02% typically, 0.09% at most |
| 29 with 100,000 to a million | 0.14% typically, 0.7% at most (Maldives) |
| Within 5 km of 526 cities with over a million people | 0.12% typically, 0.6% at most (Aden) |

Nine places were also counted straight from the original grid, with each cell on the edge split into 256. From 5 km up all agree within 0.5%, and at 500 m to 1 km in cities they agree within 2%. In the countryside, rounding to 4 people shows at that size: 23 instead of 25.

Comparison against counts from elsewhere:

| | Here | Published | |
|---|---|---|---|
| World | 8,192 million | 8,232 million | [UN 2024](https://population.un.org/wpp/), for 2025 |
| Australia | 27.16 million | 26.97 million | same |
| Madagascar | 32.58 million | 32.74 million | same |
| New Zealand | 5.31 million | 5.25 million | same |
| Jamaica | 2.82 million | 2.84 million | same |
| Mauritius | 1.30 million | 1.27 million | same |
| Iceland | 380,000 | 398,000 | same |
| 50 miles around Indian Point, New York | 17.87 million | 19.23 million | [US census 2010](https://www.nbcnews.com/id/wbna42555888), plus national growth |
| 10 miles around Indian Point | 281,000 | 304,000 | same |
| 50 miles around Limerick, Pennsylvania | 8.59 million | 8.96 million | same |
| 10 miles around Limerick | 274,000 | 282,000 | same |
| 50 miles around San Onofre, California | 9.40 million | 9.45 million | same |

The UN's figures rest on many of the same censuses as the grid, so its rows are not an independent check, while the American rows are. For the US, the 2010 count was raised by the 11.6% that the whole country grew by 2025, again from the UN. The north-east, with Indian Point and Limerick, grew more slowly: by 4.1% from 2010 to 2020, against 7.4% for the [whole country](https://www.census.gov/content/dam/Census/library/working-papers/2021/demo/pop-twps0104.pdf).

## Limits

- **Night, not day.** The grid shows where people live. By day, city centres hold many more and suburbs fewer, with tourists and commuters left out.
- **Old censuses.** Most counts are from around 2010, so people who moved since are still counted at home: the grid still places 68,000 within 20 km of Fukushima Daiichi, evacuated in 2011.
- **Nothing finer than a cell.** Below about 1 km the count is an estimate from the average of the cells around, not of houses. Where people live is itself modelled from buildings.
- **A round Earth.** Distances use a sphere, matching the rest of the model, up to 0.6% off.

## Speed

In processor time on an Apple M5 slowed to about 2.5 GHz by other work, 15 circles take 1.1 to 1.3 ms up to 100 km and 12 to 16 ms for 15 circles up to the whole world. Loading takes 0.8 to 1 s across up to 8 threads and uses 56 MB of memory.

`Tests/PeopleTests.cpp` checks all of this except the comparison with the original grid, which is too large to keep here.
