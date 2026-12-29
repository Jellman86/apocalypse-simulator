# A comet in pieces

In July 1994 the pieces of comet Shoemaker-Levy 9 hit Jupiter one after another over five and a half days. This page explains how the simulator models the same thing on the Earth, how closely that matches the real event, and what is left out. The code lives in `Comet.h` and `Comet.cpp`, and the checks in `Tests/CometTests.cpp` (`comet_tests table` prints the tables).

## Two ways to be hit by a string of pieces

**It goes round the Earth already.** Jupiter had captured Shoemaker-Levy 9 decades earlier. In July 1992 it passed close enough for tides to pull it apart, and two years later the pieces returned and struck [1]. The Earth could capture a small body for a few months. Its fragments return along the same path one by one while the Earth turns underneath, so they strike at the same latitude, angle and speed, shifted 15.04 degrees further west for every hour between impacts. Shoemaker-Levy 9's pieces all fell between 43.2 and 45.0 degrees south [1], while here they share one exact latitude. Their timing follows the 20 fragments whose times NASA lists [2], stretched to the span the user picks.

**It comes straight from its way round the Sun.** Here the Earth, moving at 29.8 km/s, crosses the string within minutes. The fragments follow each other along the comet's orbit, but from a moving Earth they appear to arrive from a shifted direction, so the string sits at an angle to their approach. Given the comet's solar speed *V* (42.1 km/s for one falling from very far away), the Earth's speed *E*, and the fragments' approach speed *u*, the angle χ between the two paths satisfies

    cos χ = (V² + E² − u²) / (2 V E)

and each piece passes further to the side by tan ψ = E sin χ / (V − E cos χ) of its spacing behind the previous one. Impacts march across one side of the Earth: the first arrives at the angle the user chose, followed by steeper strikes, one nearly vertical, and shallower strikes on the far side down to 5 degrees. Each entry angle follows from its offset distance because angular momentum stays constant: cos θ = b u / (R v). Impact points follow the hyperbola bent by the Earth's gravity.

| Speed when it hits | 13 pieces from the first, at 45°, to the last, at 5° |
| --- | --- |
| 20 km/s | 24 minutes, over 148 degrees of the Earth |
| 25 km/s | 13 minutes |
| 35 km/s | 8 minutes |
| 51 km/s, a usual one for comets from far away | 6 minutes, over 133 degrees |
| 60 km/s | 7 minutes |

Comets that overtake the Earth or meet it head-on have their string trailing straight behind them, so the impacts take longer.

## How long the string is

When a comet passes close to a planet, its near side sits deeper in the planet's gravity than its far side while both move at the same speed. If it breaks up there, each piece keeps its own energy, so near-side fragments complete their orbit faster. For a comet of diameter *D* passing distance *q* from the planet's centre on an orbit of period *T* and semi-major axis *a*, the interval from first to last impact is

    3 T a D / q²

Shoemaker-Levy 9 was roughly 1.5 km wide [3], passed 1.3 Jupiter radii from the centre [1], and orbited in about two years [2]. That makes 9 days against the observed 5.5 (1.6 times too long, with nothing fitted). The size of the comet is known no better than that. Note that NASA's page [2] gives the closest approach as both 0.38 radii above the clouds and 71,400 km in the same sentence, and only the first fits [1].

## What the pieces do together

Each piece runs as its own asteroid using everything in [PHYSICS.md](PHYSICS.md). The close-up, timeline and local report follow one piece at a time, while the map, rings, deaths and years after combine them all:

| | How the pieces add up |
| --- | --- |
| Blast, wind, heat, shaking | A place gets the strongest that any one piece does there. The pieces are minutes or hours apart, so their waves never meet |
| Debris on the ground | What lands stays, so it is the sum |
| Chance of dying | A person has to survive every piece: 1 − (1 − p₁)(1 − p₂)…, so nobody is counted twice. The people come from the [same map](PEOPLE.md) as for one asteroid |
| Rings | The rings of all pieces merged into one outline |
| When the blast arrives | Shown for the piece you are looking at. The other pieces have their own times |
| Years after | Dust, soot and sulphur of all of them in the air at once. For most strings that takes a week at the most, and it stays up for years |

For example, the 20 pieces of Shoemaker-Levy 9 at 500 m each, starting over Madrid, carry 9,640 Mt in all and kill about 7.8 million people (6.6 million from the first piece alone). The remaining pieces strike all the way round the Earth at Madrid's latitude, roughly half of them over ocean or thinly populated land.

## What is left out

- The pieces are all alike. Shoemaker-Levy 9's fragments were not, though how large each was is not known.
- Comets keep crumbling in flight, and dust and gravel between fragments would also heat and light the sky.
- Heat and dust from one strike do not alter the next: when large pieces fall minutes apart, each warms the air as if the others were absent.
- Tsunamis run only for the piece currently selected, and tsunami deaths are not added to the total.
- Airburst blasts on a slanting path are not circular, yet map rings are drawn as circles of the same area (death counts use the true shape).
- The Earth's path round the Sun is treated as a straight line while the string crosses.

## Sources

1. Chodas and Yeomans (1996), *The orbital motion and impact circumstances of Comet Shoemaker-Levy 9*, IAU Colloquium 156, 1-30, Table 5.
   <https://doi.org/10.1017/S025292110011543X>
2. NASA Space Science Data Center: <https://nssdc.gsfc.nasa.gov/planetary/impact.html> and
   <https://nssdc.gsfc.nasa.gov/planetary/comet_body.html>
3. Movshovitz, Asphaug and Korycansky (2012), *Numerical modeling of the disruption of Comet D/1993 F2 Shoemaker-Levy 9 representing the
   progenitor by a gravitationally bound assemblage of randomly shaped polyhedra*, Astrophysical Journal 759, 93. <https://arxiv.org/abs/1207.3386>
