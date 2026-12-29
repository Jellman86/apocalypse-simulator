# How many are killed

`Deaths` works out the chance that somebody living at a place dies on the first day, based on [the asteroid model](PHYSICS.md) or [the nuclear model](NUCLEAR.md). Combined with [where people live](PEOPLE.md), that gives both the total dead and the red share shown on each ring of the map.

A tag of "33% die" on a ring means that out of everyone living inside that ring, about a third are killed by all effects together. It does not mean a third die on the ring itself, where the chance is lower.

## Putting effects together

To survive, a person must survive every effect, so the chances of living through each are multiplied (Eq. 4 of [R17]) and nobody is counted twice.

## Asteroids

From [R17], for a mix of people indoors and outdoors:

| Effect | Chance of being killed | Based on |
|---|---|---|
| In the crater | 100% | |
| Wind, from falling houses and flying things | 0.15% at 44 m/s, 1.3% at 55, 10% at 67, 17% at 82, 26% at 89, then half at 112 m/s | Tornadoes in the US |
| Pressure on the body | half at 440 kPa | [GD] Table 12.38 |
| Flash of heat | Half at 0.73 MJ/m² for those it can reach, which is 47% of people: 22% outdoors, and 25% by a window | [GD] Fig. 12.65 and US burn patients |
| Shaking | Half where it is as strong as at the centre of a magnitude 8.7 earthquake | Earthquakes in China |
| Debris on roofs | 7.8% at most, half of that at about 0.3 m | Volcanic ash |

What we changed:

- **Weak effects kill nobody.** The paper draws smooth curves that never reach zero, so taken literally they would kill 0.2% of people in still air and 0.8% with no heat at all. We start each curve where its source says harm begins: 29 m/s for wind, 12 psi for pressure and second-degree burns for heat. Below 89 m/s of wind we use the paper's six data points instead of its curve, which runs 3 to 300 times too high below 60 m/s.
- **Longer flashes.** The heat threshold grows with the sixth root of the energy, just like the rest of the burn model, while the paper keeps its 1 Mt values throughout.

After large impacts, heat also pours down from the whole sky for minutes to hours as [debris falls back](PHYSICS.md#debris-heats-the-sky). For that we use the heat dose of [HSL], in (kW/m²)^(4/3) times seconds, where 2,000 kills half of those exposed and 1,000 kills 1 to 5%. Both the curve through those two points and one floor correction are ours: the raw dose would let a day of ordinary sunshine kill, while bare skin stands up to 2.5 kW/m² for a long time because blood and sweat carry heat away [EA], so we count only heat above that floor. Weaker sky heat lasting for hours could still kill by heatstroke, especially alongside hot air, but we have no figures for that and leave it out. The flash and the glowing sky reach the same 47% of people, so anyone out of sight is shielded from both regardless of how many pieces fall. Anyone buried by thrown-out rock dies. Hot air itself is omitted because it would not change the total: after an 18 km asteroid like Chicxulub, 98 to 100% of people are already killed by other effects wherever the air exceeds 60 °C.

## Nuclear weapons

From [OTA]:

| Effect | Chance of being killed |
|---|---|
| Blast, indoors | 98% above 12 psi, 50% from 5 to 12, 5% from 2 to 5 |
| Radiation of the first minute | 10% at 3 Gy, half at 4.5, 90% at 6 |
| Heat | All those in sight of the fireball who get second-degree burns or worse |

How many people have nothing between them and the fireball? [OTA] says under 1% on a winter night, and over 25% on a clear summer weekend afternoon. The game shows both, which is why it says "28 to 41%".

- Second-degree burns over 30% of the body are "probably" fatal without special care ([OTA] page 21), and after an attack there is none.
- Radiation counts as if everybody were in the open. Inside a strong building it would be a half to a fifth ([OTA] page 31).
- The injured are those hurt by blast who survive.
- With several bursts, the worst blast, worst heat and worst radiation dose at each spot count.

## How well it does

`Tests/DeathTests.cpp` checks the numbers below.

**Hiroshima and Nagasaki.** Share of people killed in each zone. The facts are from [GD] Table 12.09. Both bombs fell on a sunny morning.

| Zone | Model, night | Model, sunny afternoon | In fact |
|---|---|---|---|
| Hiroshima, to 0.6 miles | 100% | 100% | 86% |
| Hiroshima, 0.6 to 1.6 miles | 25% | 43% | 27% |
| Hiroshima, 1.6 to 3.1 miles | 0.5% | 1.3% | 2.1% |
| Nagasaki, to 0.6 miles | 100% | 100% | 88% |
| Nagasaki, 0.6 to 1.6 miles | 29% | 46% | 34% |
| Nagasaki, 1.6 to 3.1 miles | 0.8% | 4.0% | 1.1% |

The model leaves no survivors close in because its prompt radiation is [known to be too strong](NUCLEAR.md#known-mismatches) and it ignores thick walls and cellars.

**Leningrad, as in [OTA].** Blast alone at 10,000 people per square kilometre gives 894,000 dead against 890,000.

**Berlin and London, as in [R17] Table 7.** Asteroids of 3,100 kg/m³ at 20 km/s and 45°:

| | Model | [R17] | |
|---|---|---|---|
| Berlin, 50 m | 0.21 million | 1.18 million | **a sixth** |
| Berlin, 200 m | 4.03 million | 3.51 million | +15% |
| London, 50 m | 0.32 million | 2.82 million | **a ninth** |
| London, 200 m | 9.74 million | 8.76 million | +11% |

They used an older population grid with cells 25 times larger and an older blast formula. Running our code with that older blast formula gave 21 to 58% more deaths than theirs, which confirms that we applied the paper's rules properly.

Our current blast formula is weaker for airbursts, which explains why 50 m drops so far. Because it is probably too weak, by about half in pressure ([EVIDENCE.md](EVIDENCE.md#bursts-in-the-air)), death tolls for 20 to 100 m asteroids could be several times higher than shown. Since no asteroid has ever hit a city, there is no real event to check against.

**Chelyabinsk, 2013.** Nobody died in reality, and the model kills nobody.

## Where people start to die

Coloured maps, legends and charts carry two red marks: a thin dashed line where 1 in 1,000 people die ("people start to die") and a thick line where half die ("most people die"). Most come straight from reading the curves above backwards, so they move with the event: a longer flash takes more heat to kill, and the same shaking kills more people in Haiti than in Japan.

| | People start to die | Most people die |
|---|---|---|
| Wind | 153 km/h | 405 km/h |
| Pressure, asteroid (with the wind that goes with it) | 19 kPa | 58 kPa |
| Pressure, nuclear | 14 kPa | 34 kPa |
| Radiation, without treatment | 2 Gy | 4.5 Gy |
| Fallen debris, by its weight on roofs | 18 cm of loose stones, or 11 cm of solid rock | |
| Volcanic ash, by its weight on roofs | 29 cm | |
| Shaking, by country | 6.2 (Haiti) to 8.7 (Japan) | nowhere: the scale of the curves ends at 10, which kills fewer than half |
| Heat from a glowing sky, which kills by its strength and by how long it lasts. The marks are for where it ends, farthest from the impact | 2.9 kW/m² (5 km asteroid), 2.6 (18 km) and 2.5 after a giant one, which kills everywhere | 2.8 to 4.0 kW/m² |

Some maps show things that none of the curves cover. Their marks are single numbers from the literature, and rougher:

| | People start to die | Most people die |
|---|---|---|
| Average temperature, day and night | 35 °C, about as warm as skin. Hotter air heats the body, and only sweat still cools it. In France nine days in August 2003 killed 15,000 more people than usual [Fou], which is 1 in 4,000. They were only 29 °C on average, with 38 °C by day and 21 °C at night (our average of 14 stations in [GHCN]) | 50 °C. With 35% humidity, a wet cloth is then no colder than 35 °C, so sweat no longer cools anybody [SH] |
| Hot air for some hours | 35 °C, as above | 60 °C. In air this hot, even healthy people in dry air collapse within an hour if they are lightly dressed, and within two and a half hours in other clothes. [ISO] gives the equation |
| Cold air | −10 °C, once the heating fails. A round number of ours: about where winter clothes no longer keep somebody warm who sits still. In Texas in February 2021 the power failed at such temperatures, and two thirds of the 246 deaths were from the cold [Tex] | −46 °C, an average January day in Oymyakon, the coldest place where people live all year [Oym] |
| Thin air | 51 kPa, as at 5,500 m, where people who are not used to it begin to faint [NASA] | 36 kPa, as at 8,000 m, where even climbers who are used to it do not last. We have this one from memory of the literature on Everest, without a source that we could read |
| Water on land | 0.5 m. Flowing at 1 m/s, that is "danger for some" in the British rating of floods [Flood] | about 4.7 m, if nobody has been warned |
| Tsunami | The same depths, on land. A wave grows as it runs ashore, so the map of the open sea has no red line. It marks the coasts instead | |

**Drowning.** Beside a tsunami's depth, the app states how many died in water that deep in real events. In Japan in 2011, when many left in time, the rate was 1.26% times depth in metres to the power of 1.23 ([Sup], Table 4, model 2). In Banda Aceh in 2004, with no warning, it was 10% at 2 m and everybody at 8 m (quoted in [Sup] from Koshimura and others), joined by straight lines of our own.

## What is left out

All of the following come on top of the model's total:

- **Tsunamis.** The app shows how high they get, when, and how many died in water that deep, but does not add them up. How many get away decides more than the water does.
- **Fallout.** The map marks where staying outdoors is lethal, while actual deaths depend on shelter and escape.
- **City fires.** At Hiroshima, fires burnt out most of the city.
- **Hunger, cold, disease and the loss of hospitals.** After a large impact or nuclear war, these would probably kill more people than every direct effect above.
- **Warning and escape.** Nobody takes cover.

Treat these counts as a rough guide: for any single city they can easily be off by half.

## Sources

- **[R17]** Rumpf, Lewis & Atkinson (2017), *Population vulnerability models for asteroid impact risk assessment*, Meteoritics & Planetary Science 52. [Preprint](https://arxiv.org/abs/1702.05798).
- **[OTA]** US Congress, Office of Technology Assessment (1979), *The Effects of Nuclear War*, [chapter II](https://atomicarchive.com/resources/documents/pdfs/7906.pdf), pages 19 to 32.
- **[GD]** Glasstone & Dolan (1977), *The Effects of Nuclear Weapons*, 3rd edition. [Whole book](https://archive.org/details/effectsofnuclear1977unit).
- **[Fou]** Fouillet and others (2006), *Excess mortality related to the August 2003 heat wave in France*. [Paper](https://inserm.hal.science/inserm-00085314/document).
- **[GHCN]** NOAA, [Global Historical Climatology Network, daily](https://www.ncei.noaa.gov/pub/data/ghcn/daily/).
- **[SH]** Sherwood & Huber (2010), *An adaptability limit to climate change due to heat stress*, PNAS 107. [Paper](https://doi.org/10.1073/pnas.0913352107).
- **[EA]** Engineers Australia, Society of Fire Safety (2014), [practice note](https://www.engineersaustralia.org.au/sites/default/files/2024-01/tenability-criteria-practice-note_0.pdf) on what people can stand in burning buildings.
- **[ISO]** ISO 13571, whose equation for hot air is in [Annex 7A](https://www.scdf.gov.sg/fire-safety-services-listing/cpfprts-2022/table-of-content/chapter-7-mechanical-ventilation-smoke-control-systems/annex-7a---tenable-environment) of the Singapore Civil Defence Force.
- **[Tex]** Texas Department of State Health Services (2021), *February 2021 Winter Storm-Related Deaths*. [Report](https://www.dshs.texas.gov/sites/default/files/news/updates/SMOC_FebWinterStorm_MortalitySurvReport_12-30-21.pdf).
- **[Oym]** [Climate of Oymyakon](http://www.pogodaiklimat.ru/climate/24688.htm), in Russian.
- **[NASA]** *Bioastronautics Data Book* (1973), NASA SP-3006. [Whole book](https://ntrs.nasa.gov/api/citations/19730006364/downloads/19730006364.pdf).
- **[Flood]** Environment Agency (2008), [explanatory note](https://assets.publishing.service.gov.uk/media/602d04a98fa8f5037d371a08/FLOOD_HAZARD_RATINGS_AND_THRESHOLDS_explanatory_note.pdf) on the flood hazard rating of FD2321.
- **[Sup]** Suppasri and others (2016), *An analysis of fatality ratios and the factors that affected human fatalities in the 2011 Great East Japan tsunami*, Frontiers in Built Environment 2, 32. [Paper](https://www.frontiersin.org/journals/built-environment/articles/10.3389/fbuil.2016.00032/full).
- **[HSL]** UK Health and Safety Laboratory (2004), HSL/2004/04. We have the figure for half from [its summary](https://www.fabig.com/external-publications/hse-hsl200404/), and the lower one from papers that cite it.
