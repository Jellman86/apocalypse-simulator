# Who lives there

`People` says how many people live within any distance of any place. It reads `Content/Data/People.bin`, a grid of the whole world with cells of 30 arc seconds, about 900 m. `Art/people.py` makes that file.

## Source

[GHS-POP R2023A](https://doi.org/10.2905/2FF68A52-5B5B-4A22-8F40-C41DA8332CFE) by the European Commission's Joint Research Centre (JRC), for the year 2025. It takes census counts, collected in [GPWv4.11](https://doi.org/10.7927/H4JW8BX5), and spreads them over the buildings that satellites see in each area. The figures for 2025 are a projection.

- Citation: Schiavina M., Freire S., Carioli A., MacManus K. (2023): *GHS-POP R2023A - GHS population grid multitemporal (1975-2030)*. European Commission, Joint Research Centre.
- Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), as the JRC states [for its public copy](https://registry.opendata.aws/ghs-pop/). The [EU data portal](https://data.europa.eu/data/datasets/2ff68a52-5b5b-4a22-8f40-c41da8332cfe?locale=en) names the Commission's reuse notice, which [comes down to the same licence](https://commission.europa.eu/legal-notice_en).
- Our changes: counts rounded and compressed, and the two columns past the 180th meridian added to the ones they overlap.

## Method

- **Rounding.** A cell can hold 0, 4, 8, 14, 21 people and so on up to 286,000. The steps are twice the square root of the count, but at least 5%. What rounding adds to one cell is taken off the next.
- **Compression.** The world is cut into tiles of 64 x 64 cells, and only those with people are stored. Each is packed with a range asymmetric numeral system ([Duda 2013](https://arxiv.org/abs/1311.2540)). The likelihood of each count depends on the cells to the west and north. The file is 22.3 MB and ends with a checksum.
- **Counting.** People are taken to be spread evenly over their cell. A cell cut by the circle counts by the share of its area inside, so the count grows smoothly even within one cell. Tiles and blocks of 8 x 8 cells that no circle cuts are added whole, which is quick and changes nothing in the result.

## Accuracy

What rounding changes, against the original grid:

| | Change |
|---|---|
| World | -0.006% |
| 162 countries and territories with over a million people | 0.02% typically, 0.09% at most |
| 29 with 100,000 to a million | 0.14% typically, 0.7% at most (Maldives) |
| Within 5 km of 526 cities with over a million people | 0.12% typically, 0.6% at most (Aden) |

Nine places were also counted straight from the original grid, with each cell on the edge split into 256. From 5 km up, all agree within 0.5%. At 500 m to 1 km in cities they agree within 2%. In the countryside, rounding to 4 people shows at that size: 23 instead of 25.

Against counts from elsewhere:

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

The UN's figures rest on many of the same censuses as the grid, so its rows are not an independent check. The American rows are. There, the count of 2010 was raised by the 11.6% that the whole country grew by 2025, again from the UN. The north-east, with Indian Point and Limerick, grew more slowly: by 4.1% from 2010 to 2020, against 7.4% for the [whole country](https://www.census.gov/content/dam/Census/library/working-papers/2021/demo/pop-twps0104.pdf).

## Limits

- **Night, not day.** It says where people live. By day, city centres hold many more and suburbs fewer. Tourists and commuters are not in it.
- **Old censuses.** Most are from around 2010. People who fled or moved since are still counted at home: the grid has 68,000 people within 20 km of the Fukushima Daiichi power station, which was evacuated in 2011.
- **Nothing finer than a cell.** Below about 1 km the count is an estimate from the average of the cells around, not of houses. Where people live is itself modelled from buildings.
- **A round Earth.** Distances are on a sphere, as in the rest of the model. They are up to 0.6% off.

## Speed

In processor time, on an Apple M5 slowed to about 2.5 GHz by other work: 1.1 to 1.3 ms for 15 circles up to 100 km, and 12 to 16 ms for 15 circles up to the whole world. Loading takes 0.8 to 1 s, shared between up to 8 threads. In memory it takes 56 MB.

`Tests/PeopleTests.cpp` checks all of this except the comparison with the original grid, which is too large to keep here.
