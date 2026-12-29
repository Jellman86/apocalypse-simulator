# A comet in pieces

In July 1994 the pieces of comet Shoemaker-Levy 9 hit Jupiter one after the other, for five and a half days. This page says how the
simulator does the same to the Earth, how well that fits the real one and what is left out. The code is in `Comet.h` and `Comet.cpp`, the
checks in `Tests/CometTests.cpp` (`comet_tests table` prints the tables).

## Two ways to be hit by a string of pieces

**It goes round the Earth already.** Jupiter had caught Shoemaker-Levy 9 decades before. In July 1992 it came so close that the tide pulled
it apart, and when the pieces came back two years later they hit [1]. The Earth could catch a small body for some months. Its pieces would come
back on the same path one by one, and find that the Earth has turned in the meantime. So they hit at the same latitude, at the same angle
and at the same speed, each further west by 15.04 degrees for every hour. The pieces of Shoemaker-Levy 9 all came down between 43.2 and
45.0 degrees south [1]; here it is exactly the same latitude. They are spaced as the 20 pieces were whose times NASA lists [2], stretched to the
time that the user picks.

**It comes straight from its way round the Sun.** Then the Earth, which moves at 29.8 km/s, passes through the string within minutes. The
pieces follow each other along the path of the comet, but seen from the moving Earth they come from another direction, so the string lies
askew to the way they come. With the speed of the comet round the Sun *V* (42.1 km/s, for one that has fallen from very far away), that of the
Earth *E* and the speed of approach *u* of the pieces, the angle χ between the two paths is

    cos χ = (V² + E² − u²) / (2 V E)

and the next piece passes further to the side by tan ψ = E sin χ / (V − E cos χ) of its distance behind. The impacts march across one face
of the Earth: the first at the angle that the user picks, then steeper ones, one nearly straight down, and shallower ones on the other side,
down to 5 degrees. How steep a piece comes down follows from how far to the side it passes, because nothing changes its angular momentum:
cos θ = b u / (R v). Where it comes down follows from the hyperbola that the Earth's gravity bends its path into.

| Speed when it hits | 13 pieces from the first, at 45°, to the last, at 5° |
| --- | --- |
| 20 km/s | 24 minutes, over 148 degrees of the Earth |
| 25 km/s | 13 minutes |
| 35 km/s | 8 minutes |
| 51 km/s, a usual one for comets from far away | 6 minutes, over 133 degrees |
| 60 km/s | 7 minutes |

Comets that catch up with the Earth or meet it head-on have their string right behind them, and then it all takes longer.

## How long the string is

As the comet passes a planet, the side that faces it is deeper in its gravity than the far side, but both move at the same speed. If it falls
apart there, each piece keeps the energy it has, so those from the near side go round in less time. For a comet of diameter *D* that comes to *q* from
the centre and goes round in *T* on an orbit with the half axis *a*, the pieces need

    3 T a D / q²

from the first to the last. Shoemaker-Levy 9 was about 1.5 km wide [3], came to 1.3 radii of Jupiter from its centre [1] and went round in about
two years [2]. That makes 9 days, and it took 5.5: 1.6 times too long, with nothing fitted. The size of the comet is known no better than that.
NASA's page [2] gives the closest distance as 0.38 radii above the clouds and as 71,400 km in the same sentence. Only the first fits [1].

## What the pieces do together

Every piece is worked out as an asteroid of its own, with everything in [PHYSICS.md](PHYSICS.md). The close-up, the timeline and the story of your
place follow one of them at a time. The map, the rings, the deaths and the years after are about all of them:

| | How the pieces add up |
| --- | --- |
| Blast, wind, heat, shaking | A place gets the strongest that any one piece does there. The pieces are minutes or hours apart, so their waves never meet |
| Debris on the ground | What lands stays, so it is the sum |
| Chance of dying | One has to survive every piece: 1 − (1 − p₁)(1 − p₂)…, so nobody dies twice. The people come from the [same map](PEOPLE.md) as for one asteroid |
| Rings | The circles of all pieces, drawn as one outline |
| When the blast arrives | That of the piece you are looking at. The others have one of their own |
| Years after | Dust, soot and sulphur of all of them in the air at once. For most strings that takes a week at the most, and it stays up for years |

An example: the 20 pieces of Shoemaker-Levy 9, 500 m each, with the first one over Madrid. Together they have the energy of 9,640 Mt. About
7.8 million people die, 6.6 million of them of the first piece. The others come down all the way round the Earth at the latitude of Madrid,
about half of them in the sea or where hardly anybody lives.

## What is left out

- The pieces are all alike. Those of Shoemaker-Levy 9 were not, but how large each was is not known.
- A comet goes on crumbling on its way. The dust and gravel between the pieces would make the sky glow too.
- The heat and the dust of one impact do not change what the next one does. When large pieces come within minutes of each other, the air is
  warmed by each as if the others were not there.
- Tsunamis are simulated for the piece you are looking at, and nobody is counted as killed by them.
- Blast from a piece that bursts in the air on a slanting path does not reach equally far on all sides. The rings on the map are circles of
  the same area. The count of the dead goes by the real shape.
- While the string passes, the path of the Earth round the Sun is a straight line.

## Sources

1. Chodas and Yeomans (1996), *The orbital motion and impact circumstances of Comet Shoemaker-Levy 9*, IAU Colloquium 156, 1-30, Table 5.
   <https://doi.org/10.1017/S025292110011543X>
2. NASA Space Science Data Center: <https://nssdc.gsfc.nasa.gov/planetary/impact.html> and
   <https://nssdc.gsfc.nasa.gov/planetary/comet_body.html>
3. Movshovitz, Asphaug and Korycansky (2012), *Numerical modeling of the disruption of Comet D/1993 F2 Shoemaker-Levy 9 representing the
   progenitor by a gravitationally bound assemblage of randomly shaped polyhedra*, Astrophysical Journal 759, 93. <https://arxiv.org/abs/1207.3386>
