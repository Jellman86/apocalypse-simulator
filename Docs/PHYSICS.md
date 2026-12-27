# Physics model

The model approximates how an asteroid interacts with the atmosphere and the crust. It uses published scaling laws, not a fluid or rock simulation, so a full solve takes about 20 microseconds and can follow a slider.

Asteroids of 30 km or more can also be simulated as a fluid. [FLUID.md](FLUID.md) covers that model.

It is for education and exploration. Do not use it for emergency planning.

## Sources

- **Main source:** Collins, Melosh & Marcus (2005), "Earth Impact Effects Program", *Meteoritics & Planetary Science* 40(6), 817-840. Equation numbers in the code refer to this paper.
- **High airbursts:** Collins et al. (2016), as reproduced in Rumpf et al. (2017), [arXiv:1702.05798](https://arxiv.org/abs/1702.05798), Eq. 7.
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
| Air blast | Fits to nuclear test data scaled by the cube root of energy |

For one place these become things you can picture:

- **Shaking** is given as Modified Mercalli intensity (Table 3 of the 2005 paper, with straight lines between its rows), then as ground speed and acceleration from Worden et al. Above intensity 9 there was little data, so stronger shaking is an extrapolation.
- **Heat** is given as the time bare skin takes to blister. The table stops at 12 kW/m². Hotter than that, the time shown is an upper limit.
- **Warming of the air** has a ceiling: the energy of the impact shared out over the whole atmosphere, 5.148 × 10¹⁸ kg.

Crater size, heat and magnitude carry a low, best and high value. The spread comes from the range the 2005 paper gives for the least certain constant in each. It is not a full error analysis.

## Where this differs from the 2005 paper

1. **Eq. 20 is misprinted.** The paper prints `(34 + (l/H)^2) e^(z/H)`. Doing the integral gives `3(4 + (l/H)^2) e^(z/H)`. The code evaluates the exact integral at any altitude, and a test compares it with step-by-step integration.
2. **High airbursts use the authors' later correction.** The 2005 fit gives about 0.2 kPa below Chelyabinsk, which would break almost nothing.
3. **Airburst pressure never fades more slowly than spherical spreading.** The published fit covers scaled burst heights up to 550 m. Beyond that it decays so slowly that Chelyabinsk would break windows about 340 km away. This cap is our own addition.
4. **Blast arrival is integrated from the shock speed** (Eqs. 62-63) instead of assuming the speed of sound throughout.
5. **Small craters keep a near-rim ejecta blanket.** Below 200 Mt the paper stops ejecta at the edge of the fireball, which for Meteor Crater lies inside the crater. The code never stops it closer than two crater radii.

## Validation

`Tests/CoreTests.cpp` checks every row of Table 6 in the 2005 paper that the model covers, along with the paper's worked airburst.

| Event | Model | Reference |
|---|---|---|
| Meteor Crater | 1.18 km wide | 1.2 km (Table 6) |
| Ries | 23.8 km wide | 23.7 km (Table 6) |
| Chicxulub | 186 km wide | 186 km (Table 6) |
| Chelyabinsk burst height | 30.8 km | about 30 km observed |
| Chelyabinsk pressure | 1.9 kPa directly below, 1.1 kPa at 40 km | 3.2 ± 0.6 kPa inferred in the city |

Known mismatches with the paper's own table:

- **Chicxulub overpressure at 200 km:** the table says 77 bar. Eqs. 54 and 57 as printed give 131 bar, although they match the other two impacts. The paper says this regime is overestimated by 2 to 5 times anyway.
- **Ejecta thickness:** Eq. 47 as printed gives about 15% less than the table.

## Not modelled

- Heat and ground shaking from airbursts
- Ablation, so bodies under about 10 m are unreliable
- Separate craters from separate fragments
- Rock strength, so craters under a few hundred metres are unreliable
- Climate effects, injuries, terrain and weather. [DEATHS.md](DEATHS.md) covers how many people are killed
- Air resistance on debris, and heating when debris falls back into the atmosphere (the fluid simulation covers the heating)

Quantities the model does not cover are blank or `null` in exports, never zero.

Sizes above about 50 km are far beyond the data these formulas came from. The program flags them.

## Rings on the map

Every ring is the distance at which the numbers above fall below a published limit. `Zones.cpp` finds it by searching inwards from the far side of the world, so it agrees with the tables and exports by construction.

| Rings | Limits | Source |
|---|---|---|
| Blast | 42.6, 26.8 and 6.9 kPa, and 0.7 kPa for the first broken windows | Table 4 of the 2005 paper; Gi et al. (2018) |
| Heat, formulas | Clothing catches fire at 1 MJ/m², third-degree burns 0.42, second 0.25, first 0.13. These are for 1 Mt and grow with the sixth root of the energy (Eq. 39) | Table 1 of the 2005 paper |
| Heat, simulation | 12, 5 and 2 kW/m², at which bare skin blisters within 11 seconds, 40 seconds and 3 minutes | See [FLUID.md](FLUID.md) |
| Shaking | Mercalli intensity 8, 6 and 4 | Table 3 of the 2005 paper |
| Debris | 1 m, 10 cm and 1 cm deep | Our choice |

- A ring within 2% of a worse one of the same kind is left out, because the two could not be told apart.
- Two pale rings also move across the map: where the air blast and the first shaking are now.
- The number of people comes from a map of where everybody lives, in squares of about 1 km. See [PEOPLE.md](PEOPLE.md).

## How the visuals are calculated

`ImpactCore` calculates every moving or glowing thing on screen. `Source/Impactor` only draws it.

| Visual | Calculation |
|---|---|
| Way in | The asteroid's orbit, followed back from the top of the atmosphere to two Earth radii up. Only Earth's gravity bends it, and Earth's turning is left out |
| Debris sheet | Keplerian orbits launched at 45 degrees (Eqs. 49-52). Each part leaves from the cavity's edge when the edge moves outwards at the matching speed |
| Debris opacity | Rock per square metre (Eq. 47 spread over the sheet) and fragment size (Eq. 53, limited to 1 m) |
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
