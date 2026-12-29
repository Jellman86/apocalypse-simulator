# Exploding stars

The program sends the rays of a star to the Earth, works out how much of the ozone layer they destroy and for how long, and says how fast skin burns in the sun afterwards. It is for education and exploration.

Four kinds of event are modelled:

| Kind | Rays, as if they went out evenly all around | How long | How often |
|---|---|---|---|
| Gamma-ray burst that points at us | 5 × 10⁴⁵ J, the usual size in [Thomas et al. 2005](https://arxiv.org/abs/astro-ph/0505472) | 10 seconds | Even odds of one within 6,500 light years in 500 million years ([Piran & Jimenez 2014](https://arxiv.org/abs/1409.2506)) |
| Supernova | 1.8 × 10⁴⁰ J ([Gehrels et al. 2003](https://arxiv.org/abs/astro-ph/0211361)) | 300 days | About two within 326 light years in a million years ([Beech 2011](https://doi.org/10.1007/s10509-011-0873-9)) |
| Supernova that runs into gas and shines in X-rays | 10⁴³ J ([Brunton et al. 2023](https://arxiv.org/abs/2210.11622)) | half a year | nobody knows |
| Flare of a neutron star | 2 × 10³⁹ J ([Hurley et al. 2005](https://doi.org/10.1038/nature03519)) | 0.2 seconds | nobody knows |

## The ozone layer

The gamma rays split nitrogen high in the air, which joins with oxygen, and what forms destroys ozone for years. Thomas et al. 2005 worked this out with a model of the chemistry and winds of the whole atmosphere, for a burst over five latitudes and in four seasons. `Art/star.py` reads the loss by latitude and month off the maps in their Fig. 6, for a burst of 100 kJ/m², and `Content/Data/Ozone.bin` holds the result.

| Part | Method |
|---|---|
| Between their latitudes, seasons and months | Linear interpolation |
| Other strengths | The share of ozone that is left goes with a power of the energy, 0.39. That fits their three runs |
| Below 10 kJ/m², their weakest run | The loss goes with the energy itself. **This is our own assumption** |
| After four years, where their maps end | Decays along the middle of the twenty curves in their Fig. 7 |
| X-rays of a supernova | Weighted at a quarter, since soft X-rays stop higher up ([Brunton et al. 2023](https://arxiv.org/abs/2210.11622), Sect. 2) |

How it compares with the tables that Thomas et al. printed. The figures were read off the maps, so this checks the reading and the power, not the chemistry:

| Rays | World, here | World, theirs | Worst place, here | Worst place, theirs | Years to recover, here |
|---|---|---|---|---|---|
| 10 kJ/m² | 17% | 16% | 28% | 28% | 8.3 |
| 100 kJ/m² | 36% | 36% | 56% | 55% | 9.8 |
| 1,000 kJ/m² | 66% | 65% | 86% | 80% | 11.9 |

## Sunburn

| Part | Method |
|---|---|
| The ozone layer as it usually is | By place and day from [Van Heuklon 1979](https://doi.org/10.1016/0038-092X(79)90060-4), Eq. 4, with its jump at Greenwich spread across 40 degrees |
| UV index at noon | Clear sky at sea level from [Madronich 2007](https://doi.org/10.1111/j.1751-1097.2007.00200.x) |
| Time to redden | 250 J/m² for the fairest skin |

After a burst of the usual size 6,500 light years away, the UV index at noon in Madrid in June goes from between 9 and 10 to between 19 and 20. In the ten years that follow it is above 11, "extreme", on 870 days. The formulas of the UV index were made for the usual range of ozone. After a strong burst they are used far outside it.

## What you see in the sky

| Part | Method |
|---|---|
| Brightness of a supernova | Median for its type in blue light from [Richardson et al. 2014](https://arxiv.org/abs/1403.5755), Table 1 |
| Glow of the air | 0.2% to 4% of the energy of the gamma rays comes down as ultraviolet light: [Smith, Scalo & Wheeler 2004](https://arxiv.org/abs/astro-ph/0308311) |
| Size and colour of the star, colour of the glow | **Drawn.** A real star remains a point |

## The real ones

| | Here | Measured or foretold | Source |
|---|---|---|---|
| Flare of 27 December 2004 | 0.74 mJ/m² | 0.8 mJ/m² | [Palmer et al. 2005](https://arxiv.org/abs/astro-ph/0503030) |
| Burst of 9 October 2022 | 0.18 mJ/m² | 0.22 mJ/m² | [Frederiks et al. 2023](https://arxiv.org/abs/2302.13383) |
| Betelgeuse, against the full moon | 15% | about 11%, a half moon | [Goldberg et al. 2020](https://doi.org/10.3847/2515-5172/ab7c68) |

Energy and distance are measured from the same rays, so the first two check the arithmetic and little else.

WR 104 lies about 8,000 light years away. Pictures of its dust placed its spin axis within 16 degrees of us ([Tuthill et al. 2008](https://arxiv.org/abs/0712.2111)), while a later study of its light puts it near 42 degrees ([Richardson et al. 2026](https://arxiv.org/abs/2602.23606)). Whether it can produce a gamma-ray burst at all is unknown, and the preset assumes that it does and points straight at the Earth.

## Left out

- **Deaths.** Harm plays out over years through sunburn, eye damage, crop loss and harm to plankton, with no solid basis for a death count.
- **Brown haze and nitric acid rain.** Thomas et al. find a few percent less sunlight, mostly near the poles.
- **Cosmic rays.** Those of a supernova arrive thousands of years after its light ([Brunton et al. 2023](https://arxiv.org/abs/2210.11622)). They do harm of their own, which is not in any number here.
- **Electronics and satellites.**
- **Rays that go on for months.** Their harm is spread out evenly over that time, even though the runs the model reads from had the rays arrive all at once.
