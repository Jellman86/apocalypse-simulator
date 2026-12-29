# Nuclear explosion model

The model answers "what would happen to me ten miles away?" for a chosen yield, place and burst height. It covers effects on people and places only. It says nothing about how weapons work.

It uses published fits and charts, not a simulation. A full solve takes about 10 to 20 microseconds and one place about 1 to 2, so it can follow a slider.

It is for education and exploration. Do not use it for emergency planning.

## Sources

- **[GD]** Glasstone & Dolan (1977), *The Effects of Nuclear Weapons*, 3rd edition. [Whole book](https://archive.org/details/effectsofnuclear1977unit).
- **[B87]** Brode (1987), *Airblast from Nuclear Bursts: Analytic Approximations*, Pacific-Sierra Research Report 1419-3. [Report](https://archive.org/details/airblastfromnucl00brod).
- **[H80]** Hanifen (1980), *Documentation and Analysis of the WSEG-10 Fallout Prediction Model*, AFIT/GNE/PH/80M-2. [Thesis](https://archive.org/details/DTIC_ADA083515).
- **[N77]** Norment (1977), *Validation and Refinement of the DELFIC Cloud Rise Module*, DNA 4320F. [Report](https://archive.org/details/DTIC_ADA047372).

Used only to check the model, or for the presets:

- **[MED]** Manhattan Engineer District (1946), *The Atomic Bombings of Hiroshima and Nagasaki*. [Text](https://www.gutenberg.org/ebooks/685).
- **[RERF]** Radiation Effects Research Foundation, [gamma dose by distance](https://www.rerf.or.jp/en/glossary/kermat4-en).
- **[DS02]** *Reassessment of the Atomic Bomb Radiation Dosimetry*, [summary](https://www.rerf.or.jp/library/scidata/scids/ds02/pdf/executive-summary/executive-summary.pdf) and [chapter 1](https://www.rerf.or.jp/library/scidata/scids/ds02/pdf/chapter01/cha01-p42-61.pdf).
- **[DNA84]** The Defense Nuclear Agency's 1 kt free-air standard, as in its computer program BLAST of 1984. We have it from the [source code of the glasstone library](https://github.com/GOFAI/glasstone/blob/master/glasstone/overpressure.py), which also has the chart for a ground burst from **[USSR87]**, *Yadernoye oruzhiye: posobiye dlya ofitserov* (1987).
- **[DESR]** US Department of Defense, [*Explosives Safety Regulation* 6055.09](https://denix.osd.mil/ddes/denix-files/sites/32/2021/08/DESR-6055.09-Edition1.pdf), distances to buildings and roads.
- **[FAS]** Federation of American Scientists, *United States nuclear forces, 2026*, [Table 1](https://thebulletin.org/wp-content/uploads/2026/03/rbul%5Fa%5F2633029%5Ft0001.pdf).

## Where each number comes from

"Read off" means we measured the printed curve on a scan. Reading errors are 1 to 3%.

| Quantity | Origin |
|---|---|
| Peak overpressure, down to 1 psi | [B87] Eq. 62. Includes the Mach stem |
| Peak overpressure below 1 psi | [B87] Eq. 33 with twice the energy, joined on by us (see below) |
| Dynamic pressure | [B87] Eq. 64, then [GD] Eq. 3.55.1 below 1 psi |
| Wind behind the front | [GD] Sec. 3.55 |
| Blast arrival and duration | [B87] Eq. 63 |
| Structural damage | `blastDamage` from the asteroid model |
| Fireball radius at its largest | Through 763 ft at 20 kt ([GD] Fig. 2.121) and 2,850 ft at 1 Mt (Sec. 2.05). On the ground as for twice the yield (Sec. 2.127) |
| Fireball growth | Read off [GD] Fig. 2.121 |
| Fireball temperature | Read off [GD] Fig. 2.123 |
| Time of the flash | [B87] Eqs. 76 and 91; above 15,000 ft [GD] Sec. 7.85 |
| Heat against time | [B87] Eqs. 75 and 78, with 80% by ten peak times ([GD] Sec. 7.86) |
| Share of the yield sent as heat | [GD] Tables 7.88 and 7.101 |
| Heat at a distance | [GD] Eq. 7.96.1 |
| Loss in haze | Read off [GD] Fig. 7.98 |
| Burns to bare skin | Read off [GD] Fig. 12.65, for an even chance of a burn |
| Things that catch fire | [GD] Tables 7.35 and 7.40 |
| Neutron dose | Read off [GD] Figs. 8.123a and b; bursts near the ground Sec. 8.124 |
| Gamma dose | Read off [GD] Figs. 8.127a and b, 8.130a and b, 8.132 |
| Health effects | [GD] Table 12.108, Secs. 8.31 and 12.219 |
| Crater | Read off [GD] Figs. 6.72a and b; vanishes at the height in Sec. 2.21 |
| Cloud top and base | Up to 100 kt [N77] Eqs. 13 and 14; from 1 Mt read off [GD] Fig. 9.96 |
| Cloud radius | Read off [GD] Fig. 2.16 |
| Cloud's climb | [GD] Table 2.12 |
| Highest burst with heavy local fallout | [GD] Eq. 2.128.1, good to 30% |
| Fallout rate and arrival | [H80] Eqs. 1 to 26 |
| Fallout decay | time^-1.2, [GD] Sec. 9.146 |

Best burst height: `furthestReachBurstHeight` searches for the height at which a pressure reaches furthest. It is offered as the worst case for people on the ground.

## Choices of our own

No source gives these. They fill gaps between sources.

1. **Pressure below 1 psi.** Eq. 62 goes wrong there. We continue with the curve of a burst on the ground. What the burst height gained or lost at 1 psi fades as 1/distance.
2. **Haze.** Fig. 7.98 is a family of curves, one for each burst height. A haze layer that thins out exponentially over 6,200 ft puts all of them on one curve, within 3% in distance. For other visibilities the path is scaled by 12 miles over the visibility, the form of [B87] Eq. 86.
3. **Heat near the ground.** Table 7.101 follows a straight line in burst height over yield^(1/3), within 0.03.
4. **Between ground and air bursts** the fireball's size and flash time change in a straight line. The source gives only the ends.
5. **Fission share.** All of the yield up to 20 kt, half from 100 kt, blended between. [GD] uses half for large yields. The user can set it.
6. **Neutrons and gamma rays.** [GD] gives a lower and an upper curve for fission. We take the middle. Between full and half fission we blend the two sets of figures. For high bursts the thinner air on the way is allowed for.
7. **The cloud climbs in the same time at every yield.** Table 2.12 is for 1 Mt only.
8. **Clouds between 100 kt and 1 Mt** are blended from one source to the other. [N77] counts heights from the burst and [GD] from the ground, so that is blended too. [N77] has only three tests above 200 kt, all of them lower than its fit.
9. **Crosswind shear** defaults to 0.2 knots per 1000 ft. [H80] calls 0.1 to 0.6 typical.
10. **A roentgen** is counted as 0.01 Gy.

## Misprint in a source

[H80] Eq. 26, the arrival time, is printed with a square in the wrong place. The thesis's own program listing (page 70) has it right, and we follow that. The listing (page 69) also limits one term of the cloud's sideways growth to a factor of 4, which Eq. 9 does not show.

## Validation

`Tests/NuclearTests.cpp` checks every row of these tables, with the error we found as the limit. No constant was changed to improve a result.

### Blast

| Check | Model | Reference | Error |
|---|---|---|---|
| 125 kt at 5,500 ft, reach of 4 psi | 12,660 ft | 13,000 ft [GD] | -3% |
| 125 kt, best height for 4 psi | 5,050 ft | 5,500 ft [GD] | -8% |
| 80 kt at 860 ft, reach of 1000 psi | 468 ft | 475 ft [GD] | -1% |
| 160 kt at 3,000 ft, dynamic pressure at 6,000 ft | 3.3 psi | 3 psi [GD] | +11% |
| 160 kt at 3,000 ft, duration at 4,000 ft | 1.14 s | 1.0 s [GD] | +13% |
| 1 Mt at 5,000 ft, arrival at 10 miles | 40.9 s | 40 s [GD] | +2% |
| Wind at 2 to 50 psi | | [GD] Table 3.07 | 1% |
| 1 kt at the best height, reach of 15, 10, 4, 2, 1 psi | 1,021, 1,341, 2,553, 4,264, 7,568 ft | 1,180, 1,430, 2,600, 4,200, 7,030 ft, Fig. 3.73c | -13, -6, -2, +2, +8% |
| 1 kt on the ground, reach of 15, 10, 4, 2 psi | 836, 1,030, 1,750, 2,802 ft | 790, 1,060, 1,650, 2,550 ft, Fig. 3.73c | +6, -3, +6, +10% |
| 1 kt on the ground, reach of 1 psi | 4,677 ft | 3,820 ft, Fig. 3.73c | **+22%**, but see below |
| 1 kt on the ground, pressure from 15 to 0.5 psi | | standard explosion of [DNA84] | within 5% |
| 1 kt on the ground, reach of 3.5, 2.3, 1.7, 0.9 psi | 1,907, 2,537, 3,153, 5,079 ft | 1,859, 2,479, 3,099, 5,165 ft [DESR], for 0.5 kt of TNT | +3, +2, +2, -2% |
| 1 kt on the ground, reach of 10, 5, 2, 1 psi | 1,030, 1,525, 2,802, 4,677 ft | 1,137, 1,651, 2,955, 4,990 ft [USSR87] | -9, -8, -5, -6% |

### Heat

| Check | Model | Reference | Error |
|---|---|---|---|
| Distance for 3 to 50 cal/cm², 1 to 100 kt | | [GD] Fig. 7.42 | -4 to +5% |
| The same, 1 Mt | 7.9 miles for 8 cal/cm² | 7.3 miles | +5 to +8% |
| The same, 10 Mt | 18.5 miles for 8 cal/cm² | 15.6 miles | **+10 to +19%** |
| 500 kt, heat sent after 1 s | 39% | 40% [GD] | -3% |
| 500 kt, power after 1 s, over the peak | 0.70 | 0.59 [GD] | +19% |

### Prompt radiation

| Check | Model | Reference | Error |
|---|---|---|---|
| 1 Mt, half fission, 4,000 yards, neutrons | 0.12 rad | 0.12 rad [GD] | 0% |
| The same, all radiation | 9.3 rad | 8.3 rad [GD] | +12% |
| 20 kt on the ground, 1,000 yards, gamma | 4,020 rad | 3,675 rad [GD] | +9% |

### Hiroshima and Nagasaki

| Check | Model | Reference | Error |
|---|---|---|---|
| Hiroshima, brick buildings collapse (42.6 kPa) | 4,690 ft | 4,400 ft [MED] | +7% |
| Nagasaki, the same | 4,840 ft | 5,300 ft [MED] | -9% |
| Hiroshima, wooden homes collapse (26.8 kPa) | 6,250 ft | all seriously damaged to 6,500 ft [MED] | -4% |
| Nagasaki, the same | 6,320 ft | 8,000 ft [MED] | -21% |
| Hiroshima, heat at 3,200 ft | 32 cal/cm² | 45 [GD] | -30% |
| Hiroshima, heat at 1 mile | 13.5 cal/cm² | 8 to 9 [GD] | **+59%** |
| Hiroshima, heat at 9,000 ft | 4.7 cal/cm² | 3 [GD] | **+56%** |
| Nagasaki, heat at 11,000 ft | 4.0 cal/cm² | 3.4 [GD] | +18% |
| Nagasaki, heat at 1.17 miles | 13.5 cal/cm² | 5 to 6 [GD] | **2.5 times** |
| Hiroshima, gamma at 1, 1.5, 2, 2.5 km | 9.4, 1.16, 0.145, 0.018 Gy | 3.9, 0.49, 0.071, 0.012 Gy [RERF] | **1.5 to 2.4 times** |
| Nagasaki, the same | 16.4, 1.90, 0.23, 0.028 Gy | 7.8, 0.89, 0.13, 0.021 Gy [RERF] | **1.3 to 2.1 times** |

### Fallout

| Check | Model | Reference | Error |
|---|---|---|---|
| Four printed sample runs, distance of 20 contours | | [H80] pp. 72 to 75 | within the thesis's step of 0.05 nautical miles |
| The same, highest rate | | [H80] | 0.1% |
| 10 Mt, half fission, 30 mph, rate at 100, 200, 300 miles | 875, 400, 200 rad/h | 900, 310, 180 rad/h [GD] | -3, +29, +11% |
| The same, arrival at 100, 200, 300 miles | 3.6, 7.0, 10.3 h | 2.6, 6.0, 9.3 h [GD] | **+40**, +16, +11% |
| Castle Bravo, dose 100 miles away, 96 hours from arrival | 27 Gy | 33 Gy at the worst place [GD] | -19%, with that wind |
| Castle Bravo, arrival there | 4.9 h | 4 to 6 h [GD] | not a test: we chose the wind to fit |
| Decay from 2 to 1,000 hours | | [GD] Table 9.19 | within 9% |

### Cloud, crater and fireball

| Check | Model | Reference | Error |
|---|---|---|---|
| 10 kt cloud top and base above the burst | 7,290 and 4,000 m | 7,283 and 3,998 m [N77] | 0. [GD] has it a fifth lower |
| 1 Mt cloud top and base | 19,800 and 10,600 m | 21,600 and 13,300 m, DASA 1251 | -9, -20% |
| 41 US tests below 1 Mt, cloud tops | | [EVIDENCE.md](EVIDENCE.md#mushroom-clouds-bomb-craters-and-fireballs) | -14% on average |
| 10 kt cloud radius | 3,380 ft | 5,000 ft [GD] | -32% |
| Castle Bravo cloud top | 105,000 ft | 114,000 ft, DASA 1251 | -8% |
| Castle Bravo crater, radius and depth | 1,380 and 540 ft | about 3,000 and 250 ft | **half as wide, twice as deep** |
| Castle Bravo fireball, radius when brightest | 8,960 ft | 9,512 ft, DASA 1251 | -6% |
| 1 Mt fireball goes dark | 72 s | by 50 s, [GD] Sec. 2.32 | +44% |

## How many there are

"About 12,000 nuclear weapons" is 12,241 in January 2025, as counted by [SIPRI](https://www.sipri.org/media/press-release/2025/nuclear-risks-grow-new-arms-race-looms-new-sipri-yearbook-out-now).

## Known mismatches

- **Weak blast from a burst on the ground reaches 22% further than [GD] says** at 1 psi. Here we think the book is off, not the model. Three sources that do not depend on it agree with the model within 6%: the standard explosion that the US Defense Nuclear Agency adopted later, the US rules for storing explosives, and a Soviet officers' handbook. Studies and websites that use the 1977 book, such as [OTA], draw this ring at 4 miles for 160 kt where ours is at 4.8.
- **Heat at Hiroshima is too high in the middle distance.** [GD] worked with 12.5 kt. With that yield the model gives 10.9 cal/cm² at 1 mile, 29% too much. The estimate for Nagasaki at 1.17 miles does not fit the one at 11,000 ft: spreading alone would make it three times larger, not 1.6.
- **Heat from very large yields reaches too far.** We follow [GD]'s equation and haze chart. At 1 Mt and above, those disagree with its own Fig. 7.42.
- **Prompt radiation is too high.** At Hiroshima the gamma dose is up to 2.4 times the modern value, which is just outside the spread we show. Neutrons are worse: [RERF] says they were a tenth or less of the gamma dose, but the model gives half at 1 km. Doses fall so fast that the distance for a given dose is only about 20% too large.
- **Low fallout rates do not reach far enough.** Against [GD] Table 9.93 (15 mph, all fission), the distance for 100 rad/h is 8 to 41% short from 10 kt to 10 Mt, and for 1 rad/h it runs from 12% too far to 67% short. The highest rates are missing: the model never gives 3,000 rad/h at 1 Mt or less.
- **Fallout to the side of the wind.** 115 miles from Castle Bravo and about 25 miles to the side, 2.2 Gy was measured in 96 hours. The model gives 6.3 Gy there.
- **Craters in soaked coral** are wider and shallower than the charts say.
- **Fireball size.** [GD] gives two different sizes for 1 Mt. Its rough rule, twice the size at breakaway, is a third too large for Castle Bravo. So we use the size it states for 1 Mt, which fits Bravo.

## Limits

- Burst heights stop at 12 km, or at 45 km for [bombs of more than 100 Mt](#bombs-of-more-than-100-megatons). Bursts in space are a different subject.
- Prompt radiation is empty above 20 Mt, where the charts end. Beyond 6,000 yards it is extrapolated.
- Blast is empty below 0.01 psi, where the fit ends.
- Fallout is empty below 1 kt and for bursts too high to make it. For low bursts just above the ground it is that of a ground burst, which is an upper limit. For Tsar Bomba, right at the limit, the model shows fallout although the fireball hardly met the ground. Within 30% of the limit, as good as its source says it is, the app says "perhaps".
- **Indoors.** The questions about your place say that an ordinary house keeps out half to four fifths of the radiation of fallout, and a basement nine tenths. Measurements on real houses gave a half to a fifth of it on the ground floor, and a fifth to a thirtieth in basements ([Oak Ridge, CEX-59.13](https://digital.library.unt.edu/ark:/67531/metadc13021/m2/1/high_res_d/CEX-59.13.pdf)).
- Fallout assumes one steady wind, flat open land and no rain. Real patterns have hot spots. It covers the outside dose from the ground, not breathing or eating.
- Fallout decay is good to 25% for about 200 days ([GD] Sec. 9.25). After that the real rate falls faster. A dose added up from the first minute is 22% above [GD].
- The width of clouds below 1 kt is extrapolated, and so are burn limits above 10 Mt. The size of clouds above 30 Mt is that of our own simulation. `NuclearSummary::notes` says so when it applies.
- Flat ground everywhere. No hills, no shelter from buildings, no city fires, no bursts under or over water, no electromagnetic pulse.
- Heat assumes a clear sky. [GD] Sec. 7.100 says snow or a cloud layer above the burst each add about half.
- Burns are to bare skin facing the fireball. Skin colour changes the limits by about a third ([GD] Sec. 12.64). Eye damage is left out.
- The spread in dose is the source's reliability factor. It is not a full error analysis. Other quantities carry no spread.

**The curve of the Earth** hides heat. The share of the fireball above the horizon is worked out as in the asteroid model, extended to fireballs above the ground. Bending of light and glow scattered from beyond the horizon are left out. Prompt radiation needs no such step: it has faded away long before the horizon.

## How visuals are calculated

`frameAt` gives one moment.

- **From data:** fireball radius and surface temperature, light output, blast radius on the ground, cloud top, and the final cloud base and radius.
- **For looks only:** height of the fireball's centre, how the cloud swells before it is stable (ten minutes), and the stem. The stem's width against the cloud follows [GD] Sec. 2.17, but the source gives no history for it. These steer the camera. The cloud you see is the simulated one below.

Fireball temperature later than about 19 times the flash peak carries on the last slope of the chart and stops at 288 K. Use `glowColour` for its colour.

## The mushroom cloud

The cloud in the close-up is simulated (`CloudRun` in `Cloud.h`). It starts as a ball of hot air at the burst. Everything after that comes out of the flow: the ball rises, rolls up into a ring, sucks a stem of dust off the ground, turns white as its water condenses, and spreads out where the air around it is as light as itself.

| Part | Origin |
|---|---|
| Flow | A compressible gas under gravity around a vertical axis. MUSCL-Hancock with the HLLC solver, as in the 3D blast simulation |
| Still air around it | US Standard Atmosphere 1976. How damp it is near the ground: the average for that place from 1991 to 2020, [NOAA](https://psl.noaa.gov/data/gridded/data.ncep.reanalysis.html) (`Art/damp.py`). How it gets drier with height: Manabe & Wetherald (1967), Eq. 2 |
| Energy | 95% of the yield less the light and heat it sends out. The other 5% leaves as gamma rays and neutrons ([GD] Fig. 1.24) |
| Water | Condenses above saturation: Alduchov & Eskridge (1996), Eqs. 21 and 23. It gives its heat back to the air |
| Mixing | k-epsilon turbulence: Launder & Spalding (1974), with Kato & Launder (1993) so that shocks make none, and Durbin (1996) |
| Dust off the ground | [Kok et al. (2012)](https://arxiv.org/abs/1201.4353) Eq. 4.13, for dry open ground. Their measurements end at far weaker winds than these |
| Dust out of a crater | 0.3 million tonnes per megaton. National Research Council (1985) has 0.2 to 0.5 |
| Brown gas | 10³² molecules of nitric oxide per megaton (the same report). It has no colour, but two molecules of it and one of oxygen turn into nitrogen dioxide, which is brown. How fast: [Atkinson et al. (2004)](https://doi.org/10.5194/acp-4-1461-2004), I.A3.53, measured up to 600 K. In hotter gas we let none form. The cloud thins out sooner than that gets far: a 300 kt bomb has 1% of its gas brown after a minute and 2% after three. How it stops light: [Burrows et al. (1998)](https://doi.org/10.1016/S0022-4073(97)00197-0) |
| Smoke of the bomb itself | One tonne, in grains of half a micrometre. [GD] Sec. 9.48 has 0.01 to 20 micrometres. Both are our choice |
| How hot it looks from outside | The temperature of the fireball's surface (`fireballK`), wherever the gas behind it is hotter |

In damp air a white dome appears for some seconds before the mushroom does. Behind the shock the air expands and cools, and its water condenses. That is real, and nobody told the model to do it: a 23 kt bomb over Bikini gets one after 1.5 s that becomes a ring and is gone after 5.8 s. In the test of 1946 it "commenced to form 1 to 2 seconds after the detonation", turned into a ring and had gone "within another second or so" ([GD] Sec. 2.50). In dry places like Nevada there is none.

The hottest gas would cost very many steps, because sound is so fast in it. So once the shock has left, gas above 1,600 K is made denser than it is. How much was added is remembered, which keeps its true temperature known.

A rough run with 64 cells across is there within seconds. One with 128 replaces it when it is done. The film covers ten minutes, when real clouds have stopped climbing ([GD] Sec. 2.16). In air as dry as over the Sahara the drops of a small bomb's cloud are gone by then, and little but a haze is left, while [GD] says that a cloud can be seen for about an hour or more. In ordinary air it stays.

The highest eighth of the grid slows the air down, so that waves do not come back from the top: Klemp & Lilly (1978), *J. Atmos. Sci.* 35, 78. The cloud itself never gets there, because the grid doubles in size first.

**The end of the film is held.** A cloud shoots above the height where it belongs, sinks back and bounces. In a flow that is perfectly round, all the sinking air meets on the axis, and the bounce throws a narrow jet up to ten kilometres high. No real cloud does that, because its sides miss each other. So once the smoke has begun to sink and its top rises again by more than a cell, the film goes back to the picture from before the bounce. From there the cloud only grows wider, as fast as the simulated one. For 1 Mt that starts after about six minutes, for 50 Mt after four, and for 1 kt not within the ten minutes.

**Asteroids** get a cloud from the same simulation (`CloudCause::fromImpact`), up to 2 million Mt at the ground, which is about 3 km of stone at 20 km/s. Their heat comes from two places:

| Heat | How much, and where it starts |
|---|---|
| Where it strikes | If it is fast enough to turn rock into gas (15 km/s): half of the energy that reaches the ground. The other half goes into the ground. That split is our choice. The heat starts out in as much air as the asteroid weighs |
| On its way down | What the [flight model](PHYSICS.md) says it loses, less what shines away. It starts out in the air that the asteroid sweeps aside, as wide as it is at that height. The model stands it upright above the crater, though the real path slants |

The asteroid itself goes up as dust with grains like those from the crater. For Meteor Crater in Arizona only the way down counts, because in this model it was down to 10 km/s when it struck. Its cloud still gets 40 km high.

**Large ones shoot out of the atmosphere.** The air gets thinner by a factor of e every 8.5 km. Once the hot gas is wider than that, there is less and less above to hold it back, and it leaves like the shot out of a gun, up the hot channel that the asteroid has just made. Then it is only gravity that stops it. It falls back, hits the air about 100 km up, and spreads out there. [Boslough & Crawford (1997)](https://www.osti.gov/biblio/485977) found the same in their simulations: the pieces of Shoemaker-Levy 9 did it on Jupiter in 1994, and they expect it on Earth from 3 Mt upwards. Nobody has seen one here, so these numbers are untested:

| Asteroid | Middle of the dust at its highest | Its top | Width after 20 minutes |
|---|---|---|---|
| Piece of a comet, 500 m, 11 km/s | about 220 km after 4 to 5 minutes | 560 km | 1,900 km |
| Stone, 500 m, 20 km/s | about 310 km after 5 to 6 minutes | 1,450 km | 2,100 km |
| Stone, 1 km, 20 km/s | about 310 km after 3 minutes | above 1,240 km | above 1,600 km |
| Stone, 2 km, 20 km/s | at least 240 km. Most of it is soon above the box | above 1,290 km | above 1,700 km |

The top and the width are those of the part that hides more than two thirds of what is behind it, seen from beside it. The box ends at 1,200 to 1,600 km.

Three things were needed so that the same solver holds up in air a trillion times thinner than at the ground. The still air goes on to 1,000 km (US Standard Atmosphere 1976). Where density or pressure is more than twice or less than half that of still air, the solver works with the whole of it instead of the difference. And the coldest a gas can get is 30 K. For asteroids that reach the ground the heights do not depend on the size of the cells any more: 128 and 192 cells across agree within 10% on how high the middle of the dust gets. What rises above the box, 1,000 to 2,000 km, is lost. So that this does not show, the dust in the outer third of the largest box is thinned out towards a dome that just fits into it.

Hot air that thin hides nothing, so gas counts as less and less visible between a thousandth and a ten-thousandth of the density at the ground. The exception is air so hot that its atoms lose electrons (`HotAir` in `Cloud.h`). It glows brightly even where one can see through it. Its temperature comes from its energy, with molecules that break up after Lighthill (1957), *J. Fluid Mech.* 2, 1, and the Saha equation for the electrons. In thin air that agrees with [NASA's table of 1959](https://ntrs.nasa.gov/citations/19930084937) within 3%. How much light it stops, and so sends out, is Kramers' formula with Unsöld's correction (Zel'dovich & Raizer 1966, *Physics of Shock Waves*, chapter V), through as much of it as the cloud is wide. The dust starts only where there is at least a twentieth of the heat that there is in the middle, or the cold outside of the fireball would hide it. The film of such a plume covers twenty minutes, and its end is not held, for it falls back over hundreds of kilometres instead of meeting on the axis.

**Day turns to night under it.** `CloudFilm::shadeAt` adds up the dust along lines from a place on the ground: towards the Sun, across the whole sky, and just above the horizon. What gets through is [Bohren's (1987)](https://doi.org/10.1119/1.15109) formula, for dust that swallows 6% of the light at every bounce. The sky gives 15% of the light of a clear day. Ten minutes after the 500 m comet hits, 0.4% of the daylight is left 100 km away. Under the stone nothing is. The story of a place says when it gets darker than the end of dusk (3.4 lux), with the Sun halfway up and to one side.

**Asteroids that burst in the air** get a cloud from the heat of their way down alone. [Boslough & Crawford (2008)](https://www.unm.edu/~mbeb/Publications/Boslough%20and%20Crawford%20-%202008%20-%20Low-altitude%20airbursts%20and%20the%20impact%20threat.pdf) describe what happens then: the asteroid leaves a channel of thin, hot air behind it all the way out of the atmosphere, and the explosion goes up that channel. The simulation has that channel, but upright. The front end leans it back onto the path. As the cloud rises it gets steeper, because hot air goes straight up from where the asteroid left it, so the top of the cloud stays above the place where the top of the hot trail was. Only the plume of a much larger simulation would show how much of the explosion is thrown back along the path.

Not every airburst has such a cloud. [Boslough (2015)](https://doi.org/10.1007/978-3-319-03952-7_56) notes that none was seen over Chelyabinsk, where the asteroid came in at 18° and spread its heat along a flat path. Its trail rolled up into two long clouds instead. For Tunguska, at about 35°, a plume is expected. So there is none if the middle eight tenths of the heat are spread over more ground than four times the size of the explosion, ∛(energy / pressure of the air). That four is our choice. It puts Chelyabinsk on one side and Tunguska on the other.

For Tunguska 10.9 of its 16.2 Mt stay in the air as heat, most of it between 7 and 17 km up. The dust climbs until its middle is 79 km up after three minutes, and spreads to about 180 km across after five. Take that as the least it does. The channel starts out only some 100 m wide, narrower than a cell of the simulation, and the finer the cells the higher the dust gets: its middle reaches 56 km with 96 cells across, 65 km with 128, 79 km with the 192 that the simulator uses for airbursts, and 90 km with 256. Boslough & Crawford's plume gets higher still, "hundreds of kilometers", and theirs keeps the slanting channel open while ours is upright and round. They take the bright nights over Europe after Tunguska as a sign that the plume fell back that far away. Not everybody agrees.

From half a minute to a minute after the burst a white ring lies on the ground around it. It is fog: behind the blast wave the pressure drops below normal, the air cools, and where it is damp enough its water condenses until the pressure is back. It comes out of the simulation. At Tunguska it takes a relative humidity of 85%, which is what the average over the year rounds to. At 80% there is none.

Above 2 million Mt there is no such cloud. It would reach so far that the Earth falls away under it by more than 150 km, and so high that gravity is much weaker there, while the simulation has flat ground and the same gravity everywhere. There the [ejecta](PHYSICS.md) and, from 10 km on, the fluid simulation show what happens. Where to stop is our choice.

**Drawn, not simulated:**

- The billows. The simulation is the same on every side and has no detail smaller than its cells, which are about 1/40 of the cloud's width. The billows push its surface in and out by up to a tenth of its width and are carried along by the simulated air.
- The change from the fireball to the cloud, as the last half of the heat is sent out.
- The lean in the wind, which grows evenly with height. After ten minutes the cloud thins out over about half an hour.
- Light inside the cloud. Shadows follow the simulated dust and water, with [Bohren (1987)](https://doi.org/10.1119/1.15109) for light that has scattered many times. The brightness of the sky around it is a choice.

[EVIDENCE.md](EVIDENCE.md#mushroom-clouds-bomb-craters-and-fireballs) compares it with real clouds.

## Bombs of more than 100 megatons

The largest bomb ever tested had 50 Mt and was designed for 100. In July 1954 Edward Teller told advisers of the US Atomic Energy Commission about [Gnomon, of 1,000 Mt, and Sundial, of 10,000 Mt](https://thebulletin.org/2021/11/the-untold-story-of-the-worlds-biggest-nuclear-bomb/). The minutes of that meeting record that one of them was shocked, because it would contaminate the Earth, and that another called it an advertising stunt. Neither was built.

So there is no test to check a whole one against, only parts of it, and those comparisons are below. Up to 10 Mt everything is as described above. From there to 100 Mt the steps below fade in, and above 100 Mt they hold in full.

**Blast.** The rule that eight times the energy reaches twice as far holds in air that is the same everywhere. The air is not. It gets thinner by a factor of e every 8 km, and the energy of 1,000 Mt fills the air around it out to 27 km. The shock runs ahead in the thin air above, and part of it comes back down far away. `Tools/giant_blast.cpp` solves the equations of moving air around the axis of the explosion, up to 250 km high, once through the [US Standard Atmosphere](https://ntrs.nasa.gov/citations/19770009539) and once through even air. The app multiplies the pressures and durations of [B87] by the ratio of the two. Far out a shock is thinner than a cell of the grid, which wears it down in even air, but hardly touches the long wave that comes back from above. So from 10 to 15 km on (for 1 Mt, and further by the rule for more) the pressure of the real air is divided by that of [B87] itself. Energy that goes into the blast: half, and less from 12 km up, by the middle of [GD] Table 3.68.

| Extra pressure | 100 Mt | by the rule | 1,000 Mt | by the rule | 10,000 Mt | by the rule |
|---|---|---|---|---|---|---|
| 138 kPa (20 psi) | 11 km | 10 km | 25 km | 22 km | 68 km | 48 km |
| 69 kPa (10 psi) | 15 km | 15 km | 36 km | 31 km | 95 km | 68 km |
| 34 kPa (5 psi) | 22 km | 22 km | 54 km | 46 km | 119 km | 100 km |
| 14 kPa (2 psi) | 38 km | 40 km | 151 km | 85 km | 229 km | 184 km |
| 7 kPa (1 psi) | 55 km | 66 km | 194 km | 143 km | 363 km | 307 km |

What this shows:

- **Out to 50 km not much changes**, even for 1,000 Mt: about a sixth.
- **At 100 Mt weak pressure reaches less far than the rule says.** Part of the blast is on its way up and has not come back yet.
- **From larger bombs it reaches much further.** At 1,000 Mt the pressure hardly falls between 90 and 140 km, because what went up comes back down there. The app needs one distance for each pressure, so it averages stretches in which the pressure rises again.
- **It is of no use to explode a giant bomb very high for its blast.** The rule would put 10,000 Mt at 60 km, where there is next to no air to push.

Compared with others:

- The [NASA model for asteroids](https://ntrs.nasa.gov/citations/20230008711) puts 10, 4, 2 and 1 psi at 40, 72, 126 and 226 km for an impact of 10,290 Mt (Fig. 6). Here a bomb of 10,000 Mt on the ground gives 95, 144, 229 and 363 km. An impact leaves more of its energy in the ground.
- For Tsar Bomba the app gives a peak of 260 Pa at 1,000 km. The line that [Díaz and Rigby 2022](https://doi.org/10.1007/s00193-022-01092-4) fitted to what barographs in Africa, Europe, the USA and New Zealand drew in 1961 gives a swing of 460 to 530 Pa from top to bottom, for 50 and 58 Mt.
- With cells of 60% of the size, the simulation of 1,000 Mt puts 2 and 1 psi at 158 and 199 km, against 151 and 194 km here.
- Three explosions between the rows of the table, of 562, 1,778 and 5,623 Mt, were simulated on their own. The distances that the app reads between the rows are within 3% down to 2 psi, and 20% off on a stretch where the pressure hardly falls.
- Beyond the last distance of a simulation, 300 to 1,600 km, the pressure fades as distance^-0.684, from the same paper.

**Heat.** Above 10 Mt the share of the energy that is sent out as heat follows [GD] Table 7.88 up to 100,000 ft and Sec. 7.90 above that: about 0.6 at 45 km. It reaches the ground through the haze layer described above, worked out along a straight ray over a round Earth. [Passell 1963](https://archive.org/details/DTIC_AD0404590), a study for the US Office of Civil Defense, worked out how far explosions 50 km up set things on fire on a clear day. It counts what arrives in the first second, and this app counts all of it:

| | 25 cal/cm², Passell | Here, from 45 km up | 10 cal/cm², Passell | Here |
|---|---|---|---|---|
| 100 Mt | 56 km | 105 km | 103 km | 158 km |
| 1,000 Mt | 182 km | 254 km | 255 km | 333 km |
| 10,000 Mt | 405 km | 456 km | 550 km | 531 km |

At 100 Mt the study's distances mean that about a fifth of the energy gets to the ground within that second. Here it is three fifths, less what the haze takes. Far out, near the horizon, both agree within an eighth.

**Burns and fires.** The larger the bomb, the slower its heat arrives, and the more of it skin and wood can stand. The limits of [GD] end at 10 and 20 Mt. Above that they grow as yield^0.11 for skin, which carries on the last slope of the chart, and as yield^(1/6) for things that catch fire ([Collins et al. 2005](https://doi.org/10.1111/j.1945-5100.2005.tb00157.x), Eq. 39). High up, where the air is thin, the heat comes at once, and the limits are those of small bombs.

**Fireball.** In thin air it gets larger, as density^-0.22. That is from one test, Teak, whose fireball was 18 miles wide after 3.5 seconds at a height of 252,000 ft ([GD] Sec. 2.56). Before that it is as large as its shock wave, which grows as in [Taylor (1950)](https://doi.org/10.1098/rspa.1950.0049): with the 2/5 power of time.

**Crater.** Read from the same charts. Above 2.56 km its walls slide in, which makes it wider and shallower ([Collins et al. 2005](https://doi.org/10.1111/j.1945-5100.2005.tb00157.x), Eqs. 27 and 28).

**Cloud.** [The simulation of the mushroom cloud](#the-mushroom-cloud) works as for other bombs. From about 300 Mt on the ground it rises past 100 km, and nothing holds it back there. Then it is followed for 20 minutes instead of ten, until it has fallen back. The heat starts in as much air as the rays of the bomb heat to 300,000 K before anything can move: 40 ft in radius at 20 kt ([GD] Sec. 2.115), and the same mass for the same energy high up. `Tools/giant_cloud.cpp` lists the sizes that the app names before its own simulation has run. The box holds about 850 km upwards and 550 km outwards. From more than 20 km up there is hardly a cloud, for there is neither dust nor water. What is seen then is the hot air itself: that of 10,000 Mt at 45 km glows for about ten seconds and is over 300 km wide by then.

Two real explosions can check this. In 1958 the USA set off two bombs of 3.8 Mt high above Johnston Island. [Hoerlin (1976)](https://sgp.fas.org/othergov/doe/lanl/docs1/00322994.pdf), a Los Alamos report, says where their debris went:

| | Measured | Simulated |
|---|---|---|
| Orange, 43 km up: how high the debris rose | 150 to 250 km, a little of it perhaps to 500 km | 190 km (176 to 205 km with coarser and finer cells) |
| Teak, 77 km up: width of the fireball after 3.5 s ([GD] Sec. 2.56) | 29 km | 29 km |
| Teak: height of the debris after 5 minutes | 400 km | 860 km or more |

So clouds from 45 km up can be trusted as far as Orange can stand for them. Teak rises twice as high as it should. Its report puts the slowing down between 300 and 500 km to work against the Earth's magnetic field, which this simulation does not have. That is why the app says no more about the greatest of these heights than "more than 300 km".

**Fallout** is not shown. Most of the dust of such an explosion leaves the lower air and comes down all over the world, over months and years. Nobody can say how much of it would come down nearby.

**Left out:** waves at sea, earthquakes, the electromagnetic pulse, damage to satellites and to the ozone layer, and cold from the smoke of one bomb. These would matter at this size.

## Presets

| Preset | Yield | Burst height | Position |
|---|---|---|---|
| Hiroshima | 16 kt [DS02] | 600 m [DS02] | [DS02] map grid, converted by us |
| Nagasaki | 21 kt [DS02] | 503 m [DS02] | [DS02] map grid, converted by us |
| Castle Bravo | 15 Mt [GD] | 7 ft [GD] | crater, [Wikipedia](https://en.wikipedia.org/wiki/Castle_Bravo) |
| Tsar Bomba | 50 Mt | 4,000 m | [Nuclear Weapon Archive](https://nuclearweaponarchive.org/Russia/TsarBomba.html) |
| Gnomon | 1,000 Mt, [Wellerstein 2021](https://thebulletin.org/2021/11/the-untold-story-of-the-worlds-biggest-nuclear-bomb/) | on the ground, our choice | the Nevada test site, our choice |
| Sundial | 10,000 Mt, as above | 45 km, our choice | the Nevada test site, our choice |
| US: 8, 90, 300, 455 kt | [FAS] | best for 5 psi | none |
| Russia: 100 kt (1,300 warheads on Yars and Bulava missiles), 800 kt (Topol-M) | [Bulletin 2026, Table 1](https://thebulletin.org/wp-content/uploads/2026/05/rbul_a_2659527_t0001-full.pdf) | best for 5 psi | none |
| China: 425 kt (DF-41), 4.5 Mt (DF-5A) | [Bulletin 2026, Table 1](https://thebulletin.org/wp-content/uploads/2026/07/rbul_a_2691662_t0001.pdf) | best for 5 psi | none |
| UK: 100 kt | [SIPRI 2022](https://sipri.org/sites/default/files/SIPRIYB22c10sIII.pdf) | best for 5 psi | none |
| France: 100 kt. Estimates go up to 150 kt | [RECNA 2021](https://www.recna.nagasaki-u.ac.jp/recna/bd/files/04_france2021_list_en.pdf) | best for 5 psi | none |
| North Korea: 250 kt, for the test of 2017. Estimates run from 50 to 400 kt | [UC Santa Cruz 2019](https://news.ucsc.edu/2019/06/nuclear-test/) | best for 5 psi | none |

These rest on secondary sources only: the position of Castle Bravo, its fission share (10 of 15 Mt, [Restricted Data](https://blog.nuclearsecrecy.com/?p=4299)), its observed crater, and everything about Tsar Bomba, including its fission share of 3%. The 10 m/s wind for Castle Bravo is our choice, because it gives the reported arrival time.
