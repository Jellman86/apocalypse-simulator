# Guide to the Common Apocalypse Simulator

This guide is for anyone using the app with no background in physics. Words in **bold** match what is written on screen.

1. [What it is](#1-what-it-is)
2. [Your first simulation](#2-your-first-simulation)
3. [The settings](#3-the-settings)
4. [Reading the results](#4-reading-the-results)
5. [The colours of the map](#5-the-colours-of-the-map)
6. [Time, views and keys](#6-time-views-and-keys)
7. [Real events](#7-real-events)
8. [Saving, languages and privacy](#8-saving-languages-and-privacy)
9. [Questions](#9-questions)

## 1. What it is

The app shows what happens when an asteroid hits the Earth, a fault breaks, a volcano erupts, a star explodes, a storm comes from the Sun, another star passes by, the Earth stops turning, the Moon comes closer or a nuclear weapon goes off. You choose what happens, where on the real Earth, and where you are. It then says what reaches your place, when, and how many people die.

It is for learning and exploring. **Do not use it to plan for an emergency.** Some numbers are accurate to within about a quarter while others are rough guesses, and [how far to trust each number](EVIDENCE.md) compares them with real events.

<p>
  <img src="images/dinosaur-asteroid.jpg" width="49%" alt="Earth seen from space. A wide cone of glowing rock rises from the place where an asteroid has hit.">
  <img src="images/mushroom-cloud.jpg" width="49%" alt="A white mushroom cloud over a brown desert. The ground below it is dark and red in circles.">
</p>

*Left: the asteroid that ended the dinosaurs, minutes after it hit. Right: a nuclear bomb in a desert, five minutes after it exploded on the ground.*

## 2. Your first simulation

Here you'll drop an asteroid 1 km wide into the Atlantic Ocean and see what happens in Lisbon.

![The first screen. On the left are a box for your town, five buttons under What if it happened to you, and the list of disasters. On the right is the Earth.](images/start.jpg)

If you're in a hurry, type your town under **Your place** and click one of the buttons under **What if it happened to you?**, such as **A nuclear bomb overhead**. The app sets everything up and opens [Your place](#your-place).

1. Start the app and click **An asteroid or comet**, under **Make your own**. The settings open with the asteroid that ended the dinosaurs.
2. Click the number beside **Size**, type `1 km` and press Enter. You can also drag the slider below it.
3. Click the box under **Hits**, type `38, -30.5` and press Enter to pick a spot in the Atlantic by latitude and longitude. The box now says the sea is 1.8 km deep there. You can also type a town name or click the map.
4. Click the box under **You are in**, type `Lisbon` and press Enter. A yellow dot marks your place.
5. Watch the lines above the main white button. They update to tell you what to expect as you change things.

![The settings of an asteroid of 1 km that comes from the west at 20 km/s. A dotted line shows its way to a place in the Atlantic, and a yellow dot marks Lisbon.](images/settings-asteroid.jpg)

6. Click **Work it out**. The app works everything out first, and a ring and bar show how far it has got.
7. Click **Simulate** to watch the asteroid come in from close up.
8. Click **Map** at the bottom right to see everything from above.

![The results one hour after the impact. A white circle labelled The blast is here now has spread over the Atlantic but has not reached Lisbon. The list on the left says what happens in Lisbon and when.](images/results-place.jpg)

The list under **What happens here, in order** walks through what happens at your place. In Lisbon you hear a boom after 1 hour and 31 minutes, and the tsunami (a series of long, powerful waves) arrives after 3 hours. Click any line in the list to jump to that moment.

The large headline says you'd survive, though that does not count people who drown in the tsunami because nobody can tell how many would get away in time. Check **Does a tsunami get here?** as well.

Once the event has played out, the map comes up, with the list of colours at the right to show what happened where. **The aftermath** panel takes you to your place or any other. **Play again** goes back to the view you watched from. You can also drag the time bar back to any moment.

**Change settings** takes you back to try something else. **Start again** takes you to the first screen and asks first whether to throw the results away.

### The loading screen

![The loading screen. Formulas scroll past a turning Earth made of points of light, inside a ring that shows how far the work has got.](images/loading.jpg)

Lines appear on the left as the app works things out, beside the formulas it is running with coloured numbers from your event. A few of the messages are jokes, though those are left out for real events where people died.

The ready-made events are ready within seconds, and so is anything you have simulated before. For your own, a small bomb takes seconds and a large asteroid several minutes. Click **Start now** to watch right away while slower parts such as the tsunami finish in the background. If the main impact is still being simulated, **Stop here and play** stops it early and shows what is ready so far, with a note about which numbers are missing. **Work out the rest** restarts the full run, and **Cancel** takes you back.

If you'd rather not wait at all, click **Settings** at the bottom of the first screen and untick **Work everything out before it starts**. The simulation then runs while you watch, which can stutter on a slower computer.

## 3. The settings

There are twelve kinds of disaster, all under **Make your own** on the first screen. **All disasters** at the top of the settings takes you back there.

You can drag every slider, click a word below it, or click the number and type. Type the unit too, for example `300 m` or `12.5 km`. If the app cannot read what you typed, it shows an example in red.

### An asteroid

| Setting | What it changes |
|---|---|
| **Size** | This matters most. An asteroid twice as wide weighs eight times as much and brings eight times the energy. The picture below the slider puts it next to something you know. |
| **Made of** | **Ice**, **Rubble**, **Stone** or **Iron**. Weak material breaks up high in the air. Iron is heavy and tough, so even small pieces reach the ground. Your choice also sets a typical speed. |
| **Speed** | In kilometres per second (km/s). Twice the speed means four times the energy. |
| **Angle** | 90° is straight down. A shallow angle makes a small asteroid burst higher up, while a large one digs a smaller crater with a blast that reaches further to some sides than others. |
| **Comes from** | The direction it comes from. Changing this turns the shape of the damage on the map. |
| **Hits** | Where it comes down. On land it can dig a crater, while in the sea it opens a hole in the water and sends out tsunamis. |
| **You are in** | Your place. It does not change the impact, only what the app tells you about. |
| **Set the distance from you** | Places the event at the distance and direction you choose, such as 10 km north of your town. You'll find it on every disaster that happens at one spot on the Earth. |

**Time of day and clouds there** sets the light at your place by the hour by the Sun and whether the sky is clear, partly cloudy or overcast. It only affects what you see from your place. Real events start at the hour they actually happened, and at night the Moon is always full so you can still see. While watching, both controls are also at the top right of **From your place** ([where the light comes from](SKY.md)).

What the asteroid is made of changes a lot. A stone 60 m wide coming in at 17 km/s and 45° bursts about 5 km up and leaves no crater. An iron one of the same size reaches the ground and digs a crater almost 2 km wide.

**More settings** has the mass, density (how heavy it is for its size), strength, ground type, water depth and exact spot. You can leave all of them alone. For asteroids of 10 km or more on land or in shallow water, you also find **Detailed impact simulation**. Higher detail shows more, but it takes longer.

From about half a kilometre across, an asteroid's cloud does not stop where weather clouds do. It shoots out of the atmosphere, falls back within twenty minutes and spreads across more than a thousand kilometres.

![The cloud of an asteroid of 500 m three minutes after it hit Chicago, seen from space. It stands far above the curve of the Earth.](images/plume.jpg)

From a town 130 km away, it fills the sky within minutes and turns day into night.

![The same cloud one minute after the impact, above the roofs of Milwaukee.](images/plume-from-town.jpg)

### An earthquake

| Setting | What it changes |
|---|---|
| **Magnitude** | How much energy is set free. Each whole step, say from 6 to 7, means 32 times the energy. |
| **How the ground breaks** | **Plates** is where one plate of the Earth's surface slides under another, which causes the strongest earthquakes and most tsunamis. **Sideways**, **Up** and **Down** are the other ways two sides of a fault can move. |
| **Depth** | Where the break starts. A deep quake shakes a wide area less strongly. |
| **Fault runs towards** | The direction of the fault. It starts with the direction of the nearest edge between two plates, and the line below says how far away that edge is. Far from any edge, it is a guess. You do not see this setting for **Plates**, because the app knows the real shape of the plates. |
| **Starts under** | Where the break starts. The fault breaks outwards from there in both directions, over hundreds of kilometres in a large earthquake. |

If the sea floor moves, a tsunami follows. The death count covers shaking only and leaves out the tsunami.

![The earthquake of 2011 off Japan, almost three minutes after it began. Northern Japan is coloured purple, brightest near the coast, and an outline in the sea shows the part of the fault that breaks.](images/earthquake.jpg)

Here the map is coloured by **Shaking** with **Now** selected, so the coloured patch grows as waves in the ground travel outwards.

### A volcano

| Setting | What it changes |
|---|---|
| **Molten rock** | How much comes out, in cubic kilometres. Pinatubo had 5 in 1991. |
| **Lasts** | Eruption length. The same rock in less time drives a taller column of ash. |
| **Erupts in** | The month. The app uses the usual winds of that month to carry the ash away. |
| **Erupts at** | Anywhere you like, with a list of well-known volcanoes below. |

**More settings** has the sulphur dioxide, which turns into a high haze that dims the Sun and decides how cold the world gets. It also sets the share of rock blown out as ash. The rest runs over the ground as glowing flows that kill everybody they reach.

Death counts assume nobody left in time, though at real volcanoes most people did.

![Pinatubo about half an hour into its eruption, from close up. A flat white cloud with ripples on top covers the land around the volcano.](images/volcano.jpg)

The ash rises until it is no lighter than the air around it, then spreads out flat. At Pinatubo this cloud grew wider than Ireland within a few hours.

### An exploding star

| Setting | What it changes |
|---|---|
| **Gamma-ray burst**, **Supernova** or **Flare** | What kind of explosion it is. |
| **How far away** | Distance in light years (ly), the distance light travels in a year. |
| **Strength** | How strong it is next to a usual one of its kind. You find it in **More settings**, next to the time of year. |
| **Right above** | The spot on the Earth directly beneath the star. The far side is shielded at first. |

The star kills nobody at once. Its rays destroy part of the ozone layer, and the Sun burns more strongly for years. The page **Your place** says how much more.

![The Earth after a burst of gamma rays from the star WR 104. It is coloured by how strongly the midday sun burns, from brown in the north to bright yellow near the equator.](images/exploding-star.jpg)

### A storm from the Sun

| Setting | What it changes |
|---|---|
| **Flare** | The flash of X-rays that arrives first and cuts off long-distance radio on the day side. X10 is ten times as strong as X1, and M1 is ten times weaker. |
| **Speed of the cloud** | How soon the cloud of gas arrives and how hard it hits. |
| **Its magnetic field** | How strongly it points south. This matters most, because a cloud that points north does next to nothing. |
| **Night** or **Day** | Whether it is dark at your place at the height of the storm, since northern lights only show in the dark. |

In **More settings** you can weaken the Earth's own magnetic field. At a tenth of today's strength, the lights of a strong storm reach the equator.

Nobody dies of the storm itself. Instead, the app compares the pull on power lines at your place against the 1989 storm that knocked out Quebec's grid.

![Green and red curtains of light fill the night sky above Quebec. The list on the left says that the power could fail for hours or longer.](images/solar-storm.jpg)

This is the storm of 1859 as you would see it from Quebec on a clear night. The lights are green 100 to 150 km up, and red above 200 km.

### The Sun goes out

| Setting | What it changes |
|---|---|
| **Final sunlight** | From none to 110% of today's. The line below notes when the Sun was that faint, or will grow that bright. |
| **How long that takes** | All at once, or steadily over up to 200 years. |
| **Begins in** | The season, which decides which half of the world still holds summer warmth in the ground. |

If the Sun went out, we'd see it eight minutes later, and the planets would blink out one by one as its last light reached them and bounced back. Only the stars would remain.

![Cape Town at noon, two months after the Sun went out. The sky is black with stars, and windows are lit all the way up the hill.](images/sun-out.jpg)

The Earth cools more slowly than popular accounts suggest: the world drops 4 °C after a week, 23 °C after a year and 95 °C after ten, because the oceans hold heat back until they freeze over after 13 years. **Whole world** plots the curve, and the map shows the ice spreading.

Try 90% as well. A tenth less light is enough to freeze the whole Earth, because ice reflects the light that is left. [How it is worked out](OLDSUN.md) compares this with large climate models.

### A passing star

| Setting | What it changes |
|---|---|
| **How heavy** | From a planet like Jupiter to a black hole 20 times as heavy as the Sun. Anything below 80 Jupiters is too light to shine. |
| **Dead and dark** | A burnt-out star or black hole instead of a shining one. It pulls just as hard without warming us. |
| **How close to the Sun** | At its nearest point. The Earth sits 150 million km from the Sun. |
| **Speed** | Far from the Sun. The slower it is, the longer it pulls at us. |
| **Random side and day** | Lets chance pick where it approaches from and where the Earth sits on its orbit at that moment. |

As you move the sliders, the solar system on the right updates live, and the lines above the main white button tell you what becomes of the Earth and how often such a star would pull it away from the Sun. In **More settings** you can pick the date and direction yourself.

![The solar system a year after a star took the Earth along. A blue line shows the new orbit of the Earth around the other star, and Saturn drifts away.](images/passing-star.jpg)

![Two suns in the sky above Cape Town, some days after the star was closest.](images/two-suns.jpg)

Both pictures show a star as heavy as the Sun passing through and carrying the Earth away with it.

Of all the disasters here that could physically happen, this is the least likely: a flyby this close is not expected even once in the whole age of the universe.

### The Earth stops turning

| Setting | What it changes |
|---|---|
| **Final speed** | How fast the Earth still turns once it stops slowing. At 0 it stands still, so a day lasts a year and the Sun rises in the west. |
| **Slowly** or **At once** | Slowly takes years, so people could move. At once stops the Earth from one moment to the next. |
| **How long that takes** | From 1 to 200 years of steady slowing. |

The sea bulges around the equator because the Earth turns. When the Earth slows down, the water runs to the poles. Look at it from space or on the map, where you can colour the world by height above the new sea and by air pressure. **From your place** shows the water coming, if it reaches your town.

![The Earth from space after it has come to rest. Between Asia and Australia the sea has given way to land.](images/earth-stops.jpg)

If the Earth stops **at once**, only the rock stops. People, houses, the air and the sea keep moving east, as fast as a jet plane or faster. The app works out where the sea and the air go for five days, though hardly anybody lives through the first second. **From your place** shows the dust that this wind strips off the ground, and then the sea.

![The Earth from space three hours after a sudden stop. Water covers all of Africa, and only the outlines of its countries are left to see.](images/sudden-stop.jpg)

Nothing we know of could do this. [How it is worked out](STILL.md) lists what is left out, above all the weather.

### A broken comet

| Setting | What it changes |
|---|---|
| **Pieces** | From 2 to 60. |
| **How they come down** | **Over days**: the Earth catches the comet and pulls it apart so the pieces return one by one, as on Jupiter in 1994. Because the Earth turns in between, each piece hits another country on the same latitude. **Within minutes**: the comet comes straight off its solar orbit and strikes in a line across half the Earth. |
| **From the first to the last** | How long the impacts last when they fall over days. |
| **Size of each piece** | All pieces are the same size. The line above the main white button says how wide the whole comet was. |

The other settings match a single asteroid and apply to the first piece, from which the app works out where the rest land.

The scene, timeline and story of your place follow one piece at a time. Click **Previous** and **Next** at the top of the results, or click a numbered dot on the map, to step through the others. The map, damage totals and years after combine every piece, and the app flags which one is worst for your town.

![The map after 20 pieces of a comet have hit the Earth, coloured by blast pressure. Bright spots lie on one line from the Atlantic over Spain and the Mediterranean to Central Asia.](images/comet.jpg)

[How it is worked out](COMET.md)

### The Moon comes closer

| Setting | What it changes |
|---|---|
| **Final distance** | From today's 384,400 km down to 20,000 km. The line above the main white button says how wide the Moon would look and how hard it would pull on the sea. |
| **How long it takes to arrive** | From 1 to 30 days. The app then runs for nine more days. |

The closer the Moon gets, the harder it pulls on the sea: halving the distance makes the pull eight times as strong. Because water has to surge around continents to follow it, tides pile up in some places and barely reach others. **Whole world** lists the largest cities, and on the map you can colour the sea by height and the land by how deep it has flooded.

![The Earth from space with the Moon beside it, and water over the coasts.](images/moon-tides.jpg)

**From your place** shows the Moon at its true width alongside the rising water. A close Moon often passes across the Sun and turns the sky dark for a while.

![The Moon over a town, many times as wide as today.](images/moon-rises.jpg)

At 42,300 km the Moon goes round at the same speed the Earth turns, so it stays over one spot. Closer than that, it rises in the west.

Nothing we know of could do this. [How it is worked out](MOON.md) checks the model against today's tides and notes what is left out.

### A nuclear bomb

![The settings of a weapon of 800 kilotons that explodes on the ground in Lyon. Rings on the map show how far each effect reaches, and yellow lines show the fallout blowing east.](images/settings-weapon.jpg)

| Setting | What it changes |
|---|---|
| **Explosive power** | How much energy the bomb sets free, compared with TNT: 1 kiloton (kt) is as much as 1,000 tonnes of TNT, and 1 megaton (Mt) is 1,000 kilotons. The Hiroshima bomb had 16 kt, and the largest ever tested had 50 Mt. The slider goes up to 10,000 Mt, which was planned once and never built. |
| **Weapons in service today** | A list of real weapons. Click one to use its power. The exact figures are secret, so these are estimates. |
| **Explodes** | **In the air** flattens the most houses and usually makes little fallout. **On the ground** digs a crater and produces heavy fallout. Above 100 Mt you also choose whether an air burst aims **For its blast** or **For its heat**, which reaches furthest from much higher up. |
| **Wind** and **Blows towards** | Where the fallout blows and how fast. Shown only when there is fallout. |
| **How many bombs** | From 1 to 500 of the same kind. The app spreads them out over the place you chose. |
| **Where it explodes** | A town, coordinates or a click on the map. Defaults to 10 km east of your place, or New York if you haven't set one. |

Fallout is radioactive dust carried downwind for hours after an explosion, and it can kill people far from the bomb. Above 100 Mt there is no fallout map because most of the dust would spread around the whole world.

### A war plan

![The list of war plans. Britain, exercise Square Leg, 1980 is chosen, with 129 weapons. The map of Britain is covered with small rings, and yellow outlines of fallout reach over the sea to the east.](images/settings-war.jpg)

These twelve plans are attacks that governments drafted on paper between 1956 and 1982. None happened, and six are attacks on a single city.

Because each plan fixes where the bombs fall, you choose only the plan and your place. Death counts are for the people living there today, not when the plan was written. After clicking **Simulate**, the **Damage** page explains what the plan contains, what we had to assume, and where it comes from.

## 4. Reading the results

Results have up to four pages, linked below the headline.

[**Your place**](#your-place) covers you and your town.

**Damage** covers the event itself: how many people are killed, its energy beside other events, the crater, the mushroom cloud drawn to scale beside Mount Everest, and how far each effect reaches.

**Whole world** appears when an event reaches that far. For an asteroid it shows how much warmer the air gets on average, the worst effects at several distances, and tsunami arrival times at ports worldwide. After a large eruption or a nuclear war it shows how much colder the world gets, for how many years, and who doubts it.

Asteroids around 300 m across or larger do the same, as soot from fires, fine dust and sulphur dim the Sun for years. Under **The years after** you can see how much of each enters the sky, how dark it gets and how cold. Because those amounts are deeply uncertain, the app always shows a range. Click **See where it gets coldest** for a map, or read [how it compares with large climate models](DARK.md).

**In reality** appears for real events only (see [part 7](#7-real-events)).

![The Damage page for a bomb of 300 kilotons on the ground in Lyon. A list with boxes to tick stands on the left, and the same effects are rings on the map, each with a red label for the share of people who die.](images/results-damage.jpg)

### Your place

![The page Your place for a bomb above Lyon. A red line says You would die. Below it are a hundred small figures, most of them red, and a list of questions with short answers.](images/your-place.jpg)

This page starts with whether you would survive. The hundred small figures below it stand for the people around you, and the red ones die on the first day.

Then come the questions most people ask. Each has a short answer on the right, and clicking it opens the full answer. You only see the ones that fit the event.

| Question | What you find |
|---|---|
| **How much time would I have?** | How long until the first deadly effect reaches you, and what it is. |
| **What would kill people here?** | Each effect that kills, when it gets here, and how many it kills. |
| **Does a tsunami get here?** | When it arrives and how deep the water gets. |
| **Does going indoors help?** | How many die indoors compared with outdoors. |
| **How far away is safe?** | The nearest town where hardly anybody dies, with **See what happens there** to jump to it. |
| **What happens to nearby towns?** | Five surrounding towns and how many die in each. Click one to open its page. |
| **When does the fallout fade?** | The radiation dose outdoors and in a basement after a nuclear explosion that makes fallout. |
| **What about the years after?** | How much colder it gets, month by month. |
| **Would the power go out here?** and **Would phones and radio work?** | What a solar storm does to power, phones and radio. |
| **When would it be normal again?** | How long the ozone layer or weather takes to recover. |
| **What if it happened here?** | Moves the event right above you, or 10 to 1,000 km away, and works it out again. |
| **Could this really happen?** | How often an event like this happens. |

While you look at another town, **Back to** takes you home again. **Change** beside the town name lets you type a new one or click the map.

Below the questions sits a list of what you notice in order, with timestamps, plus charts for large impacts such as air temperature on the first day.

Remember that these answers come from a rough model. In a real emergency, follow official advice.

### The rings

Each ring shows how far one kind of damage reaches: outside **Most windows shatter, 9.5 km**, fewer windows break. Distances are measured from the centre, so a crater 210 m wide is listed at about 100 m.

| Colour | Kind of damage |
|---|---|
| White | The crater and the fireball |
| Blue | Blast: a wall of pressed air that breaks windows and houses |
| Red | Heat that burns skin |
| Pink | Radiation in the first minute of a nuclear explosion |
| Green | Shaking of the ground |
| Yellow | Fallen debris after an impact, or fallout after a nuclear explosion |

Fallout is a long shape on the side the wind blows to, not a ring. Its number is how far it reaches.

Some rings for an asteroid have two numbers, such as **250 to 470 km**. When an asteroid comes in at an angle, its blast is an oval, and these are its shortest and longest reach.

The **Damage** page lists more rings than the map shows. Tick a box to see one.

### The red labels

**Inside: 28 to 41% die** on a ring means that out of everyone living inside that ring, between 28 and 41 in 100 are killed by all effects combined.

- Most of those deaths happen closer to the middle, not on the ring itself. If the label goes on with **near the edge**, that is the share close to the ring.
- The number counts all effects together, not just the one named on the ring. Broken windows did not kill 28% of those people.
- The low number is for night, when most people are indoors. The high number is for a sunny afternoon, when many are outdoors in sight of the fireball. For asteroids there is one number, for a mix of people indoors and outdoors.

Death counts cover the first day only and are rough guides: they leave out tsunamis, fallout, city fires, hunger and disease, and assume nobody is warned or takes cover. See [How many are killed](DEATHS.md) for the details.

### Units

| Unit | What it measures |
|---|---|
| kPa (kilopascal) | Extra air pressure in a blast. Small windows start breaking at 0.7 kPa, most shatter at 6.9 kPa, and wooden houses collapse at 26.8 kPa. |
| Gy (gray) | Radiation dose. Without medical care, 4.5 Gy kills most people and 1 Gy makes some ill. 1 Gy equals 1,000 mGy. |
| kW/m² (kilowatts per square metre) | How strong heat is. Strong sunshine is 1 kW/m². |
| kJ/m² and MJ/m² (kilojoules and megajoules per square metre) | How much heat arrives in all. 1 MJ is 1,000 kJ. |
| Strength 1 to 12 | How hard the ground shakes, from unfelt at 1 to nothing left standing at 12. |

## 5. The colours of the map

Click **Map**, then look at **Colour the map by** at the top right. It starts on **Damage rings** and lets you switch to a single effect, such as **Blast pressure**, **Wind**, **Shaking**, **Tsunami**, **Fallout** or **Chance of dying**, or **Nothing** for the plain map.

![The Atlantic coloured by the height of the tsunami, brightest around the impact. A label at the pointer says 5.8 m, and the scale at the top right has a mark at the same value.](images/map-colours.jpg)

- **Read the scale.** It sits below the name you picked. Brighter colours mean more, except in **When the blast arrives**, where brighter means sooner.
- **Look for red.** A dashed red line on the map and scale marks where people start to die, and a thick line marks where most people do. Charts use the same two lines. Effects that kill nobody by themselves, such as northern lights, have neither ([where the limits come from](DEATHS.md#where-people-start-to-die)).
- **Point at a place.** Move the pointer over the map to read the value there and often what it does (in the picture, the water peaks 5.8 m above normal). With **Damage rings**, it names the nearest town and every ring containing that spot.
- **At its worst** shows the highest value at each place over the first day, even if places peak at different times.
- **Now** shows the current moment on the clock. Press play to watch the colours move.

You see **At its worst** and **Now** only when the app tracks how a value changes with time. Tsunamis have them, but nuclear explosions do not.

A grey name means that effect does not happen, or that the app does not work it out for this event.

### People

**People** shows where they live: the lighter the land, the more people on each square kilometre. Press play, and dots turn red for those killed and blue for those hurt. Where one person in ten is killed, one dot in ten is red.

The counts below the scale follow the clock. Click **In the end** for how it turns out, and point at the map to read a single place. The countries that lose the most people are listed with their numbers.

![Great Britain and its neighbours in shades of grey, lightest where most people live. Red and blue dots cover the cities of England and Scotland after a war plan of 1980. A list on the right counts 11 million killed.](images/people.jpg)

Blue only appears for nuclear explosions, because the app does not work out how many are hurt by anything else ([where the numbers come from](PEOPLE.md)).

### Hills and mountains

The close-up and the view from your place show the land as it lies, with a point about every 6 metres near the middle and fewer further out. How sharp the hills are depends on what each country has measured.

![Hiroshima six seconds after the bomb, from above the river. Many buildings have fallen and some burn. Behind them green hills rise under a round white cloud.](images/town-below.jpg)

**The numbers assume level ground.** A real mountain shelters what is behind it, as in Nagasaki, and reflects the blast onto the slope that faces it. The app leaves both out. The land is also level where an asteroid melts the ground, where one falls into the sea, and where the sea comes over the land.

To switch the hills off, open **What to show** and untick **Hills and mountains**.

### Inside a cloud

A mushroom cloud, or the ash column of a volcano, can be cut open to show what the simulation knows about it. Click **Close up**, then **Look inside the cloud** at the top right, and pick what to colour it by:

- **Temperature**, from the fireball down to the frozen air high up.
- **Rising and sinking air.** Hot air shoots up through the middle and comes back down around the outside. That is what rolls the cloud into a ring.
- **Turbulence:** how fast the small eddies spin that stir cold air into the cloud.
- **Dust and smoke**, **Water droplets** and **Brown gas**, by weight in each cubic metre of air.

![The cloud of a bomb of 300 kilotons above Lyon, cut open 40 seconds after it exploded. Orange air shoots up through the middle, and blue air sinks on both sides.](images/inside-cloud.jpg)

The half facing you is taken away, and it stays that way when you turn the view. Streaks show which way the air moves. Point at the cloud to read the value at that spot and how high it is. **As it looks** closes the cloud again.

The folds along the edge of the cloud are drawn. Everything else on the cut comes from the simulation ([how that works](NUCLEAR.md#the-mushroom-cloud)).

## 6. Time, views and keys

![A mushroom cloud above Lyon, ten minutes after a bomb exploded on the ground. The bar at the bottom has the clock, the timeline and the views.](images/close-up.jpg)

From left to right, the bar at the bottom holds:

- **Play and pause**, the round white button.
- **The clock** shows how long before or after the event you are.
- **The timeline.** Drag the white dot to any moment, or click a mark to jump there. Early moments get more space because more happens then.
- **The speed of time.** The app adjusts it automatically and slows down when a lot happens. **170×** means 170 times real time. Click **Slower** or **Faster** to pick a speed yourself, and **Choose the speed for me** to hand it back.
- **The view.** **Map** looks down from above. **Planet** shows the whole Earth from the side, for asteroids of 1 km or more. **Close up** shows the event from the side. **Solar system** shows the Sun, the planets and a passing star from far away: drag to turn it, and scroll to zoom in. **From your place** shows what you would see from where you are, with the [real streets and buildings](STREETS.md) around you.

<p>
  <img src="images/town-flash.jpg" width="49%" alt="A dome of white light stands behind the dark roofs of Lyon.">
  <img src="images/town-blast.jpg" width="49%" alt="A round cloud of fog hides the fireball above the roofs of Lyon.">
</p>

*Lyon, 4.6 km from a bomb of 300 kilotons. Left: a third of a second after it exploded. Right: 15 seconds later, once the blast has gone past.*

From your place you also **hear** the event: the bang when it reaches you, wind, earthquake rumble and falling stones on roofs. It is much quieter than reality, with the loudest sounds turned down most ([how the sounds are made](SOUND.md)). Switch sound off by unticking **Sound** under **What to show**, or **Play sound** under **Settings** on the first screen. Untick **Shake the view** to stop the view shaking with the ground or blast.

### Looking around

Drag the picture to turn it, or to move the map. With the right mouse button, or while you hold Shift, dragging does something else:

- **Map:** it tilts and turns, so you can look across the land instead of straight down.
- **Close up:** you move sideways over the ground.
- **Planet:** you look past the Earth, out into space.

The dial at the bottom left turns and tilts every view, and its **N** shows where north is. Hold it down to keep turning. Once you have turned a view, **Reset the view** beside the dial puts it back. Below the dial you can zoom, and on the map you can jump to your place or to where the event happens.

### More room for the picture

Each panel has a small arrow on its edge. Click it to fold the panel away, and click it again to bring it back. Without the bar at the bottom, a small button to play and pause and the clock stay in the corner. The Tab key hides or shows all the panels at once.

Under **What to show** at the top right you can hide items such as place names or the mushroom cloud.

Keys are also listed under **Settings** on the first screen.

| Mouse or key | What it does |
|---|---|
| Drag | Turns the view, or moves the map |
| Right button and drag, or Shift and drag | Tilts and turns the map, or moves you sideways in the close-up |
| Arrow keys | Turn the view, or move the map. With Shift they do the same as Shift and drag |
| Scroll, or + and − | Zooms in and out |
| Tab | Hides or shows the panels. While you type in a box, it goes to the next one |
| Space | Starts the simulation once everything is worked out, then pauses and resumes it |
| Enter | Starts the simulation once everything is worked out |
| R | Plays everything again from the start |
| M | Map |
| F | Close up |
| P | The whole planet |
| H | From your place |
| Esc | Stops choosing a place on the map, or cancels loading |

## 7. Real events

Click **Real events** on the first screen to see 26 events, from the northern lights of May 2024 to the asteroid that ended the dinosaurs 66 million years ago. Click one, and the app starts to work it out.

Then click **In reality**. On the left is what is known, and on the right is what the app says about the same thing.

![The page In reality for Hiroshima. Two columns compare what is known with what the simulation says, for example 86% and over 99% killed within 1 km.](images/in-reality.jpg)

At Hiroshima the app says brick buildings collapse out to 1.4 km, when the real figure was 1.34 km. It also says over 99% of the people within 1 km die, when in fact it was 86%. The app makes the radiation too strong, and it does not know about thick walls and cellars that saved people.

You can't compare total deaths directly because the app counts the people who live in Hiroshima today.

For events where many people really died, the results open on this page first.

If you change any setting, **In reality** disappears because it is no longer the same event. The settings say so, and **Back to what happened** undoes the change.

**What if** has 26 more events that have not happened. Some will one day, such as the next great earthquake off the Pacific Northwest or the explosion of the star Betelgeuse. Others just missed us, like the solar storm of July 2012. In some a star or a lost planet passes through the solar system, and each time the Earth meets a different fate. In others the Earth stops turning, the Moon comes closer or the Sun changes. The last one, an asteroid 500 km wide, is far larger than any that comes near the Earth. Most of them have an **In reality** page too, with what is known.

## 8. Saving, languages and privacy

![The bottom of the results after a click on Save the numbers. Below the button it says Saved. Show the folder.](images/saved.jpg)

**Save the numbers** writes files you can open in other programs, and **Saved. Show the folder** opens where they went: a folder called Common Apocalypse Simulator in your Documents, your Downloads if you got the app from the App Store, or `Exports` when running from source. Wait until the progress bar above the button clears, or you'll only save the first estimates.

| File | What is in it |
|---|---|
| `summary.json` | The settings and headline results |
| `effects_by_distance.csv` | Blast, heat and more, from near to far. You can open it as a table. |
| `explosions.csv` | Nuclear weapons: every bomb with its location |
| `entry.csv` | Asteroids: the path down through the air |
| `years_after.csv` | Large asteroids and nuclear wars: how much colder it gets and how much sunlight is left, month by month |
| `tsunamis.csv` | Waves from impacts: when they reach each port and how high they are |

For asteroids of 10 km or more, up to four extra files come from the detailed simulation.

**Save the picture** saves what you see as an image, without the buttons. It puts what the picture shows and how long after the event on the image, and saves it in the same folder.

**Look at the files before you share them.** They record your place, and a picture may show it.

**Languages.** The app speaks English, German, Spanish, French, Italian, Portuguese, Polish, Japanese and Chinese. It starts in your computer's language, and you can click the language name at the bottom left of the first screen to change it. An AI model made the translations and no native speaker has checked them yet. Towns use each language's GeoNames entry, so you can search for München, Munich or ミュンヘン, and the local name always works as well.

**Your place** stays on your computer. The app remembers it for the next time.

**Satellite pictures** and the shape of the land come from [Mapterhorn](https://mapterhorn.com), and the streets and buildings around your place come from [OpenFreeMap](https://openfreemap.org). Their servers can see which areas you look at. To stop this, click **About and credits** at the bottom of the first screen and untick **Load satellite pictures, hills and streets**. The app remembers that choice, and you find the same switch under **What to show** in the results. Without them, the map is less sharp, the land is level and the town around you is an invented one.

## 9. Questions

Anything else? [Help](SUPPORT.md) explains what to do if something goes wrong.

### How do I leave the full screen, or close the app?

On a Mac, move the pointer to the top of the screen until the menu bar appears. The green button there switches between the full screen and a window, and the app opens the same way the next time. Cmd+Q closes the app.

On Windows, F11 toggles between full screen and a window, and Alt+F4 closes the app.

### Can I use it with a screen reader?

On a Mac, turn on VoiceOver before you start the app. It reads all text, buttons, sliders and tick boxes, and lets you use them. The map and pictures have no spoken description, but **Your place** says in words what happens there and when.

### Why does it say "still simulating"?

You see this when you have unticked **Work everything out before it starts**, and while the cold years after a war or an asteroid are still being worked out. Some things take a few seconds and others several minutes. A bar at the bottom left says what the app is doing and roughly how long is left. You can keep using the app, and **still simulating…** appears where each number will go.

### Why does the picture get less sharp now and then?

The app aims for 60 frames a second. When a large cloud is heavy for your graphics card, it draws fewer pixels and sharpens again once it can, while keeping text sharp throughout. To choose for yourself, open **Settings** at the bottom of the first screen: **Save power** is easier on a battery, and **Finest** draws every pixel however long that takes. No result number depends on it, and [how fast it runs on different machines](SPEED.md) has measured times.

### Why do the numbers change after a while?

First you see quick estimates from formulas, and then a slower, better simulation finishes in the background and replaces them. The change can be large. For Tunguska, the formula says windows break out to 175 km, while the simulation says 369 km and the real distance was 300 to 400 km.

### Why is a value blank or missing?

Because the app does not work it out, and it never writes zero when it means "not worked out". For example, an asteroid that bursts in the air also gives off heat, and people near Chelyabinsk got mild sunburn. The app cannot simulate that yet, so **Heat flash** stays grey.

### Why does Tunguska look like a butterfly?

In 1908 an asteroid burst above a forest in Siberia. It came in at an angle, so it gave its energy to the air along a sloping line rather than at one point. The blast was strongest on both sides of that line. The fallen forest had the shape of a butterfly, and the strongest wind in the simulation has two wings as well. Nobody drew that shape, because it comes straight out of the simulated air.

![The strongest wind at Tunguska. Two bright green areas lie on both sides of the white line that marks the asteroid's path, like the wings of a butterfly.](images/tunguska.jpg)

### How accurate is it?

That depends on what you ask. These five rows come from [the page about the evidence](EVIDENCE.md), which has many more:

| What | Known | The app | Difference |
|---|---|---|---|
| Width of Meteor Crater in Arizona | 1,200 m | 1,176 m | 2% less |
| Blast in the city of Chelyabinsk, 2013 | 3.2 kPa, give or take 0.6 | 2.4 kPa | 26% less |
| Forest felled at Tunguska, 1908 | 2,150 km² | 1,770 km², if trees fall in a wind of 35 m/s (126 km/h) | 18% less |
| Radiation 1 km from the bomb at Hiroshima | 3.9 Gy | 9.4 Gy | 2.4 times as much |
| Waves of the 2011 tsunami in harbours far from Japan | measured at 185 places | | 2.4 times too high, on average |

Trust these most: the width of craters on land, the blast of nuclear weapons where it damages houses, and when a blast or a tsunami arrives. Trust these least: the blast and the burns from asteroids that reach the ground, waves in harbours, where fallout lands, how hot the air gets around the world, and the number of dead.

---

The ground in the pictures is from Mapterhorn (contains modified Copernicus Sentinel data) and from NASA. Hills are from Mapterhorn too, made from many open maps of heights. Streets and buildings are from OpenFreeMap © OpenMapTiles, with data from OpenStreetMap. See [all credits](../Art/Source/CREDITS.md).
