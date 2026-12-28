<img src="Docs/icon.png" width="96" alt="">

# Common Apocalypse Simulator

A simulator of asteroid impacts, earthquakes, volcanoes, exploding stars, solar storms, passing stars, an Earth that stops turning, a Moon that comes closer and nuclear explosions for Unreal Engine 5.9. Choose what happens, where on the real Earth, and where you are. Watch it, then read off how far each effect reaches and what happens in your town, with the time of each.

<p>
  <img src="Docs/images/giant-asteroid.jpg" width="32%" alt="Earth seen from space. Glowing rock flies up from northern Africa, where an asteroid 500 km wide has hit.">
  <img src="Docs/images/mushroom-cloud.jpg" width="32%" alt="The mushroom cloud of a nuclear bomb over a desert, five minutes after it exploded on the ground.">
  <img src="Docs/images/dinosaur-asteroid.jpg" width="32%" alt="Earth seen from space. A cone of glowing rock rises where the asteroid that ended the dinosaurs has hit.">
</p>

**[The guide](Docs/GUIDE.md)** explains every screen, with pictures, and needs no knowledge of physics.

- **Asteroids and comets**, from the size of a car to a small moon: blast, wind, heat, shaking, falling rock and air temperature around the whole planet, and tsunamis when they land in the sea.
- **Earthquakes** on any fault you like, or on the real contact between two plates: how hard the ground shakes and when, how far the land moves for good, the tsunami across the oceans, and how many people the shaking kills. Eight real ones are ready to watch, and three that governments prepare for.
- **Volcanoes**, from Pinatubo to the largest there have been: a column of ash that rises to where its heat takes it, ash over half a continent with the usual winds of the month, glowing flows, and the cold years that follow. Yellowstone is ready to watch as it might happen, next to Pinatubo, Tambora and Toba as they did.
- **Exploding stars**, near or far: what their rays do to the ozone layer, for how many years, and how fast you burn in the sun afterwards.
- **Storms from the Sun**: a flash that cuts off radio on the day side, a cloud of gas that takes a day to arrive, northern lights as far south as they came in 1859, and the pull on power lines. You can also weaken the Earth's own magnetic field first.
- **A passing star**, or a dark planet or black hole, that comes through the solar system. Everything pulls on everything else, as in reality: the Earth may keep its place, end up on a new orbit, go along with the star or drift off alone. You see where it goes, two suns in your sky, and how fast your town freezes or burns.
- **An Earth that stops turning.** Nothing could do this, but the sea would follow plain physics: it runs to the poles, London ends up under more than two kilometres of water, and the floor of the sea falls dry around the equator. You choose how much it slows and over how many years.
- **A Moon that comes closer.** Nothing could do this either. The sea follows it round the globe, and at 60,000 km the tides drown land where more than two billion people live. The same model, with the Moon where it is, gives the tides that gauges around the world measure.
- **Nuclear weapons**, one or hundreds: blast, burns, radiation and fallout, and how many people live within reach.
- **Nuclear war plans** that have been made public, such as the targets the US Air Force listed in 1956 or the exercises Britain held in the 1980s, each with its source. The smoke of the burning cities could dim the sun for years: the program shows how cold it would get if it does, and says who doubts it.

Asteroids of 10 km or more run as a real simulation of the rock: it splashes, rebounds, settles into a crater and rains back down around the globe, and the sky heats up as it falls. Smaller ones use published impact formulas, and the blast of those that burst in the air is simulated in three dimensions, so the fallen forest at Tunguska takes the shape of a butterfly without anybody drawing one. Nuclear explosions use the fits to test data that the US government published, and their mushroom clouds are simulated: hot air rises, and the shape follows.

Each model has a page with its sources, how well it matches measurements, and its limits: [asteroids](Docs/PHYSICS.md), [the fluid simulation](Docs/FLUID.md), [nuclear explosions](Docs/NUCLEAR.md), [tsunamis](Docs/SEA.md), [earthquakes](Docs/QUAKES.md), [volcanoes](Docs/VOLCANOES.md), [exploding stars](Docs/STARS.md), [storms from the Sun](Docs/SUN.md), [a Sun that goes out](Docs/OLDSUN.md), [passing stars and an Earth without its Sun](Docs/ORBITS.md), [an Earth that stops turning](Docs/STILL.md), [a Moon that comes closer](Docs/MOON.md), [several explosions and war plans](Docs/STRIKE.md), [the war plans themselves](Docs/SCENARIOS.md), [the dark years after an asteroid](Docs/DARK.md) and [after a nuclear war](Docs/WINTER.md), [where people live](Docs/PEOPLE.md), [the town around you](Docs/STREETS.md) and [how many are killed](Docs/DEATHS.md). [How far to trust each number](Docs/EVIDENCE.md) compares all of it with real events and other studies. It is for education and exploration, not emergency planning. [The plan](Docs/PLAN.md) says what comes next, and [the roadmap](Docs/ROADMAP.md) which other apocalypses may follow.

## Run it

You need Unreal Engine 5.9. On a Mac you also need Xcode with the Metal toolchain: open `Play.command`. On Windows you need Visual Studio 2022: open `Play.cmd`. Either builds the project first.

It draws as finely as the machine can manage. [How fast it runs](Docs/SPEED.md) compares a phone, tablets, a laptop and a gaming PC.

1. **Start.** Pick an asteroid, an earthquake, a volcano, an exploding star, a solar storm, a Sun that goes out, a passing star, an Earth that stops turning, a Moon that comes closer, a nuclear weapon or a nuclear war, or watch a real event such as Chelyabinsk, the end of the dinosaurs, Japan in 2011 or Hiroshima. Real events have a page called **In reality** that sets what is known beside what the app says.
2. **Set it up.** Size, material, speed, angle and direction, or the explosive power, the height and how many bombs. Type a town (in its usual spelling with Latin letters) or click the map to choose where it comes down and where you are. A line at the bottom says what to expect as you change things.
3. **Simulate.** The app works everything out first, behind a screen full of its own formulas. Then set it off and watch, stop the time, and look into the aftermath: what happens in your town and when, how many people are killed, how far each effect reaches, and what the whole world notices.

At the top right you choose what the map shows: a ring for how far each kind of damage reaches, or colours for blast pressure, wind, air temperature, heat, shaking, debris, tsunami height, radiation, fallout, the chance of dying or when the blast arrives. Point at the map to read the value there. Most can be shown at their worst or at the moment on the clock.

The bar at the bottom has the time. Drag it, or click a mark to go to that moment. The speed adjusts itself unless you set it. Beside it you switch between the map, a close view, and the view from your place.

| Control | Action |
|---|---|
| Drag, scroll | Turn or move, and zoom |
| Space | Play or pause |
| R | Watch again from the start |
| M, F, P, H | Map, close up, the whole planet, from your place |
| Esc | Stop choosing a place |

Click any number to type an exact value with its unit, such as `12.5 km` or `3 Mt`.

Asteroids that burst in the air have their blast simulated in three dimensions, and those of 10 km or more have the rock itself simulated. Both are worked out before it starts. You can stop them early, or untick **Work everything out before it starts** and watch while they run. The first numbers then come from quick formulas, and a bar at the bottom left says so until the simulation has replaced them.

**Save the numbers** writes a JSON summary and tables to `Exports/`, or to a folder called Common Apocalypse Simulator in your Documents once the app is installed. For a simulated asteroid it adds the simulation's own results, the state of the air and sky, and the whole planet and your own place over time. The files say where your place is, so look at them before you share them.

The app speaks English, German, Spanish, French, Italian, Portuguese, Polish, Japanese and Chinese. It starts in the language of your computer. Click the name of the language at the bottom of the first screen to change it. The translations were made by an AI model and nobody who grew up with those languages has read them yet, so corrections are welcome.

Your place is remembered on your computer only. The app downloads satellite pictures of the ground around the impact and your place from [EOX](https://cloudless.eox.at), and the streets and buildings around your place from [OpenFreeMap](https://openfreemap.org), so their servers see which areas are looked at. Click **About and credits** on the first screen and untick **Load satellite pictures and streets** to stop that.

## Without Unreal

The physics is plain C++ and builds on its own with CMake:

```sh
cmake -S . -B out && cmake --build out && ctest --test-dir out --output-on-failure -LE slow
./out/impactor --preset tunguska --distance 40
./out/impactor --diameter 300 --speed 18 --format effects-csv > effects.csv
./out/fluid_probe 500 20 45 7        # rock simulation: diameter km, speed km/s, angle, particles across
```

`-LE slow` leaves out two comparisons with real events that simulate many blasts and clouds. They take ten minutes or more.

## Credits

Map, satellite pictures, borders and town names come from NASA, EOX, Natural Earth and GeoNames, and streets and buildings from OpenStreetMap by way of OpenFreeMap. See [Art/Source/CREDITS.md](Art/Source/CREDITS.md).
