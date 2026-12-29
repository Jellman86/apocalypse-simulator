# Historical war scenarios

`Content/Data/Wars.tsv` holds twelve nuclear attacks imagined on paper between 1956 and 1982. None happened. They come from exercises, declassified studies and one report to the US Congress, and let the app show what those papers would have meant for real towns.

`Art/wars.py` builds the file from data typed straight into it so every line can be checked against its source, and `Tests/wars_check.py` checks the result.

    uv run Art/wars.py
    uv run Tests/wars_check.py

## Rules for this data

- Every scenario comes from a published or declassified source, and all are more than 40 years old. There are no present-day plans or target lists.
- Nothing is invented or filled in silently: where a source leaves a gap, the value stays blank or is marked as assumed.
- Positions match the town or named site to within about 1 km. Where a source lists several aim points in one city, only their count is kept.
- Multiple weapons on one line do not fall on the exact same spot. The app spreads them over the town and says that it does.

## The file

The file is plain text with tabs between the fields. The first line gives the number of scenarios. The scenarios follow, one per line, and then the weapons, one line for each place and kind of burst.

| Scenario field | Meaning |
|---|---|
| id | Short name used by the weapon lines |
| short name | For the menu |
| year | Of the exercise or study |
| description | One or two sentences |
| source, link | Where it comes from |
| documented | What the source gives |
| assumed | What we filled in |

| Weapon field | Meaning |
|---|---|
| scenario | The id above |
| place | Town or site |
| latitude, longitude | Degrees, two decimals |
| yield | Kilotons, of each weapon |
| burst | `air` or `ground` |
| height | Metres, blank when the source does not give it |
| weapons | How many go off at this place |
| minutes | After the start (`9`, or `5-15` for a window), blank when the source does not say |
| assumed | Which of `position`, `yield`, `burst` and `weapons` are ours |
| note | Extra detail, or blank |

A blank never means zero. An air burst with no height gets one from the app, such as the height where 5 psi reaches furthest, and that height counts as an assumption too.

## Summary

| Scenario | Places | Weapons | Megatons | How solid |
|---|---|---|---|---|
| Square Leg, 1980 | 98 | 129 | 201.5 | Places and bursts good, most yields assumed |
| Hard Rock, 1982 | 53 | 54 | 48.0 | Places good, most yields assumed |
| Britain, 1972 list | 106 | 107 | 107 | Places very good, number of weapons is a minimum |
| Britain, 1967 list | 91 | 370 | 189 | From one book, which disagrees with itself on the count |
| Warsaw Pact exercise, 1965 | 12 | 13 | 5.1 | Very good, but only part of the plan has places |
| US Air Force study, 1956 | 367 | 1,088 | 323 | Places very good, weapons blacked out |
| Detroit and Leningrad, 1979 | 1 each | 1 or 10 | 0.4 to 25 | Very good. Six separate cases |

## Square Leg, Britain, 1980

**What it was.** A September 1980 home defence exercise in which officials practised running the country after a nuclear attack.

**Sources.**
- Duncan Campbell published a map of England and Wales in [New Statesman, 3 October 1980](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1980/WW3.pdf) and one of Scotland in [New Statesman, 6 March 1981](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1981/Scotland%27s%20nuclear%20targets.pdf).
- He added details in [Square Leg Caught Out](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1980/Square%20Leg%20Caught%20Out.pdf) and [Target Britain](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1980/Target%20Britain.pdf).
- South Yorkshire County Council described the attack in a [booklet of 1984](http://www.roc-heritage.co.uk/uploads/7/6/8/9/7689271/southyorksandnuclearwar1984_20161031_0001.pdf).
- Ministers answered questions about it in Parliament on [19 December 1980](https://api.parliament.uk/historic-hansard/written-answers/1980/dec/19/exercise-square-leg) and [23 November 1982](https://api.parliament.uk/historic-hansard/written-answers/1982/nov/23/exercise-square-leg).

**Documented.** The places, and whether each burst was in the air or on the ground. Ten yields, which add up to 23 megatons. The warning was given at 11:55. The first wave fell from 12:00 to 12:10 and the second from 13:00 to 15:00. Greenham Common was hit at 12:04 by 3 megatons at 15,000 feet.

**Assumed.** The other 119 weapons are set to 1.5 megatons each: the articles say almost all lay between 0.5 and 3 megatons, and this brings the total close to the published 200. The articles name 17 places by wave, and the rest have no time.

**How complete.** Counting bursts by eye across the two printed maps gives 129 in all, 69 on the ground and 60 in the air. Northern Ireland is not on the maps.

**Disagreements.**
- Campbell's second article gives 125 weapons and about 200 megatons, excluding Northern Ireland.
- Other published counts are 127 and 131. The 131 count has 69 ground bursts, matching ours, and 62 air bursts, so two air bursts are probably hidden under others on the map. Both counts come from Wikipedia and we have not seen the books behind them.
- The council booklet gives 150 weapons and 280.5 megatons.
- Text and maps differ in a few places (for example, the text gives Glasgow two bombs while the map shows three). We follow the maps.
- The government said the exercise was not meant to show effects on particular targets.

## Hard Rock, Britain, 1982

**What it was.** A civil defence exercise planned for September and October 1982, cancelled after many local councils refused to take part.

**Sources.** Duncan Campbell, [Bad Day at Hard Rock](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1982/hard%20rock.pdf), New Statesman, 1982, with a map, plus a [history of military exercises](http://eprints.gla.ac.uk/165109/1/165109.pdf) explaining the cancellation.

**Documented.** 54 weapons totalling about 48 megatons, with their places and kinds of burst. The first three bombs fall at 20:00 on 2 October, on West Drayton, Newhaven and Catterick. The last falls at 02:46 on Skipwith with 500 kilotons.

**Assumed.** The remaining 53 weapons share the rest of the total equally at 896 kilotons each. Many were planned to miss their town by 5 to 12 miles, and because those positions were measured off a small printed map they are marked and could be 5 km out.

**How complete.** The map shows 54 bursts, matching the text. Because the mark at the Forth Bridge is unclear, its burst type is marked as assumed.

**Disagreements.** The article mentions an earlier June 1981 plan with 105 targets, and Campbell argued that the final version avoided large cities and important bases to make the attack look milder.

## Britain, list of probable targets, 1972

**What it was.** A top secret paper by the Chiefs of Staff dated 2 May 1972 that lists the places they expected the Soviet Union would probably attack.

**Sources.**
- Paper COS 1311/2/5/72 in [National Archives file DEFE 11/646](https://discovery.nationalarchives.gov.uk/details/r/C11128206).
- [Rob Edwards](https://web.archive.org/web/2014/https://www.robedwards.com/2014/06/revealed-the-106-cold-war-nuclear-targets-across-the-uk.html) published photographs and a list in 2014, reported by [The Guardian](https://www.theguardian.com/world/2014/jun/05/uk-government-top-secret-list-probable-nuclear-targets-1970s).

**Documented.** 106 places under eight headings. The paper also suggests an attack for each kind of target, always with three weapons for each aim point:

| Target | Each weapon | Burst |
|---|---|---|
| London, at least 2 and possibly 4 aim points | 1 to 5 megatons | Air |
| Other cities over 1 million, 1 or 2 aim points | 1 to 5 megatons | Air |
| Cities of half a million to 1 million | 1 to 5 megatons | Air |
| Smaller cities | 1 megaton | Air |
| Military headquarters | 1 megaton | Ground |
| Radar, dockyards and other soft sites | 1 megaton | Air |
| Airfields with nuclear weapons | 1 megaton | Ground |
| Other airfields | 1 megaton | Air |

Planners expected every target to be hit at least once, and some two or three times.

**Assumed.** One weapon arrives at each place and two at London, which is the lowest attack in the paper, and we use 1 megaton wherever a yield range is given. Because the paper does not say which cities fall in which size band, all city yields are marked. Only Scampton and Waddington are named as airfields with nuclear weapons, so the burst at all other airfields is marked.

**How complete.** All 106 places are included, though the paper itself notes that its list is not comprehensive.

**Disagreements.** The first version of the list had Elvington and Leconfield, which were dropped later the same month. The paper calls ten of its centres of government possible rather than probable. The notes in the file say which.

## Britain, intelligence list, 1967

**What it was.** An earlier list by the Joint Intelligence Committee.

**Source.** Steve Fox, [Struggle for Survival](https://www.subbrit.org.uk/features/struggle-for-survival/), appendix 5 (we have not seen the original). Secret Scotland has a [page on the Scottish part](https://www.secretscotland.org.uk/index.php/Secrets/NuclearStrikeTargetsScottish) citing a 1967 Chiefs of Staff paper.

**Documented.** The places. Most were expected to be attacked with four 500 kiloton air bursts, and London with ten weapons that add up to 9 megatons.

**Assumed.** Those four weapons are applied to every place except London, where the ten are set to 900 kilotons each.

**How complete.** Twelve former regional seats of government listed only as possible targets are left out.

**Disagreements.** The book says 81 probable targets, but the names it prints add up to 91. We use the names. It prints Honiton where Honington must be meant, and Rigby for Rugby.

Do not compare totals between this list and the 1972 list: the 1967 figure counts weapons sent, while the 1972 figure is the lowest number that arrives.

## Austria, Italy and Bavaria, 1965

**What it was.** A June 1965 Hungarian army war game opening with a Warsaw Pact nuclear strike.

**Source.** Plan of the Easterners' First Massive Nuclear Strike, translated by the [Parallel History Project](https://phpisn.ethz.ch/lory1.ethz.ch/collections/colltopic5b8f.html?lng=en&id=19632&navinfo=16606).

**Documented.** Thirteen weapons with a place, a yield and a time. Ten are of 500 kilotons, two of them on Vienna. The strike starts at 07:00 on 23 June and these weapons land within 13 minutes.

**Assumed.** Because the paper gives only totals of air and ground bursts for each kind of target, we put cities in the air and airfields and depots on the ground, and mark all of them. The two depots are placed at the nearest town.

**How complete.** Out of 30 weapons in the paper, the other 17 were aimed at troops and missile units, with no positions given, and are left out.

**Disagreements.** The paper does not add up: it states 7,450 kilotons where its own breakdown gives 6,450, and one table lists 29 weapons instead of 30.

## Soviet bloc and China, US Air Force study, 1956

**What it was.** Strategic Air Command's Atomic Weapons Requirements Study for 1959, which worked out what weapons would be needed to destroy the Soviet bloc's air forces first and its industry second.

**Sources.**
- The [National Security Archive](https://nsarchive2.gwu.edu/nukevault/ebb538-Cold-War-Nuclear-Target-List-Declassified-First-Ever/) published the scans and an analysis in 2015. The names, coordinates and numbers of aim points were read from those scans.
- [Alex Wellerstein](https://blog.nuclearsecrecy.com/2016/05/09/mapping-us-nuclear-war-plan-1956/) and the [Future of Life Institute](https://futureoflife.org/resource/us-nuclear-targets/) mapped the study. Their table of 1,154 places is the airfield list, and does not have the city list.

**Documented.**
- More than 1,100 airfields and 1,200 cities, each with a priority number and coordinates in degrees and minutes.
- Lettered aim points inside each city.
- Hydrogen bombs burst on contact with the ground. Atomic bombs burst at 1,200 feet, which is 366 metres.
- In general each airfield is one aim point and cities get atomic bombs.
- According to the National Security Archive, airfield weapons were to be from 1.7 to 9 megatons. The city weapons, the Mark 6 B and C, had yields of up to 160 kilotons.

**Not known.** The number and type of weapons at every single target are blacked out.

**Assumed.** One weapon per aim point: 160 kilotons for cities (the top of the range) and 1.7 megatons for airfields (the bottom), all marked.

**How complete.** Only part of the study: the first 300 cities and first 100 airfields in its own order. Three cities (97, 146 and 281) and three airfields (53, 87 and 89) could not be found in the scans, and 27 cities had no aim point of their own and are left out. That leaves 270 cities (991 aim points) and 97 airfields.

**How it was read.** Text recognition was run twice at different sizes, and the lettered rows were also counted from the ink on the page. Where the counts differed, the page was read by eye. The airfield coordinates match Wellerstein's table to within 1.5 km, except for three slips in that table: it puts Soltsy six degrees too far south, and Mys Shmidta and Provideniya east of Greenwich when the study says west. Every city lies within 10 km of the modern town it was matched to.

**Disagreements.**
- The National Security Archive writes that Moscow had 179 aim points and Leningrad 145, though elsewhere on the same page it calls those installations. The scans show far fewer lettered aim points (14 for Moscow and 9 for Leningrad), and we use those.
- The study prints Amderma airfield at 59 degrees north, while the town is at 69. We use 69.
- Names have changed. The file shows today's name and keeps the study's name in the note, such as Volgograd "as Stalingrad".

## Detroit and Leningrad, 1979

**What it was.** A study the US Congress requested from its Office of Technology Assessment on single attacks against two cities of about 4.3 million people. Because each case stands alone, they form six scenarios.

**Source.** [The Effects of Nuclear War](https://ota.fas.org/reports/7906.pdf), May 1979, chapter 2. Also at [Atomic Archive](https://atomicarchive.com/resources/documents/effects/ota/chapter-2-3-1.html).

| Case | Burst | Deaths | Injured |
|---|---|---|---|
| Detroit, 1 megaton | Ground | 220,000 | 420,000 |
| Detroit, 1 megaton | Air, 6,000 feet | 470,000 | 630,000 |
| Detroit, 25 megatons | Air, 17,500 feet | 1,840,000 | 1,360,000 |
| Leningrad, 1 megaton | Air | 890,000 | 1,260,000 |
| Leningrad, 9 megatons | Air | 2,460,000 | 1,100,000 |
| Leningrad, ten of 40 kilotons | Air | 1,020,000 | 1,000,000 |

These figures are a useful check on the app's own numbers. The scan we read prints 390,000 deaths for the fourth case, while the bar beside it is drawn at about 890,000.

**Assumed.** No burst height is given for Leningrad, so it is left blank, and the aim point is set to the city centre.

**Spacing of several warheads.** This is the only source that explains how warheads were spread across a city: the ten bursts sit in rows of 2, 3, 2 and 3 so their 5 psi circles just touch, which puts neighbours twice the 5 psi radius apart. The report assumes every warhead lands where aimed, and the app can use the same rule whenever a line has more than one weapon.

## Looked at and left out

- **Seven Days to the River Rhine, 1979.** A Polish government release of 2005 showed a Warsaw Pact map. [The Guardian](https://www.theguardian.com/world/2005/nov/26/russia.poland) describes strikes on Bonn, Frankfurt, Cologne, Stuttgart, Munich, Hamburg, Brussels, Warsaw and Prague, and along the Vistula. We found no list of places, no number of weapons and no yields. One [commentary](https://www.wilsoncenter.org/sites/default/files/media/documents/publication/Kramer%20Commentary.pdf) speaks of Poland's 43 largest cities. Some web pages give yields for this map that belong to the 1965 exercise above.
- **Carte Blanche, 1955.** [Der Spiegel](https://www.spiegel.de/politik/ueberholt-wie-pfeil-und-bogen-a-8282a95e-0002-0001-0000-000031970707) reported 335 bombs (268 on German soil) and about 1.7 million German dead, without a list of places.
- **Britain, 1955.** Struggle for Survival says planners assumed 132 bombs, 35 of them on London, with no list of other cities.
- **The refinery case in the 1979 report.** Targets industry rather than cities, so it sits outside the scope of this data.
- **The books War Plan UK and Doomsday.** Said to hold fuller tables for Square Leg, which we have not seen.
- **Hiroshima, Nagasaki and the largest tests.** Already built into the app as single explosions in `Source/ImpactCore/Private/Nuclear.cpp`.
