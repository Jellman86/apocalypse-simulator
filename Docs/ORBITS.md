# A passing star, and the Earth without its Sun

The physics is in `ImpactCore` (`Orbits`, `Frost`). The app does not show it yet.

## Paths (`Orbits`)

Sun, planets, Moon and visitor pull on each other by Newton's law, and nothing else acts.

| Part | Method |
|---|---|
| Where everything starts | [JPL Horizons](https://ssd.jpl.nasa.gov/horizons/), noon on 1 January 2000 |
| Masses | [DE440](https://ssd.jpl.nasa.gov/astro_par.html), each planet with its moons |
| The visitor's way in | An open orbit around the Sun that passes as close as you ask |
| Steps in time | [Bulirsch & Stoer 1966](https://doi.org/10.1007/BF02165234), with an error of 10⁻¹¹ a step |
| Its light, size and warmth | Measured stars, [Eker et al. 2018](https://arxiv.org/abs/1807.02568), Tables 4 and 5 |

**Checked against**

| What | Result |
|---|---|
| Horizons, 27, 50 and 100 years away from 2000 | Mercury within 35 arc seconds, the Earth within 9, Jupiter to Neptune within 0.2. A full Moon is 1,800 wide |
| Mars at its nearest, August 2003 | 0.37279 au, measured 0.37272 |
| Energy over 100 years | Kept to 4 parts in 10¹³ |
| 44 passages with [REBOUND](https://rebound.readthedocs.io) and its method IAS15 | The Earth ends within 10⁻⁷ au in most cases, and within 6 × 10⁻⁵ in the worst |

**Left out:** relativity, which turns Mercury's orbit by 43 arc seconds in a century; asteroids; tides, which would slow a very close pass; and everything
that happens in the millions of years afterwards. [Raymond et al. 2024](https://arxiv.org/abs/2311.12171) followed those.

**What it finds.** A star like the Sun that comes from any side at 30 km/s takes the Earth from the Sun in about 4 of 10 cases at 0.8 au, in 1 of 20 at
1.6 au, and in none at 3.4 au. The Earth is then alone or follows the star. In 2 or 3 of 100 close passages the Moon falls on the Earth.

## The freezing (`Frost`)

A map of 72 by 36 cells. For each, [Spiegel, Menou & Scharf 2009](https://arxiv.org/abs/0807.4180), Eq. 1, with their functions I₂ and A₂:

`C dT/dt = S (1 − A) − I + div(D grad (T − w T₀)) + w M`

- `T₀` is the real temperature of each place on that day of the year. `M` is the heat that the equation lacks to give it: the work of winds, currents, clouds and
  mountains that it does not know. A second Earth under today's Sun runs along in every step to find `M`, so today's climate does not drift. Both fade with the heat
  that is left on the whole Earth, by the share `w`: a dead cold Earth has no winds to bring any.
- Water in the air and clouds make changes larger. That part comes from 16 large climate models
  ([Geoffroy et al. 2013](https://doi.org/10.1175/jcli-d-12-00195.1)), less the part of snow and ice, which is counted on its own.
- Clouds already hide most of the snow and ice from the Sun. Of a change in A₂ 40% is counted, so that all snow and ice together make up 0.35 W/m² for each degree, as in
  [the report of the IPCC, Table 7.10](https://www.ipcc.ch/report/ar6/wg1/chapter/chapter-7/). The equation alone would have 0.87. The clouds go as the air dries out in the cold.
- The sea has its real depth. Cold water sinks, so the whole depth has to cool down to −1.8 °C before it freezes. Where there is ice today, fresher water
  keeps the top apart, and the ice grows at once.
- Ice grows as fast as heat gets through it. From below, a sea that is still warm brings up 5 W/m² in the Arctic (Maykut & McPhee 1995, as given in
  [this paper](https://arxiv.org/abs/1305.0629)) and 16 around Antarctica
  ([Gordon & Huber 1990](https://www.ldeo.columbia.edu/~agordon/publications/Gordon_Huber_SO_ML_JGR1990.pdf)). Our own round number: 15 W/m² of melting for each degree above
  freezing.

**Checked against**

| What | Result |
|---|---|
| Today's sunlight for 200 years | 0.05 °C off at the end |
| Today's ice on the sea | 8 to 21 million km² in the north (satellites: 5 to 15), 10 to 24 in the south (3 to 18) |
| With 91% of the sunlight | The whole sea is frozen after 485 years. [MIROC4m](https://doi.org/10.5194/cp-22-845-2026): 430. In [CCSM4](https://doi.org/10.5194/cp-8-907-2012) the limit is at 91 to 92% |
| With 94% | 1.6 °C on average and 29% of the sea under ice after 1,500 years, and it stays like that. In MIROC4m it freezes over after 1,330 years |

So the ice reaches a bit too far today, and the limit lies between 91 and 94%, where the large models have it. With no Sun at all there is no published run that we could
read. The model gives −18 °C in Moscow after a month, −6 °C for the whole world after a year because the sea is still warm, the last open water after 13 years, and
−171 °C with 44 m of ice after 40.

**Left out:** snow on the ice, which slows its growth; clouds as such; carbon dioxide and then the air itself freezing out, below about −190 °C.

## On the screen

- **How often.** About 1% of all stars like the Sun meet another within 100 au in a billion years
  ([Raymond et al. 2024](https://arxiv.org/abs/2311.12171), for the usual 40 km/s). A closer passage is rarer by the area it has to go through, with
  the pull of both stars, which bends their paths together. Nobody knows how many dark bodies there are, so for those the app gives no number.
- **"If it came on another day"** repeats the passage 200 times, from every side and at every time of the year.
- **Who lives.** At 50 °C day and night and an ordinary 35% humidity a wet cloth is no colder than 35 °C, and then a body can no longer cool down
  ([Sherwood & Huber 2010](https://doi.org/10.1073/pnas.0913352107)). Below −80 °C, or −60 °C averaged over the world, we say that nobody lives without a
  shelter that makes its own heat. That limit is ours: it is colder than the usual August at the coldest station in Antarctica.
- **Temperatures above 60 °C** are only called "above 60 °C". The sea would begin to boil away, and the model knows nothing of its steam.
- **Two suns.** Where they stand, how large and how bright they are and what colour they have comes from the model. The days themselves would flicker by, so
  it is always three in the afternoon. Eyes get used to the dark, and so does the picture: at a thousandth of the light it looks an eighth as bright.
- **Snow and ice.** Ice on the sea is that of the model. Snow on land is drawn wherever it is cold enough, and so are the clouds, which go when there
  is no more water in the air.
- **The solar system** has true distances. The Sun, the star and the planets are far too small to be seen at that scale, so their sizes are drawn.
