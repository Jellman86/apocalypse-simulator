# The town around you

*From your place* shows what is really there: the buildings, streets, woods and water within 1.5 km of you. Then it shows what the disaster does to them.

## Where the town comes from

| What | From |
|---|---|
| Outlines and heights of buildings, streets, railways, woods, lawns and water | [OpenStreetMap](https://www.openstreetmap.org), as map squares from [OpenFreeMap](https://openfreemap.org) in the [OpenMapTiles](https://openmaptiles.org/schema/) format |
| Trees between the houses | As many as the ground is green in NASA's satellite picture (`Content/Data/Trees.bin`, made by `Art/trees.py`) |
| Colours, windows, roofs and parked cars | Drawn. The map has the shape of a house, not its looks. Where it does not know the height, it says 5 m |

`StreetMap` in the physics library reads the squares and cuts the outlines into triangles. `street_tests` checks both, also with files that are cut short or damaged, because they come from the internet.

The squares stay on your computer, so each is loaded only once. The server can see which ones you ask for. Untick **Load satellite pictures and streets** under **About and credits** to stop that.

**Without the map** there is an invented town. That happens without an internet connection, and in places where the map has fewer than 6 m² of floor for each person who lives there, because then most houses are missing from it. The number of invented houses comes from the [map of people](PEOPLE.md), with 2.5 people to a house. Where more people live than fit into low houses, they get taller.

## What brings it down

The model gives the pressure, wind, shaking or ash at your place, and these formulas turn that into a share of the houses or trees:

- **A blast and ordinary houses**: 5% fall at 1.7 psi (12 kPa) and 95% at 5 psi (34 kPa). In the tests in Nevada, wooden houses of two floors were badly damaged but still stood after 1.7 psi, and were destroyed at 5 psi **[B53]**, **[GD, chapter V]**. The two percentages are our own reading of that.
- **A blast and big buildings** (over 12 m high or 900 m² wide): 5% at 42.6 kPa, where brick buildings of several floors collapse **[C05, Table 4]**, and 95% at 20 psi (138 kPa), where concrete ones do. The percentages are again ours.
- **Wind and trees**: 30% are blown over at 40 m/s and 90% at 62 m/s **[C05, Table 4]**.
- **Ash and roofs**: the curve of **[R17, Eq. 34]**, without the share of people that it kills.
- **Shaking and houses**: the share of people killed ([QUAKES.md](QUAKES.md)) divided by 10%. When a brick house with wooden floors collapses, 9 to 12% of the people in it die **[SP]**. In other kinds of house it is 2 to 60%, so this is only a rough guide.

A blast runs along the ground and reaches one house after the other. Its speed comes from its pressure **[GD, Eq. 3.55.1]**. In an earthquake the houses fall one by one for as long as the strong shaking lasts.

**The fireball** lights the town like a second sun. How bright it is and how it fades come from the model. The picture gets darker at the same time, as in a camera, but only for part of it. How much is our own choice.

**Lit windows** in a storm from the Sun go out where it pulls on power lines as hard as it did in Quebec in 1989, for the nine hours that it took there. Whether that would really happen depends on the grid, so read it as an illustration.

Everything else is drawn: which houses fall, how they fall, and that big ones sink into a heap. Fires are left out, though at Hiroshima they burnt out most of the city.

## Sources

- **[B53]** Byrnes (1953), *Effects of an Atomic Explosion on Two Typical Two-Story-and-Basement Wood-Frame Houses*, report WT-792, [summary at OSTI](https://www.osti.gov/biblio/4647726).
- **[C05]** Collins, Melosh & Marcus (2005), *Earth Impact Effects Program*, Meteoritics & Planetary Science 40, [doi:10.1111/j.1945-5100.2005.tb00157.x](https://doi.org/10.1111/j.1945-5100.2005.tb00157.x).
- **[GD]** Glasstone & Dolan (1977), *The Effects of Nuclear Weapons*, 3rd edition. [Whole book](https://archive.org/details/effectsofnuclear1977unit).
- **[R17]** Rumpf, Lewis & Atkinson (2017), *Population vulnerability models for asteroid impact risk assessment*, Meteoritics & Planetary Science 52. [Preprint](https://arxiv.org/abs/1702.05798).
- **[SP]** So & Pomonis (2012), *Derivation of globally applicable casualty rates for use in earthquake loss estimation models*, 15th World Conference on Earthquake Engineering, [paper 1164](https://www.iitk.ac.in/nicee/wcee/article/WCEE2012_1164.pdf).
