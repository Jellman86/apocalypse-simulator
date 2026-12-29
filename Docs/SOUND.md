# Sound

Watch from your place and you hear what reaches you there, right when it arrives. A bomb 12 km away flashes in silence, and the bang arrives 32 seconds later.

Nothing is recorded. [`Sound.cpp`](../Source/ImpactCore/Private/Sound.cpp) adds up the pressure at your ears, in pascals, from what the rest of the model works out for that place. Then it removes what people cannot hear and turns the rest down for a loudspeaker.

## What you hear

| | Where it comes from |
|---|---|
| **A blast** | Pressure, length, wind and arrival of the model. The front rises in 1 ms at 1 pound per square foot (48 Pa), and faster in proportion when it is stronger: [PCBoom, Eq. 28 and 29](https://ntrs.nasa.gov/citations/20220007177), measured on sonic booms and blast waves. That is why a near blast cracks and a far one thuds. Behind the front the pressure follows [Friedlander (1946)](https://doi.org/10.1098/rspa.1946.0046). |
| **The hiss behind it** | Turbulent air scatters the front. How strong that is follows Crow's law, (0.7 ms / time)^(7/12), which [flights have confirmed](https://ntrs.nasa.gov/citations/20050182123) with 0.2 to 1.2 ms. |
| **The thunder of a meteor** | The model knows how much energy the body loses at each height. That energy is shared among 40 pieces that go off along the path, each with its own way to you. For Chelyabinsk the main bang comes after 136 s, 40 km away, and the pieces are spread over 49 s. |
| **Wind** | 84.9 dB at 10 miles per hour and 120.3 dB at 60, [measured in the ears of a cyclist](https://doi.org/10.1177/0194599817715250). |
| **An earthquake** | Ground that moves pushes the air above it, with a pressure of density × speed of sound × speed of the ground ([Krenz et al. 2023](https://doi.org/10.1785/0120220225)). Rock [swallows fast shaking](https://doi.org/10.1785/BSSA0740051969), so what is left is a rumble below 40 Hz. Small loudspeakers cannot play that, headphones can. |
| **Falling stones** | As many, as large and as fast as the debris that the model lets fall. |

Direction works too: turn around and the bang shifts to the other ear, up to 0.66 ms later at the far side.

## How loud

The blast of a bomb a few kilometres away has 180 dB. No loudspeaker can do that and nobody should want it to. So every 30 dB are played as 10, all the way from a breeze to a blast. Deep, middle and high tones are turned down separately, as an ear does it, so that a window can still be heard to rattle in an earthquake.

After a bang it takes a while before you hear the wind again. That is on purpose.

## What is drawn

These are our own, because no measurement settles them or the model does not say:

- a 4 m/s breeze and its gusts on a usual day
- the number of pieces a meteor trail is split into
- how loudly houses creak and rattle, and how much of a stone's energy turns into sound
- how long an impact shakes the ground, from first waves until the slowest strong ones pass
- how long hearing stays dulled after a blast

## What is missing

Echoes from hills and houses, fires, sirens, waves, and the way that wind and warm layers bend sound over long distances. In 1883 people heard Krakatau 4,800 km away. This model does not do volcanoes yet.

When a blast or an earthquake reaches you, the view shakes with it. **What to show** has a switch for that, and one for the sound.

Sound plays only from your place, not in the map, close-up or space views.

## How it is checked

[`SoundTests.cpp`](../Tests/SoundTests.cpp) verifies blast peak, duration and rise time, wind loudness against the cyclist measurements, delay between both ears, and loudspeaker loudness caps. Run `sound_tests FILE.wav near` to render a clip you can listen to. Other options are `far`, `wind`, `quake`, `stones` and `meteor`.
