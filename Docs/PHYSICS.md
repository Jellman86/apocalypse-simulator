# Physics model

The model approximates how an asteroid interacts with the atmosphere and the crust. It starts from published scaling laws. They take about 20 microseconds, so they can follow a slider.

Two things are then simulated in the background and replace the formulas when they are ready:

- the [air blast](#the-air-blast) of an asteroid that bursts in the air
- the [hot sky](#debris-heats-the-sky) after a large impact, when the debris falls back

Asteroids of 10 km or more can also have the rock itself simulated. [FLUID.md](FLUID.md) covers that model.

It is for education and exploration. Do not use it for emergency planning.

## Sources

- **Main source:** Collins, Melosh & Marcus (2005), "Earth Impact Effects Program", *Meteoritics & Planetary Science* 40(6), 817-840. Equation numbers in the code refer to this paper.
- **Air blast:** Glazachev et al. (2021), "Shock wave effects from impacts of cosmic objects with diameters from 20 m to 3 km", *Izvestiya, Physics of the Solid Earth* 57, 698-709, [doi:10.1134/S1069351321050050](https://doi.org/10.1134/S1069351321050050). Fits to their own simulations of the air.
- **How often impacts happen:** Nesvorný et al. (2024), [arXiv:2404.18805](https://arxiv.org/abs/2404.18805), Table 5, for 100 m to 1 km, and Nesvorný et al. (2021), [arXiv:2107.03458](https://arxiv.org/abs/2107.03458), above that. Below, flashes seen by satellites: Brown et al. (2002, 2013).
- **Window breakage:** Gi, Brown & Aftosmis (2018), [arXiv:1802.07299](https://arxiv.org/abs/1802.07299).
- **Chelyabinsk pressure:** Brown et al. (2013), *Nature* 503, 238-241.
- **Ground motion:** Worden et al. (2012), *Bulletin of the Seismological Society of America* 102(1), 204-221.
- **Burns:** FEMA, US DOT & US EPA (1988), *Handbook of Chemical Hazard Analysis Procedures*, as given by [NOAA](https://response.restoration.noaa.gov/node/370).
- **Typical densities and speeds:** the [Earth Impact Effects Program](https://impact.ese.ic.ac.uk/ImpactEarth) website.

## What is modelled

| Stage | Method |
|---|---|
| Entry | Drag in an exponential atmosphere, breakup where ram pressure exceeds strength, then "pancake" spreading |
| Outcome | Airburst if the debris spreads to 7 diameters above ground, otherwise a crater |
| Crater | Gravity-regime scaling for the transient crater, then collapse to a simple or complex crater |
| Fireball | Radius, duration and heat at a distance, hidden progressively by Earth's curvature |
| Shaking | Seismic magnitude and its decay with distance |
| Ejecta | Thickness, fragment size and ballistic arrival time |
| Air blast | Bursts in the air: a simulation in three dimensions. Everything else, and until that is ready: an oval that depends on the height, energy, size, density and angle |
| Hot sky | Falling debris warms the air and glows, from 200 Mt at the ground upwards |

For one place these become things you can picture:

- **Shaking** is given as Modified Mercalli intensity (Table 3 of the 2005 paper, with straight lines between its rows), then as ground speed and acceleration from Worden et al. Above intensity 9 there was little data, so stronger shaking is an extrapolation.
- **Heat** is given as the time bare skin takes to blister. The table stops at 12 kW/m². Hotter than that, the time shown is an upper limit. Up to 2.5 kW/m² skin does not blister at all ([DEATHS.md](DEATHS.md) has the source). The table does not know that, so just above it we make the times longer: by half at 3 kW/m², and by 6% at 4.
- **Warming of the air** has a ceiling: the energy of the impact shared out over the whole atmosphere, 5.148 × 10¹⁸ kg.

Crater size, heat and magnitude carry a low, best and high value. The spread comes from the range the 2005 paper gives for the least certain constant in each. It is not a full error analysis.

## Where this differs from the 2005 paper

1. **Eq. 20 is misprinted.** The paper prints `(34 + (l/H)^2) e^(z/H)`. Doing the integral gives `3(4 + (l/H)^2) e^(z/H)`. The code evaluates the exact integral at any altitude, and a test compares it with step-by-step integration.
2. **The air blast comes from newer work.** The 2005 paper treats an asteroid as a nuclear bomb. For impacts that reached about four times too far, for Chelyabinsk it was three times too weak, and between 40 and 120 m the answer jumped up and down with tiny changes in size. The next section says what replaced it.
3. **How often impacts happen** comes from counts of asteroids made since. The 2005 formula has those of 50 to 300 m hitting three to six times too often. An energy is turned into a size with 2,600 kg/m³ and 20 km/s.
4. **Blast arrival is integrated from the shock speed** (Eqs. 62-63) instead of assuming the speed of sound throughout. It runs in a straight line from the height of the blast, or along the ground from a crater.
5. **Small craters keep a near-rim ejecta blanket.** Below 200 Mt the paper stops ejecta at the edge of the fireball, which for Meteor Crater lies inside the crater. The code never stops it closer than two crater radii.

## The air blast

An asteroid does not go off at one point. It gives its energy to the air along a slanting path. So the blast on the ground is not a circle, and for some bursts the area of fallen trees has the shape of a butterfly, as at Tunguska.

### Bursts in the air are simulated

`Blast.cpp` puts the energy into a box of still air and lets the shock spread, reach the ground and bounce off it. Nobody tells it what shape the damage should have. The butterfly comes out by itself.

1. **The way in.** The entry model says how much speed the asteroid loses in every 100 m of height. That much energy and push goes into the air there, at the moment it flies past. 17% leaves as light, as measured at Chelyabinsk ([Brown et al. 2013](https://doi.org/10.1038/nature12741)).
2. **The air.** `Shock.cpp` solves the Euler equations for a gas under gravity in three dimensions, with the density and pressure of the US Standard Atmosphere of 1976. Only parts that something has reached are worked on. The two sides of the path are the same, so only one is simulated.
3. **The ground.** Each cell on the ground records the pressure. A grid blunts the sharp front of a shock, so the peak is worked out from the push it gave and how long it lasted, with the shape of blast waves in Kinney & Graham (1985).
4. **Further out** than about 2.5 times the size of the explosion, the wave dies down as weak shocks do (Landau 1945).

A rough run comes first, then a finer one that takes from a few seconds to a few minutes. `Tests/BlastTests.cpp` compares the solver with Brode's explosion of 1955 (within 12%) and checks that the energy is kept, that still air stays still, and that a burst from straight above makes a circle.

What limits it:

- **The ground is flat** and the forest or town on it does nothing to the wave.
- **Size of the cells.** Near the middle the peak still rises with finer cells. For Tunguska, cells of half the size change the area of felled forest by 5% and the reach of broken windows by 18%.
- **Asteroids that reach the ground** still use the formula below, because their blast also comes from the crater.

`./out/impactor --preset tunguska --simulate` prints the numbers. `./out/blast_probe` compares simulation and formula and draws a picture.

### The formula

Glazachev et al. ran many simulations of the air and fitted a formula to them. We use it for asteroids that reach the ground, and for the others until the simulation is ready:

- **Height** from which the blast seems to come: Eq. 1.
- **Strength**, and how it fades with distance: Eq. 6.
- **Shape**: Eqs. 9 to 11 for bursts in the air and 12 to 14 for impacts.

`Simulation::overpressureAt` takes a direction from the path. Without one it gives the average, a circle that covers as much ground.

**Two misprints.**

- Eq. 1 is printed with an air density of 1,290 kg/m³. With 1.29 it gives the heights of the paper's own figures.
- Eq. 9 is printed with a minus sign. That would make the ovals narrower to the sides, while the paper's own figures show them wider. With a plus we get ten points of the paper's Fig. 4 within 2.5%, which `Tests/CoreTests.cpp` checks.

**What we added:**

- The paper calls bursts below 5 to 7 km neither airbursts nor impacts. We go from one shape to the other in a straight line between 0 and 6 km.
- The formulas do not give a circle for something falling straight down, as the authors say themselves. We ease them into one over the last 15 degrees.
- The paper covers comets and stones of 20 m to 3 km coming in at 15 degrees or more. Outside that, the shape is kept as it was at the edge.
- It has no iron. For anything that reaches the ground, what is left of its energy makes a blast of its own there. At each place the stronger of the two counts.

## The light and the trail of an asteroid

*For the picture only.* The tables say nothing about burns from an asteroid that bursts in the air.

- **How much light:** of the energy *E* of a fireball, the part *E₀* leaves as light, with E = 8.2508 E₀^0.885 in kilotons ([Brown et al. 2002](https://www.nature.com/articles/nature01238), as [quoted by NASA](https://cneos.jpl.nasa.gov/fireballs/intro.html)). That comes from fireballs of up to some kilotons. Larger ones get no more than a third, which is what a nuclear explosion sends out as heat.
- **When:** in step with the energy that the asteroid loses to the air at that moment. After the burst the rest of it goes over the same stretch of air as at the moment of the burst.
- **The trail:** air that takes up the rest of the heat grows until it has the pressure of the air around it, by (γ − 1)/γ · E/p for each metre. The asteroid's dust is spread along it in the same way as the energy.

Chelyabinsk comes out with 5.2 × 10¹⁴ J of light, 37% more than the 3.75 × 10¹⁴ J that satellites [measured](https://ssd-api.jpl.nasa.gov/doc/fireball.html). At its brightest it gives 19 times as much light as the Sun, to somebody straight below. Its trail is 3 km wide and reaches down to 11 km.

**A boom** is only mentioned from 20 Pa up, since a slow pressure wave below that is felt by instruments and not by people. With the formulas Tunguska is heard out to 1,200 km, and they decide this even where the blast was simulated in 3D. That finds more pressure far away, 36 Pa at 2,400 km, in waves that last for minutes and are too deep for ears. In 1908 it was heard [some 1,000 to 1,200 km away](https://arxiv.org/abs/2206.13930).

## Debris heats the sky

After a large impact, rock thrown out of the crater falls back into the atmosphere all over the world. It glows on the way down, heats the ground below and warms the air. For asteroids too small for the fluid simulation, `Reentry.cpp` works this out:

- **How much falls where:** the debris blanket of the 2005 paper (Eq. 47), wrapped around the globe.
- **How fast, and when:** orbits launched at 45 degrees, like the paper's (Eqs. 49-52), in a form that also holds beyond a quarter of the way round the world. The debris for one place is spread over half to one and a half times its flight time. That spread is our assumption.
- **What it does to the sky and the air:** the same model of the atmosphere that the [fluid simulation](FLUID.md) uses.

The paper stops debris below 200 Mt at the ground, because the atmosphere holds it in. So does this. Nothing smaller than about 1 km warms the whole world noticeably: a 1.5 km stone raises the average by 0.01 °C, and one like Chicxulub's by 2.6 °C.

**On the far side of the Earth** it is less reliable. Everything here is the same in all directions around the impact, so debris and waves from all sides meet at one point opposite it, and the last 1,000 km or so before that point come out too hot. The turning Earth would spread them out.

**What "air temperature" leaves out:** the direct heat of the blast and the fireball near the crater, fires, and everything after the first day. Dust and soot then block the sun for years, and it becomes much colder: [the years after an asteroid](DARK.md).

## Validation

`Tests/CoreTests.cpp` checks the rows of Table 6 in the 2005 paper that the model still takes from it. [EVIDENCE.md](EVIDENCE.md) compares the model with real events and other studies.

| Event | Model | Reference |
|---|---|---|
| Meteor Crater | 1.18 km wide | 1.2 km (Table 6) |
| Ries | 23.8 km wide | 23.7 km (Table 6) |
| Chicxulub | 186 km wide | 186 km (Table 6) |
| Chelyabinsk burst height | 30.8 km | about 30 km observed |
| Chelyabinsk pressure | 2.4 kPa in the city, 40 km to the side | 3.2 ± 0.6 kPa inferred in the city |

Known mismatch with the paper's own table: for the thickness of ejecta, Eq. 47 as printed gives about 15% less.

## Not modelled

- Burns and ground shaking from airbursts
- Ablation, so bodies under about 10 m are unreliable
- The blast of the flight itself, for asteroids that reach the ground, except through the formula above
- Separate craters from separate fragments
- Rock strength, so craters under a few hundred metres are unreliable
- Climate effects, injuries, terrain and weather. [DEATHS.md](DEATHS.md) covers how many people are killed
- Air resistance on debris

Quantities the model does not cover are blank or `null` in exports, never zero.

Sizes above about 50 km are far beyond the data these formulas came from. The program flags them.

## Rings on the map

Every ring is the distance at which the numbers above fall below a published limit. Blast rings are ovals, and their two numbers are the shortest and the longest reach. `Zones.cpp` finds it by searching inwards from the far side of the world, so it agrees with the tables and exports by construction.

| Rings | Limits | Source |
|---|---|---|
| Blast | 42.6, 26.8 and 6.9 kPa, and 0.7 kPa for the first broken windows | Table 4 of the 2005 paper; Gi et al. (2018) |
| Heat, formulas | Clothing catches fire at 1 MJ/m², third-degree burns 0.42, second 0.25, first 0.13. These are for 1 Mt and grow with the sixth root of the energy (Eq. 39) | Table 1 of the 2005 paper |
| Heat from the sky | 12, 5 and 3 kW/m², at which bare skin blisters within 11 seconds, 40 seconds and about 2 minutes | See [FLUID.md](FLUID.md) |
| Shaking | Mercalli intensity 8, 6 and 4, each to the nearest whole number as on the maps of the USGS, so from 7.5, 5.5 and 3.5 up | Table 3 of the 2005 paper |
| Debris | 1 m, 10 cm and 1 cm deep | Our choice |

- A ring within 2% of a worse one of the same kind is left out, because the two could not be told apart.
- Two pale rings also move across the map: where the air blast and the first shaking are now.
- The number of people comes from a map of where everybody lives, in squares of about 1 km. See [PEOPLE.md](PEOPLE.md).

## What things are compared with

| Shown | Value | From |
|---|---|---|
| Eiffel Tower | 330 m high, 125 m wide at the foot | [Wikipedia](https://en.wikipedia.org/wiki/Eiffel_Tower) |
| Mount Everest | 8,849 m above the sea | [measured by China and Nepal in 2020](https://en.wikipedia.org/wiki/Mount_Everest) |
| Moon | 3,474.8 km across | [NASA](https://nssdc.gsfc.nasa.gov/planetary/factsheet/moonfact.html), twice the mean radius |
| A person, a bus | 1.7 m; 4.4 m high and 11 m long | round numbers of ours |
| An hour of sunlight | 150,000 Mt of TNT: 1361 W/m² on a disc the size of the Earth, for 3600 s | [Kopp & Lean 2011](https://doi.org/10.1029/2010GL045777) |
| Hiroshima, Tsar Bomba | 16 kt, 50 Mt | [NUCLEAR.md](NUCLEAR.md) |

Everything in such a drawing has the same scale. Mountains are drawn from sea level, which is not how one sees them from their own foot.

The figure of a hundred people shows the share of those at the user's place who die on the first day, the same number as in the sentence above it. It is rounded to whole people. Under half a person it is left out, and only the sentence says how few it is.

## How the visuals are calculated

`ImpactCore` calculates every moving or glowing thing on screen. `Source/Impactor` only draws it.

| Visual | Calculation |
|---|---|
| Way in | The asteroid's orbit, followed back from the top of the atmosphere to two Earth radii up. Only Earth's gravity bends it, and Earth's turning is left out |
| Debris sheet | Keplerian orbits launched at 45 degrees (Eqs. 49-52). Each part leaves from the cavity's edge when the edge moves outwards at the matching speed |
| Debris opacity | Rock per square metre (Eq. 47 spread over the sheet) and fragment size (Eq. 53, limited to 1 m) |
| Debris, lit | By the Sun, and by the fireball as bright as it is drawn, less with the square of the distance |
| Debris glow | Rock that left while the cavity was smaller than the melt volume (Eq. 30) starts at 2000 K, then cools by radiation |
| Crater floor glow | Melt skin where heat conducted from below balances radiation |
| Collapse of large craters | The crust as a damped fluid: the cavity is split into gravity waves with frequency sqrt(g k) |
| Fireball | Eqs. 32-35: a 3000 K ball that fades as its heat is spent |
| Blast shell | Density jump across the shock, thinning with altitude at the 8 km scale height |
| Burnt ground | Where the heat delivered so far passes the threshold for dry foliage (Table 1) |
| Debris cover | Deposit thickness (Eq. 47) |

Assumptions of our own, not from a source: the 2000 K starting temperature of melt, cavity growth as time^0.36, opening time equal to free fall over the cavity depth, the strength of the wave damping, the shape of the crater between its calculated depth, rim and width, and the size of the central peak.

Choices about display only:

- Glow colours follow Planck's law, but brightness is compressed, because the true range is billions to one.
- The fireball is drawn see-through. A real one would hide the crater.
- Small asteroids get a marker so they can be seen from a distance.
- The colours of waves on the sea stand for heights from the [tsunami model](SEA.md). The light on their slopes is drawn, because real ones are far too flat to see from space.
- Clouds, streaks in the debris, ground texture, and the asteroid's shape and colour are decoration.
- Time slows down for the impact and speeds up afterwards, until you choose a speed yourself. The speed is always shown.
