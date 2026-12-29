<img src="Docs/icon.png" width="96" alt="">

# Common Apocalypse Simulator

A disaster simulator for Unreal Engine 5.9: asteroid impacts, earthquakes, volcanoes, exploding stars, solar storms, passing stars, an Earth that stops turning, a Moon that comes closer and nuclear explosions, on the real Earth. Choose what happens, and where, and where you are. Watch it, then read off how far each effect reaches, what happens in your town, and when.

<p>
  <img src="Docs/images/giant-asteroid.jpg" width="32%" alt="Earth seen from space. Glowing rock flies up from northern Africa, where an asteroid 500 km wide has hit.">
  <img src="Docs/images/mushroom-cloud.jpg" width="32%" alt="The mushroom cloud of a nuclear bomb over a desert, five minutes after it exploded on the ground.">
  <img src="Docs/images/dinosaur-asteroid.jpg" width="32%" alt="Earth seen from space. A cone of glowing rock rises where the asteroid that ended the dinosaurs has hit.">
</p>

**[The guide](Docs/GUIDE.md)** explains every screen, with pictures, and needs no knowledge of physics. **[What is new](Docs/NEWS.md)** lists the changes from version to version.

- **Asteroids and comets**, from the size of a car to a small moon: blast, wind, heat, shaking, falling rock and air temperature around the whole planet, and tsunamis when they land in the sea.
- **A comet in pieces**, like the one that hit Jupiter in 1994: up to 60 impacts, minutes or hours apart, while the Earth turns underneath them. The map and the deaths add up all of them.
- **Earthquakes** on any fault you like, or on a real plate boundary: how hard the ground shakes and when, how far the land moves for good, the tsunami across the oceans, and how many people the shaking kills. Eight real earthquakes are ready to watch, and three that governments prepare for.
- **Volcanoes**, from Pinatubo to the largest on record: a column of ash that rises as far as its heat takes it, ash over half a continent with the usual winds of the month, glowing ash flows, and the cold years that follow. Pinatubo, Tambora and Toba are ready to watch as they happened, and Yellowstone as it might.
- **Exploding stars**, near or far: what their rays do to the ozone layer, for how many years, and how fast you burn in the sun afterwards.
- **Solar storms**: a flash that cuts off radio on the day side, a cloud of gas that takes a day to arrive, northern lights as far south as in 1859, and the pull on power lines. You can also weaken the Earth's own magnetic field first.
- **A passing star**, or a dark planet or black hole, that crosses the solar system. Everything pulls on everything else, as in reality: the Earth may keep its orbit, end up on a new one, leave with the star or drift off alone. You see where it goes, two suns in your sky, and how fast your town freezes or burns.
- **An Earth that stops turning.** Nothing could do this, but the sea would follow plain physics: it runs to the poles, London ends up under more than two kilometres of water, and the floor of the sea falls dry around the equator. You choose how much it slows and over how many years.
- **A Moon that comes closer.** Nothing could do this either. The sea follows it round the globe, and at 60,000 km the tides drown land where more than two billion people live. The same model, with the Moon where it is, gives the tides that gauges around the world measure.
- **Nuclear weapons**, one or hundreds: blast, burns, radiation and fallout, and how many people live within reach. The slider goes on to the 1,000 and 10,000 megatons that were planned in 1954 and never built.
- **Nuclear war plans** that have been made public, such as the targets the US Air Force listed in 1956 or the exercises Britain held in the 1980s, each with its source. The smoke of the burning cities could dim the Sun for years: the app shows how cold it would then get, and names the studies that doubt it.

**What would happen to you?** Type your town, and the app answers what everybody asks: whether you would live, how much time you would have, what would kill people, whether going indoors helps, how far away is safe, what happens to the towns nearby, and whether it could really happen. One click moves the disaster nearer or further away. Maps, charts and tables mark in red [where people start to die](Docs/DEATHS.md#where-people-start-to-die) of heat, cold, blast, water, ash or radiation.

Set the time of day and the clouds over your place, and look at any of it from there: a town built from its real map, by day, at night with its windows lit, or under a grey sky. You [hear](Docs/SOUND.md) the blast when it gets there, and not before.

Asteroids of 10 km or more run as a real simulation of the rock: it splashes, rebounds, settles into a crater and rains back down around the globe, and the sky heats up as it falls. Smaller ones use published impact formulas. When one bursts in the air, its blast is simulated in three dimensions, so the fallen forest at Tunguska takes the shape of a butterfly without anybody drawing one. Nuclear explosions use the formulas that the US government fitted to its tests. Mushroom clouds are simulated, those of bombs and those of asteroids up to 3 km across: hot air rises, and the shape follows. The largest shoot out of the atmosphere, fall back, and turn day into night.

Each model has a page with its sources, how well it matches measurements, and its limits:

- **Disasters:** [asteroids](Docs/PHYSICS.md), [a comet in pieces](Docs/COMET.md), [the rock simulation](Docs/FLUID.md), [earthquakes](Docs/QUAKES.md), [tsunamis](Docs/SEA.md), [volcanoes](Docs/VOLCANOES.md), [exploding stars](Docs/STARS.md), [solar storms](Docs/SUN.md), [a Sun that goes out](Docs/OLDSUN.md), [passing stars](Docs/ORBITS.md), [an Earth that stops turning](Docs/STILL.md), [a Moon that comes closer](Docs/MOON.md), [nuclear explosions](Docs/NUCLEAR.md), [several at once](Docs/STRIKE.md) and [the war plans](Docs/SCENARIOS.md)
- **People and the years after:** [where people live](Docs/PEOPLE.md), [how many are killed](Docs/DEATHS.md), [the town around you](Docs/STREETS.md), [the sky above it](Docs/SKY.md), [what you hear there](Docs/SOUND.md), [the dark years after an asteroid](Docs/DARK.md) and [after a nuclear war](Docs/WINTER.md)
- **How far to trust it:** [each number against real events and other studies](Docs/EVIDENCE.md)

It is for education and exploration, not emergency planning. [The plan](Docs/PLAN.md) says what comes next, and [the roadmap](Docs/ROADMAP.md) which other apocalypses may follow.

## Run it

You need Unreal Engine 5.9. On a Mac you also need Xcode with the Metal toolchain: open `Play.command`. On Windows you need Visual Studio 2022: open `Play.cmd`. Either builds the project first.

It draws as finely as the machine can manage. [How fast it runs](Docs/SPEED.md) compares a phone, tablets, a laptop and a gaming PC.

1. **Start.** Pick a kind of disaster, or a real event such as Chelyabinsk, the end of the dinosaurs, Japan in 2011 or Hiroshima. Real events have a page called **In reality** that sets what is known beside what the app says.
2. **Set it up.** Size, material, speed, angle and direction, or the explosive power, the height and how many bombs. Type the name of a town, in English or as it is called there, or click the map to choose where it happens and where you are. A line at the bottom says what to expect as you change things.
3. **Simulate.** The app works everything out first, behind a screen full of its own formulas that says how far it has got. Then watch it, pause it, and look into the aftermath: what happens in your town and when, how many people are killed, how far each effect reaches, and what the whole world notices.

At the top right you choose what the map shows: a ring for how far each kind of damage reaches, or colours for blast pressure, wind, air temperature, heat, shaking, debris, tsunami height, radiation, fallout, the chance of dying or when the blast arrives. Point at the map to read the value there. Most can be shown at their worst or at the moment on the clock.

The bar at the bottom has the time. Drag it, or click a mark to go to that moment. It runs faster or slower by itself, depending on how much happens, unless you set the speed. At the right end you switch between the map, the whole planet, a close view and the view from your place.

| Control | Action |
|---|---|
| Drag, scroll | Turn or move, and zoom |
| Space | Play or pause |
| R | Watch again from the start |
| M, F, P, H | Map, close up, the whole planet, from your place |
| Esc | Stop choosing a place |

Click any number to type an exact value with its unit, such as `12.5 km` or `3 Mt`.

Asteroids that burst in the air have their blast simulated in three dimensions, and those of 10 km or more have the rock itself simulated. Both are worked out before it starts. You can stop them early, or untick **Work everything out before it starts** and watch while they run. The first numbers then come from quick formulas, and a bar at the bottom left says so until the simulation has replaced them.

**Save the numbers** writes a JSON summary and tables to `Exports/`, or to a folder called Common Apocalypse Simulator in your Documents once the app is installed. For a simulated asteroid it adds the simulation's own results, the state of the air and sky, and the whole planet and your own place over time. The files include your location, so look at them before you share them.

The app speaks English, German, Spanish, French, Italian, Portuguese, Polish, Japanese and Chinese. It starts in the language of your computer. Click the name of the language at the bottom of the first screen to change it. The translations were made by an AI model and no native speaker has checked them yet, so corrections are welcome.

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
