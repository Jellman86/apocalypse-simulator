# How fast it runs

The app wants to draw sixty pictures a second on whatever it runs on. It measures how long the graphics card takes for each picture and then works out as many pixels as fit. Unreal turns those into a sharp picture for the whole screen. The writing is always drawn at full size.

| What changes with the machine | |
|---|---|
| Pixels | 35% to 100% of those along each side of the screen on phones and the smallest iPad, 45% to 100% on everything else |
| Clouds and northern lights | Longer steps through them when time is short, shorter ones when there is time to spare |
| Smooth edges | Unreal's older and cheaper way on Apple's chips and small cards, its newest on big ones |
| Shadows, shade in corners | Plainer on phones and tablets. Only where something can throw a shadow, and only of lights bright enough for anybody to notice |
| The simulations | A coarser grid for tsunamis and for an Earth that stops at once where there is little memory |

How fast a card is, the app finds out with a short test when it first starts. After that it goes by the pictures themselves, and starts next time where it ended. **Picture** on the first screen has two other choices: **Save power**, which draws forty a second with less effort, and **Finest**, which works out every pixel however long that takes. When the event is paused and nobody touches anything, thirty a second are enough.

## Measured

We have two of these machines: a laptop with an Apple M5 (10 graphics cores, 2560 × 1664, no fan) and a PC with a Ryzen 7 and an RTX 4070 at 1600 × 1000. This is how long the graphics card takes for one picture with every pixel worked out and nothing left out, in milliseconds. Sixty pictures a second allow it 16.7.

| | M5, 2560 × 1664 | M5, 1600 × 1000 | RTX 4070, 1600 × 1000 |
|---|---|---|---|
| The Earth from space | 56 | 13 | 3.7 |
| Your town, on the ground | 37 | 15 | 3.0 |
| Your town, under the mushroom cloud | 40 | 15 | 3.5 |
| A mushroom cloud, from the air | 53 | 16 | 3.7 |
| The map | 41 | 14 | 3.4 |
| Northern lights from space | 113 | 34 | 5.8 |
| A volcano from space | 58 | 21 | 7.7 |

At the same size and with the same effects the M5 takes about four times as long as the RTX 4070. So the PC draws everything at its best and has time to spare, and the laptop has to make do with fewer pixels.

## Worked out for phones and tablets

**No iPhone or iPad has run this yet.** The M5 stood in for them: the app was made to believe that each picture takes longer, by as much as the other machine is slower and its screen is bigger or smaller, and it then did what it would do there. How much slower comes from 3DMark Wild Life Extreme, the middle one of all results that [UL](https://benchmarks.ul.com) had published on 28 December 2026.

| | Score | Screen | Stands for |
|---|---|---|---|
| iPad (A16, 2025) | 2,651 | 2360 × 1640 | The slowest tablet that Apple sells |
| iPhone 15 (A16, 2023) | 2,887 | 2556 × 1179 | |
| iPhone 17 (A19, 2025) | 4,707 | 2622 × 1206 | |
| iPad Air (M1, 2022) | 4,876 | 2360 × 1640 | |
| iPad Air (M3, 2025) | 5,766 | 2360 × 1640 | |
| Laptop (M5) | 8,603 | 2560 × 1664 | The one that was measured. The score is that of the iPad Pro with the same chip |

Pictures a second, and the share of the pixels along each side of the screen that are worked out for them:

| | iPad 2025 | iPhone 15 | iPhone 17 | iPad Air 2022 | iPad Air 2025 | Laptop M5 |
|---|---|---|---|---|---|---|
| The Earth from space | **42** at 35% | **56** at 35% | **60** at 38% | **60** at 45% | **60** at 45% | **60** at 58% |
| Your town, on the ground | **38** at 35% | **57** at 35% | **60** at 71% | **60** at 45% | **60** at 71% | **60** at 74% |
| Your town, under the mushroom cloud | **38** at 35% | **60** at 35% | **60** at 64% | **60** at 45% | **60** at 59% | **60** at 66% |
| A mushroom cloud, from the air | **41** at 35% | **60** at 35% | **60** at 42% | **60** at 45% | **60** at 45% | **60** at 53% |
| The map | **46** at 35% | **60** at 35% | **60** at 57% | **60** at 45% | **60** at 57% | **60** at 69% |
| Northern lights from space | **34** at 35% | **47** at 35% | **60** at 35% | **40** at 45% | **53** at 45% | **57** at 45% |
| A volcano from space | **41** at 35% | **60** at 35% | **60** at 38% | **60** at 45% | **60** at 45% | **60** at 53% |

The smallest iPad draws about forty a second in most scenes with the fewest pixels allowed, and 34 with the northern lights. The other machines reach sixty almost everywhere. Where the share is small, the picture is a little soft, but the writing never is.

![The same mushroom cloud over Lyon twice, once with every pixel worked out and once as the 2025 iPad would draw it: the ground and the cloud are softer, the names of the towns are as sharp](images/detail.jpg)

What this cannot tell:

- **Heat.** Phones and tablets have no fan and slow down after some minutes. So does the laptop.
- **The kind of chip.** The A16 and A19 can do the same as the M chips, and a benchmark says how fast they are at its own scenes, not at these. Expect the truth to be off by a quarter either way.
- **Room on a phone.** The panels were laid out for a computer and for a tablet held sideways. A phone would need a layout of its own, so the app does not install on one.
- **Older tablets.** Unreal's renderer for computers, which the clouds and the ground are made with, needs an A14 or an M1 at least. The iPad Air of 2020 was the first with one.

## The simulations

They run on the processor, on nearly all of its cores, before the event starts. If you untick **Work everything out before it starts**, they run while you watch and leave a few cores for drawing.

| | M5 | Ryzen 7 | iPad 2025, worked out | iPhone 17, worked out |
|---|---|---|---|---|
| Mushroom cloud of 300 kt, up to 15 minutes | 19 s | 22 s | 50 s | 34 s |
| Air blast of Tunguska in three dimensions | 9 s | 17 s | 22 s | 15 s |
| Tsunami around the world, for one day | 5 s | 9 s | 12 s | 8 s |
| The Earth stops at once: sea and air for five days | 14 s | 24 s | 36 s | 24 s |
| Asteroid of Chicxulub: rock, air and debris | 7 min | 7 min | 18 min | 12 min |

The two on the left were measured with `speed_probe`, a small program that comes with the tests, and with nothing else running. The M5 gets about a third slower once it is hot. For the two on the right the times of the M5 were multiplied by 2.6 and 1.75, which is how much slower those chips are in Geekbench 6 with all cores, by [EveryMac](https://everymac.com/apple-benchmarks/all-current-apple-devices-benchmarks.html): 16,000 points for the M5, 6,065 for the A16 and 9,143 for the A19.

## Measure it yourself

`SIZE=2560x1664 Tools/unreal.sh controls speed` draws each scene in full and as on every machine in the table, and writes the times to `Saved/Logs/controls.log` in lines that start with `SPEED`. On a computer other than an M5, give its score with `IMPACT_SCORE`.
