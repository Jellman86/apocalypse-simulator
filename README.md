<img src="Docs/icon.png" width="96" alt="">

# Common Apocalypse Simulator

A disaster simulator for Unreal Engine 5.9: asteroid impacts, earthquakes, volcanoes, exploding stars, solar storms, a Sun that goes out, passing stars, an Earth that stops turning, a Moon that comes closer and nuclear explosions, on the real Earth. Choose what happens, where it happens and where you are. Watch it play out, then see how far each effect reaches, what happens in your town and when.

<p>
  <img src="Docs/images/giant-asteroid.jpg" width="32%" alt="Earth seen from space. Glowing rock flies up from northern Africa, where an asteroid 500 km wide has hit.">
  <img src="Docs/images/mushroom-cloud.jpg" width="32%" alt="The mushroom cloud of a nuclear bomb over a desert, five minutes after it exploded on the ground.">
  <img src="Docs/images/dinosaur-asteroid.jpg" width="32%" alt="Earth seen from space. A cone of glowing rock rises where the asteroid that ended the dinosaurs has hit.">
  <img src="Docs/images/town-below.jpg" width="32%" alt="Hiroshima six seconds after the bomb. Buildings have fallen and burn between the rivers, with green hills behind.">
  <img src="Docs/images/inside-cloud.jpg" width="32%" alt="A mushroom cloud cut open. Orange air shoots up through the middle, and blue air sinks at the sides.">
  <img src="Docs/images/people.jpg" width="32%" alt="A map of Britain in the dark. Red dots stand for people killed in a war plan of 1980, blue ones for those hurt.">
</p>

**[The guide](Docs/GUIDE.md)** explains every screen with pictures and needs no physics. **[What is new](Docs/NEWS.md)** lists the changes from version to version.

- **Asteroids and comets**, from the size of a car to a small moon: blast, wind, heat, shaking, falling rock, air temperature around the whole planet, and tsunamis when they hit the sea.
- **A comet in pieces**, like the one that hit Jupiter in 1994: up to 60 impacts, minutes or hours apart, while the Earth turns underneath. The map and death counts add them all together.
- **Earthquakes** on any fault you like or on a real plate boundary: how hard the ground shakes and when, how far the land shifts permanently, the tsunami across the oceans, and how many people the shaking kills. Eight real earthquakes are ready to watch, plus three that governments prepare for.
- **Volcanoes**, from Pinatubo to the largest on record: a column of ash that rises as far as its heat takes it, ash over half a continent in the usual winds of that month, glowing ash flows, and the cold years that follow. Pinatubo, Tambora and Toba are ready to watch as they happened, along with Yellowstone as it might.
- **Exploding stars**, near or far: what their rays do to the ozone layer, for how many years, and how quickly you burn in the sun afterwards.
- **Solar storms**: a flash that cuts off radio on the day side, a cloud of gas that takes a day to arrive, northern lights as far south as in 1859, and the pull on power lines. You can also weaken the Earth's own magnetic field first.
- **A passing star**, dark planet or black hole crossing the solar system. Everything pulls on everything else as in reality, so the Earth may keep its orbit, settle into a new one, leave with the star or drift off alone. You see where it goes, two suns in your sky, and how fast your town freezes or burns.
- **An Earth that stops turning.** Nothing could do this, but the sea would follow plain physics: water runs to the poles, London ends up under more than two kilometres of sea, and the seabed dries out around the equator. You choose how much the Earth slows and over how many years.
- **A Moon that comes closer.** Nothing could do this either, though with the Moon where it is today the same model matches tide gauges around the world. The sea follows it round the globe, and at 60,000 km the tides drown land where more than two billion people live.
- **Nuclear weapons**, one or hundreds: blast, burns, radiation, fallout, and how many people live within reach. The slider goes up to the 1,000 and 10,000 megaton bombs planned in 1954 and never built.
- **Nuclear war plans** made public, such as the targets the US Air Force listed in 1956 and the exercises Britain held in the 1980s, each with its source. Smoke from burning cities could dim the Sun for years. The app shows how cold it would get and names the studies that doubt it.

Around the middle of it all:

- **The real town.** In the close-up, the streets, buildings, trees and hills are those that stand there. You see which fall, which burn and which are left.
- **People.** Colour the map by where they live, and watch those killed turn red as the event goes on. A list has the dead [by country](Docs/GUIDE.md#people).
- **The inside of a mushroom cloud.** [Cut it open](Docs/GUIDE.md#inside-a-cloud) and colour it by temperature, by rising and sinking air, or by the dust, water and brown gas in it.

**What would happen to you?** Type your town to see whether you'd live, how much time you'd have, what would kill people, whether going indoors helps, how far away is safe, what happens to nearby towns, and whether it could really happen. One click moves the disaster closer or further away, and maps, charts and tables mark in red [where people start to die](Docs/DEATHS.md#where-people-start-to-die) of heat, cold, blast, water, ash or radiation.

Set the time of day and the clouds over your place, and watch any disaster from there: your town built from its real map, by day, under a grey sky, or at night with its windows lit. You [hear](Docs/SOUND.md) the blast when it gets there.

Asteroids 10 km wide or larger run as a real simulation of the rock: it splashes upwards, rebounds, settles into a crater, rains back down around the globe and heats up the sky as it falls. Smaller ones use published impact formulas. When an asteroid bursts in the air, the app simulates the blast in three dimensions, which gives the fallen forest at Tunguska its butterfly shape straight from the physics. Nuclear explosions use the formulas the US government fitted to its tests, while mushroom clouds for both bombs and asteroids up to 3 km across are simulated from rising hot air. The largest clouds shoot out of the atmosphere, fall back and turn day into night.

Each model has a page with its sources, how well it matches measurements, and its limits:

- **Disasters:** [asteroids](Docs/PHYSICS.md), [a comet in pieces](Docs/COMET.md), [the rock simulation](Docs/FLUID.md), [earthquakes](Docs/QUAKES.md), [tsunamis](Docs/SEA.md), [volcanoes](Docs/VOLCANOES.md), [exploding stars](Docs/STARS.md), [solar storms](Docs/SUN.md), [a Sun that goes out](Docs/OLDSUN.md), [passing stars](Docs/ORBITS.md), [an Earth that stops turning](Docs/STILL.md), [a Moon that comes closer](Docs/MOON.md), [nuclear explosions](Docs/NUCLEAR.md), [several at once](Docs/STRIKE.md) and [the war plans](Docs/SCENARIOS.md)
- **People and the years after:** [where people live](Docs/PEOPLE.md), [how many are killed](Docs/DEATHS.md), [the town around you](Docs/STREETS.md), [the sky above it](Docs/SKY.md), [what you hear there](Docs/SOUND.md), [the dark years after an asteroid](Docs/DARK.md) and [after a nuclear war](Docs/WINTER.md)
- **How far to trust it:** [each number against real events and other studies](Docs/EVIDENCE.md)
- **Where it comes from:** [the papers behind it](Docs/REFERENCES.md)

The app is for education and exploration, not emergency planning. [The plan](Docs/PLAN.md) says what comes next, and [the roadmap](Docs/ROADMAP.md) lists other apocalypses that may follow.

## Install it

**[Download the latest version](https://github.com/Jellman86/common-apocalypse-simulator/releases/latest)**. It is free.

- **Windows** (10 or 11, 64 bit, with a graphics card that can do DirectX 12): open the file that ends in `Setup.exe`. Windows does not know the app yet and shows a blue warning, *Windows protected your PC*. Choose **More info**, then **Run anyway**.
- **Mac** (Apple silicon): open the file that ends in `.dmg` and drag the app to Applications. macOS refuses to open it the first time. Go to **System Settings > Privacy & Security**, scroll down and choose **Open Anyway**.

The warnings come because the app is not signed with a paid certificate. If you would rather check the file first, its SHA-256 checksum is on the download page. The app works without an account and sends nothing about you to anybody. It loads satellite pictures, hills and street maps while you look around, and [you can turn that off](Docs/PRIVACY.md#what-goes-over-the-internet).

Something wrong, or an idea? [Tell us here](https://github.com/Jellman86/common-apocalypse-simulator/issues).

## Build it yourself

You need Unreal Engine 5.9. On a Mac you also need Xcode with the Metal toolchain, then open `Play.command`. On Windows you need Visual Studio 2022, then open `Play.cmd`. Both build the project first.

The branch `main` holds the latest release. Work on the one after it happens on `next`, which may be broken at times.

The app draws as finely as your machine can manage. [How fast it runs](Docs/SPEED.md) compares a phone, tablets, a laptop and a gaming PC.

1. **Start.** Pick a kind of disaster, or a real event such as Chelyabinsk, the end of the dinosaurs, Japan in 2011 or Hiroshima. Real events have an **In reality** page that sets what is known beside what the app says.
2. **Set it up.** Choose the size, material, speed, angle and direction, or the explosive power, height and number of bombs. Type a town name, in English or its local name, or click the map to choose where the disaster happens and where you are. A line at the bottom updates to tell you what to expect.
3. **Simulate.** The events that come with the app are ready within seconds. For your own, the app works everything out first behind a screen of its own formulas that shows how far it has got, and keeps the result for the next time. Then you can watch it, pause it, and look into the aftermath: what happens in your town and when, how many people are killed, how far each effect reaches, and what the whole world notices.

At the top right you choose what the map shows: rings for how far each kind of damage reaches, or colours for blast pressure, wind, air temperature, heat, shaking, debris, tsunami height, radiation, fallout, how many people live there, the chance of dying or when the blast arrives. Point at anywhere on the map to read the value there. Most layers can show either the worst value or the current moment on the clock.

The bar at the bottom controls time: drag it, or click a mark to jump to that moment. It speeds up and slows down on its own depending on how much happens, unless you set a speed yourself. At the right end you switch between the map, the whole planet, a close view and the view from your place.

| Control | Action |
|---|---|
| Drag, arrow keys | Turn the view, or move the map |
| Right button or Shift and drag | Tilt and turn the map, or move sideways |
| Scroll, + and − | Zoom |
| Tab | Hide or show the panels |
| Space | Play or pause |
| R | Watch again from the start |
| M, F, P, H | Map, close up, the whole planet, from your place |
| Esc | Stop choosing a place |

Click any number to type an exact value with its unit, such as `12.5 km` or `3 Mt`.

Asteroids that burst in the air have their blast simulated in three dimensions, and asteroids of 10 km or more have the rock itself simulated. Both finish before the scene starts unless you stop them early or untick **Work everything out before it starts** to watch while they run. Quick formulas fill in first, and a bar at the bottom left says so until the simulation replaces them.

**Save the numbers** writes a JSON summary and tables to `Exports/`, or to a folder called Common Apocalypse Simulator in your Documents once the app is installed (in your Downloads if it comes from the App Store). For a simulated asteroid it adds the simulation's own results, the state of the air and sky, and timelines for both the whole planet and your place. Check the files before you share them, because they include your location.

The app speaks English, German, Spanish, French, Italian, Portuguese, Polish, Japanese and Chinese. It starts in your computer's language, and you can click the language name at the bottom of the first screen to change it. Because an AI model wrote the translations and no native speaker has checked them yet, corrections are welcome.

Your place is stored on your computer only. The app downloads satellite pictures and the shape of the land around the impact and your place from [Mapterhorn](https://mapterhorn.com), and the streets and buildings there from [OpenFreeMap](https://openfreemap.org), so their servers see which areas you look at. Click **About and credits** on the first screen and untick **Load satellite pictures, hills and streets** to stop that.

## Without Unreal

The physics is plain C++ and builds on its own with CMake:

```sh
cmake -S . -B out && cmake --build out && ctest --test-dir out --output-on-failure -LE slow
./out/impactor --preset tunguska --distance 40
./out/impactor --diameter 300 --speed 18 --format effects-csv > effects.csv
./out/fluid_probe 500 20 45 7        # rock simulation: diameter km, speed km/s, angle, particles across
```

`-LE slow` skips two comparisons with real events that simulate many blasts and clouds and take ten minutes or more.

## Credits

Map, satellite pictures, borders and town names come from NASA, Copernicus, Natural Earth and GeoNames, and streets and buildings from OpenStreetMap via OpenFreeMap. See [Art/Source/CREDITS.md](Art/Source/CREDITS.md).
