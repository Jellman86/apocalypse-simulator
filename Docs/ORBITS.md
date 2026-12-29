# A passing star, and the Earth without its Sun

The physics lives in `ImpactCore` (`Orbits`, `Frost`, `StarPass`).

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

**Left out:** relativity (which shifts Mercury's orbit by 43 arc seconds per century), asteroids, tides (which would slow an extremely close pass), and the millions of years afterwards covered by [Raymond et al. 2024](https://arxiv.org/abs/2311.12171).

**What it finds.** A star like the Sun arriving from a random direction at 30 km/s pulls the Earth away from the Sun in about 4 of 10 encounters at 0.8 au, 1 of 20 at 1.6 au, and none at 3.4 au, so the Earth ends up alone or bound to the visitor. In 2 or 3 of 100 close passages the Moon collides with the Earth.

## The freezing (`Frost`)

A map of 72 by 36 cells. For each, [Spiegel, Menou & Scharf 2009](https://arxiv.org/abs/0807.4180), Eq. 1, with their functions I₂ and A₂:

`C dT/dt = S (1 − A) − I + div(D grad (T − w T₀)) + w M`

- `T₀` is the real temperature at each location on that day of the year, and `M` is the missing heat from winds, ocean currents, clouds and mountains that the equation lacks. A companion Earth under today's Sun runs alongside at every step to compute `M` so today's climate never drifts. Both terms fade with the share `w` of remaining global heat, because a frozen Earth has no winds left to carry warmth.
- Water vapour and clouds make changes larger. That part comes from 16 large climate models ([Geoffroy et al. 2013](https://doi.org/10.1175/jcli-d-12-00195.1)), minus snow and ice, which are tracked separately.
- Because clouds already hide much of the Earth's snow and ice from the Sun, only 40% of any shift in A₂ applies so snow and ice contribute 0.35 W/m² per degree as in [the IPCC report, Table 7.10](https://www.ipcc.ch/report/ar6/wg1/chapter/chapter-7/) (the raw equation gives 0.87). Cloud cover vanishes as cold air dries out.
- Oceans use real depths. Because cold surface water sinks, the whole column must cool to −1.8 °C before freezing, except where sea ice already exists today and fresher surface water keeps the top separate so ice grows straight away.
- Ice thickens as fast as heat conducts through it, balanced against upward ocean heat of 5 W/m² in the Arctic (Maykut & McPhee 1995, cited in [this paper](https://arxiv.org/abs/1305.0629)) and 16 around Antarctica ([Gordon & Huber 1990](https://www.ldeo.columbia.edu/~agordon/publications/Gordon_Huber_SO_ML_JGR1990.pdf)), plus our own round melting rate of 15 W/m² per degree above freezing.

**Checked against**

| What | Result |
|---|---|
| Today's sunlight for 200 years | 0.05 °C off at the end |
| Today's ice on the sea | 8 to 21 million km² in the north (satellites: 5 to 15), 10 to 24 in the south (3 to 18) |
| With 91% of the sunlight | The whole sea is frozen after 485 years. [MIROC4m](https://doi.org/10.5194/cp-22-845-2026): 430. In [CCSM4](https://doi.org/10.5194/cp-8-907-2012) the limit is at 91 to 92% |
| With 94% | 1.6 °C on average and 29% of the sea under ice after 1,500 years, and it stays like that. In MIROC4m it freezes over after 1,330 years |

Present-day sea ice extends a bit too far, and the freeze-over threshold sits between 91 and 94%, right where full climate models put it. For zero sunlight we found no published run to compare with: our model reaches −18 °C in Moscow after a month, −6 °C globally after a year while the sea stays warm, complete ocean freeze-over after 13 years, and −171 °C with 44 m of ice after 40 years.

**Left out:** snow on the ice (which slows its growth), clouds as such, carbon dioxide freezing out of the air below −141 °C, and the air itself below about −190 °C.

## On the screen

- **How often.** About 1% of Sun-like stars pass within 100 au of another star in a billion years ([Raymond et al. 2024](https://arxiv.org/abs/2311.12171), at a typical 40 km/s). A closer passage is rarer by the area it has to go through, with the pull of both stars, which bends their paths together. Nobody knows how many dark bodies there are, so for those the app gives no number.
- **"If it came on another day"** repeats the flyby 200 times from every direction and every time of year.
- **Who lives.** At 50 °C day and night with an ordinary 35% humidity, a wet cloth cannot cool below 35 °C and the human body can no longer shed heat ([Sherwood & Huber 2010](https://doi.org/10.1073/pnas.0913352107)). Below −80 °C locally, or −60 °C globally, the app considers survival impossible without heated shelter, a limit of our own set colder than an average August at Antarctica's coldest station.
- **Temperatures above 60 °C** are labelled simply "above 60 °C", because the sea would start boiling away and the model does not include steam.
- **Two suns.** The model works out where both suns stand, how large and bright they look, and what colour they have. Because real days would flicker past at high speed, the time stays fixed at three in the afternoon, and the scene brightens in the dark as human eyes adapt (a thousandth of daylight looks an eighth as bright).
- **Snow and ice.** Sea ice comes directly from the model, while snow on land is drawn wherever it is cold enough, and clouds are drawn until the air dries out.
- **The solar system** uses true distances, while the Sun, visitor and planets are enlarged so they stay visible at that scale.
