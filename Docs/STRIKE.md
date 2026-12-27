# Several nuclear explosions at once

`Strike` takes any number of bursts, each with a place, a weapon and a time, and says what they do together. [NUCLEAR.md](NUCLEAR.md) covers a single one. [SCENARIOS.md](SCENARIOS.md) covers the published plans that `readWars` turns into bursts.

## What adds up and what does not

| Effect | With several bursts |
|---|---|
| Blast, heat | The strongest at that place counts. Damage from a second, weaker blast is left out. |
| Radiation in the first minute | Doses add up. |
| Fallout | Dose rates and doses add up, each from the time it arrives. |

Each burst is worked out as if the others were not there. In reality the first explosion can destroy the next warhead, blow dust in its way or shield places behind its cloud.

## Groups of weapons

`spread` puts the same weapon down many times in a honeycomb that grows outwards from the middle. `touchingSpacing` is the distance at which the 5 psi circles just touch, the pattern the US Congress study of 1979 used for ten weapons over Leningrad. Real target lists aim at particular places, so this is a stand-in for "many weapons on one city", not a plan.

## Dead and injured

[DEATHS.md](DEATHS.md) has the shares for blast, burns and radiation, and how well they match Hiroshima and Nagasaki.

The people come from the [population grid](PEOPLE.md). Each cell counts once, by the worst that reaches it from any burst, so overlapping circles count nobody twice. Cells are looked at in nine parts, about 300 m wide.

### Against the study of 1979

[OTA] counts the blast alone. Our numbers are for the people who live there now, by all effects of the first day at night.

| | Killed, [OTA] | Killed, now |
|---|---|---|
| Leningrad, 1 Mt in the air | 890,000 | 900,000 |
| Leningrad, 9 Mt in the air | 2,460,000 | 2,700,000 |
| Leningrad, ten of 40 kt | 1,020,000 | 1,100,000 |
| Detroit, 1 Mt in the air | 470,000 | 161,000 |
| Detroit, 1 Mt on the ground | 220,000 | 89,000 |

Detroit has changed: within 2.7 miles the study counted 320,000 people, and the grid for 2025 has about 100,000.

## Fallout outlines

`plumes` draws where someone who stays outdoors for the first 24 hours gets 5, 1 or 0.1 Gy. On a map this is a long shape downwind, not a ring. It assumes one steady wind, as [NUCLEAR.md](NUCLEAR.md) explains. Real fallout follows winds that change with height, place and time, so the true shape is patchy and bent.

## On the map

`reach` works out what to draw for all bursts together:

- **Rings** follow the outside of all circles of one kind. Parts of a circle inside another are left out. People inside several circles count once.
- **Fallout** is added up on a grid of up to 1500 by 1500 cells. The line runs where the sum over all bursts crosses the level. For one burst the area agrees with `plumes` within 2%, and with three overlapping ones the dose along the line is within 5% of its level.

## Published plans

`readWars` fills in what a source leaves open, and the game says so:

- **Height of an air burst:** the height at which 5 psi reaches furthest.
- **Several weapons on one town:** spread out with touching 5 psi circles.
- **Times:** weapons that share a time window go off one after another through it.
- **No time given:** all at once.

People are counted as they live today, not in the year of the plan.

## Source

[OTA] US Congress, Office of Technology Assessment (1979), *The Effects of Nuclear War*, [chapter II](https://atomicarchive.com/resources/documents/pdfs/7906.pdf).

`Tests/StrikeTests.cpp` checks all of this. On an Apple M5 it takes 1 ms to count the dead of one burst, 0.1 s for 1,088 of them, and less than 1 ms to work out one place under all of them. The whole map takes about 10 ms for one burst and 2 s for 1,088.
