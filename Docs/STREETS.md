# The town around you

*From your place* shows what is really there: the buildings, streets, woods and water within 2.2 km of you. **Close up** shows the same around the place where a bomb or an asteroid comes down. Then the view shows what the disaster does to them.

Further out come the main streets and the buildings that look largest from the middle, fewer and fewer with the distance. How far that goes depends on the machine: 3.6 km on a tablet, 5 km on a laptop and 7 km on a computer with a large graphics card. Phones stop at 2.2 km. Beyond 57 degrees north or south it goes less far, because the squares of the map get smaller there and it would take hundreds of them: 4.4 km at 70 degrees. Towards that edge, streets, water and houses take on the colours that the place has in the satellite picture, so there is no line where the town ends.

## Where the town comes from

| What | From |
|---|---|
| Outlines and heights of buildings, streets, railways, woods, lawns and water | [OpenStreetMap](https://www.openstreetmap.org), fetched as map squares from [OpenFreeMap](https://openfreemap.org) in [OpenMapTiles](https://openmaptiles.org/schema/) format |
| Trees between the houses | Placed based on how green the ground is in NASA's satellite picture (`Content/Data/Trees.bin`, made by `Art/trees.py`) |
| Colours, windows, shops, balconies, roofs, chimneys, parked cars, the trees along streets and the shapes and colours of all trees | Drawn. Six kinds of tree are grown twig by twig in [Blender](https://www.blender.org) (`Art/forest.py`). The map has the shape of a house, not its looks. Where it does not know the height, it says 5 m |
| Waves on the sea and on a flood | As a wind of 5 m/s (18 km/h) makes them on the open sea. Those from 23 m to 40 cm long are drawn one by one, with the lengths and heights of [Pierson & Moskowitz 1964](https://doi.org/10.1029/JZ069i024p05181). They are about half a metre high. All of them together have the slope that Cox & Munk (1954, *J. Opt. Soc. Am.* 44, 838) measured from the glitter of the Sun. The wind and its direction are made up, and a real flood between houses is calmer |

`StreetMap` in the physics library reads these squares and cuts building outlines into triangles. `street_tests` tests both steps, including cut-off or damaged files since they come over the internet.

The squares stay on your computer, so each is loaded only once. The server can see which ones you ask for. Untick **Load satellite pictures, hills and streets** under **About and credits** to stop that. [More on your privacy](PRIVACY.md).

**Without the map** the app builds an invented town. That happens offline, and in places where the map has fewer than 6 m² of floor for each person who lives there, because most houses are missing from it. The number of invented houses comes from the [map of people](PEOPLE.md), with 2.5 people to a house. Where more people live than fit into low houses, the buildings get taller.

## What brings it down

The physics model supplies blast pressure, wind, shaking or ash at your place, and the rules below turn those into the share of buildings or trees destroyed:

- **A blast and ordinary houses**: 5% collapse at 1.7 psi (12 kPa) and 95% at 5 psi (34 kPa). In Nevada tests, two-storey wooden houses suffered heavy damage yet stayed standing at 1.7 psi and collapsed at 5 psi **[B53]**, **[GD, chapter V]**. The two percentages are our own reading of those tests.
- **A blast and big buildings** (over 12 m tall or 900 m² wide): 5% collapse at 42.6 kPa (where multi-storey brick buildings fail **[C05, Table 4]**) and 95% at 20 psi (138 kPa, where concrete buildings fail). Both percentages are again ours.
- **A blast and windows**: 5% break at 0.7 kPa and 95% at 6.9 kPa (1 psi). Large and small panes typically shatter at 0.5 to 1 psi **[GD, Table 5.145]**, with single panes breaking well before that. The percentages are ours.
- **Wind and trees**: 30% blow down at 40 m/s and 90% at 62 m/s **[C05, Table 4]**.
- **Ash and roofs**: the curve of **[R17, Eq. 34]**, without the share of people that it kills.
- **Shaking and houses**: the share of people killed ([QUAKES.md](QUAKES.md)) divided by 10%. When a brick house with wooden floors collapses, 9 to 12% of the people in it die **[SP]**. In other kinds of house it is 2 to 60%, so this is only a rough guide.

A blast runs along the ground and reaches one house after the other. Its speed comes from its pressure **[GD, Eq. 3.55.1]**. In an earthquake the houses fall one by one for as long as the strong shaking lasts.

**The fireball** lights the town like a second sun. How bright it is and how it fades come from the model. The rest of the picture gets darker at the same time, as in a camera, by an amount we chose.

**An asteroid that bursts in the air** lights the town too and leaves a trail ([PHYSICS.md](PHYSICS.md#the-light-and-the-trail-of-an-asteroid)).

**Fires** burn where the heat was enough to set houses alight, in the share of them that the model gives. When they burn is taken from Hiroshima, where the single fires had grown into one after about 20 minutes, the wind that they made was strongest after two to three hours, and it had died down after about six **[GD, 7.71]**. How the smoke looks is worked out from what burns:

- Each square metre of home floor holds 780 MJ of fuel (Eurocode 1, [EN 1991-1-2](https://ojs.cvut.cz/ojs/index.php/asfe/article/view/3286/3056), Table E.4). Setting burn time to two and a half hours is our own choice.
- 2% of what burns becomes soot, as [Toon et al. 2007](https://acp.copernicus.org/articles/7/1973/2007/) give for cities in Table 13. For the [nuclear winter](WINTER.md) we take the 1.6% of their Table 9. One kilogram of soot takes away the light of 8,700 m² ([Mulholland & Croarkin 2000](https://doi.org/10.1002/1099-1018(200009/10)24:5%3C227::AID-FAM742%3E3.0.CO;2-9)).
- The heat lifts the smoke and the wind bends it over: [Briggs's formula](https://repository.library.noaa.gov/view/noaa/33598/noaa_33598_DS1.pdf).

Only 16 to 90 of the fires are drawn, depending on the device, most of them where you look.

**Lit windows** in a solar storm go out where the storm pulls on power lines as hard as in Quebec in 1989, for the nine hours that outage lasted. Whether the lights would really go out depends on the local grid, so treat this as an example.

**Only drawn**, with nothing worked out behind it: which houses fall and how, that big ones sink into a heap, the dust and the holes in walls that still stand (more of them the closer the house came to falling), which rooms burn, the shape of the flames, and the billows in smoke and dust. Looking out, you stand on a roof or a hill nearby with a clear view, not in the street.

## Sources

- **[B53]** Byrnes (1953), *Effects of an Atomic Explosion on Two Typical Two-Story-and-Basement Wood-Frame Houses*, report WT-792, [summary at OSTI](https://www.osti.gov/biblio/4647726).
- **[C05]** Collins, Melosh & Marcus (2005), *Earth Impact Effects Program*, Meteoritics & Planetary Science 40, [doi:10.1111/j.1945-5100.2005.tb00157.x](https://doi.org/10.1111/j.1945-5100.2005.tb00157.x).
- **[GD]** Glasstone & Dolan (1977), *The Effects of Nuclear Weapons*, 3rd edition. [Whole book](https://archive.org/details/effectsofnuclear1977unit).
- **[R17]** Rumpf, Lewis & Atkinson (2017), *Population vulnerability models for asteroid impact risk assessment*, Meteoritics & Planetary Science 52. [Preprint](https://arxiv.org/abs/1702.05798).
- **[SP]** So & Pomonis (2012), *Derivation of globally applicable casualty rates for use in earthquake loss estimation models*, 15th World Conference on Earthquake Engineering, [paper 1164](https://www.iitk.ac.in/nicee/wcee/article/WCEE2012_1164.pdf).
