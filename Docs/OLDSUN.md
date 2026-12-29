# The Sun goes out, or changes

The Sun cannot go out like a lamp: the heat inside it would keep it shining for millions of years. It does change slowly, though, and the same sums say what happens then. The physics is in `ImpactCore`: `SunYears`, which runs the climate of [the passing star](ORBITS.md#the-freezing-frost) with another amount of light.

You choose how much of today's sunlight remains in the end (0 to 110%), how long the change takes (at once, or evenly over up to 200 years), the starting season, and your place.

## The light

- **It takes 8 min 19 s** for light to get from the Sun to the Earth, so we see the Sun go out that much later. The clock starts at that moment.
- **The planets go out after it.** The Sun's final light has to reach them and bounce back, so Jupiter winks out 70 to 87 minutes after the Sun and Saturn 2.4 to 2.7 hours later, depending on where they sit on their orbits. The stars stay.
- **Then only starlight is left**, 2 billionths of sunlight. After half an hour in the dark, human eyes can make out snow-covered ground by starlight, and the app follows that.
- **How bright the Sun was and will be:** `light = 1 / (1 + 0.4 (1 − age / 4.57 billion years))` ([Gough 1981](https://doi.org/10.1007/BF00151270)). The Sun was a tenth fainter 1.27 billion years ago, will be a tenth brighter in 1.04 billion years, and shone at 71% of today's brightness when newly formed.

## The cold

Land, sea, ice and air are followed as described [for the passing star](ORBITS.md#the-freezing-frost). Nothing is tuned for this case. The first ten days are done day by day, because land cools fastest then.

If the Sun vanishes in mid-June:

| After | World average | |
|---|---|---|
| before | 15.6 °C | As every June. Averaged over the year it is 14 °C, because the land of the north is so much warmer in summer |
| 1 week | 11.3 °C | The middle of Siberia is 29 °C colder than usual, the middle of the Pacific 0.7 °C |
| 1 month | 6.0 °C | |
| 3 months | −0.3 °C | London has stayed below freezing since day 50 or so |
| 1 year | −7.5 °C | |
| 5 years | −19.5 °C | |
| 10 years | −80 °C | |
| 13 years | | The last open sea freezes over |
| 20 years | −158 °C | The ice on the Atlantic is 26 m thick. Carbon dioxide snows out of the air below −141.4 °C |
| 60 years | −177 °C | The ice is 61 m thick, with the sea still liquid below it |

In the end only the heat from inside the Earth is left, 92 thousandths of a watt per square metre ([Davies & Davies 2010](https://doi.org/10.5194/se-1-5-2010)). Ground that has to radiate just that is 36 K, or −237 °C. Long before that the air itself lies on the ground as snow, and the app does not go that far.

**You often read that it would be −18 °C within a week and −73 °C within a year.** That leaves out the sea. Its water has to cool to freezing before ice can close it off, and until then it warms the air above it.

## A fainter or a brighter Sun

| Sunlight left | After it has settled |
|---|---|
| 50% | The whole sea frozen after about 25 years, then −105 °C |
| 80% | After about 60 years |
| 90% | After 170 to 200 years, then −78 to −80 °C |
| 94% | A quarter of the sea frozen, and it stays like that |
| 95% | 3.6 °C |
| 105% | 20.7 °C |
| 110% | 26.5 to 29 °C after 400 years |

A slightly fainter Sun is enough to freeze everything because ice reflects sunlight back to space: more ice means less heat, which grows more ice.

## How good is it?

| | Here | Elsewhere |
|---|---|---|
| Sunlight below which everything freezes | between 90 and 94% | 92% in a 3-D model ([Wolf et al. 2017](https://arxiv.org/abs/1702.03315)), 91 to 92% in [CCSM4](https://doi.org/10.5194/cp-8-907-2012) |
| Warming at 110% | about 12 °C | The same 3-D model stays below 42 °C up to 112%, warmer than here |
| Land in the middle of a continent after three weeks without sunlight | 25 to 55 °C colder (Siberia, June) | 36 °C colder under thick smoke (Turco et al. 1983, *Science* 222, 1283) |
| Ice on the open ocean | 1.00 to 1.02 of Stefan's law | `thickness = √(2 k · cold · time / (ρ L))` |
| Dry ice | −141.4 °C | [Span & Wagner 1996](https://doi.org/10.1063/1.555991), equation 3.12, at the 43 Pa of carbon dioxide in the air |

**What is left out.** Clouds that thicken or clear, and changes in wind and ocean-current paths (here they only diffuse heat from warm regions to cold). With a brighter Sun, the oceans begin to boil away once the Earth absorbs 375 W/m², near 110% ([Leconte et al. 2013](https://arxiv.org/abs/1312.3337)), which is where the slider stops. Above about 30 °C, real warming is likely to be stronger than shown.

**Deaths** are not counted. Instead, the app tells you whether anyone could live at your place using the same limits as for the passing star.
