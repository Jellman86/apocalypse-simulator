# Historical war scenarios

`Content/Data/Wars.tsv` holds twelve nuclear attacks that were imagined on paper between 1956 and 1982. None of them happened. They come from exercises, declassified studies and one report to the US Congress. The game uses them to show what those papers would have meant for real towns.

`Art/wars.py` makes the file. The data is typed into it, so every line can be checked against its source. `Tests/wars_check.py` checks the result.

    uv run Art/wars.py
    uv run Tests/wars_check.py

## Rules for this data

- Every scenario comes from a published or declassified source, and all are more than 40 years old. There are no present-day plans or target lists.
- Nothing is invented or improved. Where a source leaves a gap, the value is blank or marked as assumed.
- Positions are those of the town or named site, to about 1 km. Where a source gives several aim points in one city, only their number is kept.
- Several weapons on one line are not all at the same point. The game has to spread them over the town, and should say that it does.

## The file

It is text with tabs between the fields. The first line is the number of scenarios. The scenarios follow, one per line, and then the weapons, one line for each place and kind of burst.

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
| height | Metres. Blank when the source does not give it |
| weapons | How many go off at this place |
| minutes | After the start. `9`, or `5-15` for a window. Blank when the source does not say |
| assumed | Which of `position`, `yield`, `burst` and `weapons` are ours |
| note | Extra detail, or blank |

A blank never means zero. An air burst with no height needs one from the game, for example the height at which 5 psi reaches furthest. That height is then an assumption too.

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

**What it was.** A home defence exercise in September 1980. Officials practised running the country after a nuclear attack.

**Sources.**
- Duncan Campbell published a map of England and Wales in [New Statesman, 3 October 1980](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1980/WW3.pdf), and one of Scotland in [New Statesman, 6 March 1981](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1981/Scotland%27s%20nuclear%20targets.pdf).
- He added details in [Square Leg Caught Out](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1980/Square%20Leg%20Caught%20Out.pdf) and [Target Britain](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1980/Target%20Britain.pdf).
- South Yorkshire County Council described the attack in a [booklet of 1984](http://www.roc-heritage.co.uk/uploads/7/6/8/9/7689271/southyorksandnuclearwar1984_20161031_0001.pdf).
- Ministers answered questions about it in Parliament on [19 December 1980](https://api.parliament.uk/historic-hansard/written-answers/1980/dec/19/exercise-square-leg) and [23 November 1982](https://api.parliament.uk/historic-hansard/written-answers/1982/nov/23/exercise-square-leg).

**Documented.** The places, and whether each burst was in the air or on the ground. Ten yields, which add up to 23 megatons. The warning was given at 11:55. The first wave fell from 12:00 to 12:10 and the second from 13:00 to 15:00. Greenham Common was hit at 12:04 by 3 megatons at 15,000 feet.

**Assumed.** The other 119 weapons are set to 1.5 megatons each. The articles say that almost all were between 0.5 and 3 megatons. Our value brings the total close to the published 200. The articles name 17 places by wave. The others have no time.

**How complete.** The bursts were counted by eye on the two printed maps. That gives 129, of which 69 are on the ground and 60 in the air. Northern Ireland is not on the maps.

**Disagreements.**
- Campbell's second article says 125 weapons and about 200 megatons, without Northern Ireland.
- Other published counts are 127 and 131. The 131 has 69 ground bursts, which matches ours, and 62 air bursts. Two air bursts are probably hidden under others on the map. We know these two counts from Wikipedia and have not seen the books behind them.
- The council booklet says 150 weapons and 280.5 megatons.
- The articles and the maps differ in a few places. The text gives Glasgow two bombs and the map shows three. We follow the maps.
- The government said that the exercise was not meant to show the effects on particular targets.

## Hard Rock, Britain, 1982

**What it was.** A civil defence exercise planned for September and October 1982. It was cancelled after many local councils refused to take part.

**Sources.** Duncan Campbell, [Bad Day at Hard Rock](https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-1982/hard%20rock.pdf), New Statesman, 1982, with a map. A [history of military exercises](http://eprints.gla.ac.uk/165109/1/165109.pdf) explains the cancellation.

**Documented.** 54 weapons with a total of about 48 megatons. The places and kinds of burst. The first three bombs fall at 20:00 on 2 October, on West Drayton, Newhaven and Catterick. The last falls at 02:46 on Skipwith with 500 kilotons.

**Assumed.** The other 53 weapons share the rest of the total equally, at 896 kilotons each. Many bombs were planned to miss their town by 5 to 12 miles. Those positions were measured on a small printed map and could be 5 km out. They are marked.

**How complete.** The map shows exactly 54 bursts, the same as the text. The mark at the Forth Bridge is unclear, so its kind of burst is marked as assumed.

**Disagreements.** The article says that an earlier plan from June 1981 had 105 targets. Campbell argued that the final version avoided big cities and important bases to make the attack look milder.

## Britain, list of probable targets, 1972

**What it was.** A top secret paper by the Chiefs of Staff, dated 2 May 1972. It lists the places they thought the Soviet Union would probably attack.

**Sources.**
- The paper is COS 1311/2/5/72 in [National Archives file DEFE 11/646](https://discovery.nationalarchives.gov.uk/details/r/C11128206).
- [Rob Edwards](https://web.archive.org/web/2014/https://www.robedwards.com/2014/06/revealed-the-106-cold-war-nuclear-targets-across-the-uk.html) published photographs and a list in 2014, and [The Guardian](https://www.theguardian.com/world/2014/jun/05/uk-government-top-secret-list-probable-nuclear-targets-1970s) reported it.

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

It expected every target to be hit at least once, and some two or three times.

**Assumed.** One weapon arrives at each place and two at London. That is the lowest attack in the paper. Where it gives a range of yields we use 1 megaton. It does not say which cities fall in which size band, so all city yields are marked. It names only Scampton and Waddington as airfields with nuclear weapons, so the burst at all others is marked.

**How complete.** All 106 are included. The paper says that its list is not comprehensive.

**Disagreements.** The first version of the list had Elvington and Leconfield, which were dropped later the same month. The paper calls ten of its centres of government possible rather than probable. The notes in the file say which.

## Britain, intelligence list, 1967

**What it was.** An earlier list by the Joint Intelligence Committee.

**Source.** Steve Fox, [Struggle for Survival](https://www.subbrit.org.uk/features/struggle-for-survival/), appendix 5. We have not seen the original. Secret Scotland has a [page on the Scottish part](https://www.secretscotland.org.uk/index.php/Secrets/NuclearStrikeTargetsScottish) that cites a Chiefs of Staff paper of 1967.

**Documented.** The places. Most were expected to be attacked with four 500 kiloton air bursts, and London with ten weapons that add up to 9 megatons.

**Assumed.** The four weapons are applied to every place except London. London's ten are set to 900 kilotons each.

**How complete.** The book also names twelve former regional seats of government as only possible targets. They are left out.

**Disagreements.** The book says 81 probable targets, but the names it prints add up to 91. We use the names. It prints Honiton where Honington must be meant, and Rigby for Rugby.

This list and the 1972 list count weapons in different ways. The 1967 figure is the number sent. The 1972 figure is the lowest number that arrives. Do not compare their totals.

## Austria, Italy and Bavaria, 1965

**What it was.** A Hungarian army war game of June 1965. It opened with a nuclear strike by the Warsaw Pact.

**Source.** Plan of the Easterners' First Massive Nuclear Strike, translated by the [Parallel History Project](https://phpisn.ethz.ch/lory1.ethz.ch/collections/colltopic5b8f.html?lng=en&id=19632&navinfo=16606).

**Documented.** Thirteen weapons with a place, a yield and a time. Ten are of 500 kilotons, two of them on Vienna. The strike starts at 07:00 on 23 June and these weapons land within 13 minutes.

**Assumed.** The paper gives only totals of air and ground bursts for each kind of target. We put cities in the air, and airfields and depots on the ground. All of these are marked. The two depots are placed at the nearest town.

**How complete.** The paper counts 30 weapons. The other 17 were aimed at troops and missile units, with no positions given. They are left out.

**Disagreements.** The paper does not add up. It states 7,450 kilotons, but its own breakdown gives 6,450. One table has 29 weapons and not 30.

## Soviet bloc and China, US Air Force study, 1956

**What it was.** The Atomic Weapons Requirements Study for 1959, by Strategic Air Command. It worked out which weapons would be needed to destroy the Soviet bloc's air forces first and its industry second.

**Sources.**
- The [National Security Archive](https://nsarchive2.gwu.edu/nukevault/ebb538-Cold-War-Nuclear-Target-List-Declassified-First-Ever/) published the scans and an analysis in 2015. The names, coordinates and numbers of aim points were read from those scans.
- [Alex Wellerstein](https://blog.nuclearsecrecy.com/2016/05/09/mapping-us-nuclear-war-plan-1956/) and the [Future of Life Institute](https://futureoflife.org/resource/us-nuclear-targets/) mapped it. Their table of 1,154 places is the airfield list. It does not have the city list.

**Documented.**
- More than 1,100 airfields and 1,200 cities, each with a priority number and coordinates in degrees and minutes.
- The aim points of each city, marked with letters.
- Hydrogen bombs burst on contact with the ground. Atomic bombs burst at 1,200 feet, which is 366 metres.
- In general each airfield is one aim point, and cities get atomic bombs.
- According to the National Security Archive, airfield weapons were to be from 1.7 to 9 megatons. The city weapons, the Mark 6 B and C, had yields of up to 160 kilotons.

**Not known.** The number and type of weapons at every single target are blacked out.

**Assumed.** One weapon for each aim point. 160 kilotons for cities, the top of the range. 1.7 megatons for airfields, the bottom of the range. All are marked.

**How complete.** This is only a part: the first 300 cities and first 100 airfields in the study's own order. Three city numbers (97, 146 and 281) and three airfield numbers (53, 87 and 89) could not be found in the scans. 27 of the cities have no aim point of their own and are left out. That leaves 270 cities with 991 aim points, and 97 airfields.

**How it was read.** Text recognition was run twice at different sizes. The lettered rows were also counted from the ink on the page. Where the counts differed, the page was read by eye. The airfield coordinates match Wellerstein's table to within 1.5 km, except for three slips in that table. It has Soltsy six degrees too far south, and Mys Shmidta and Provideniya east of Greenwich when the study says west. Every city lies within 10 km of the modern town it was matched to.

**Disagreements.**
- The National Security Archive writes that Moscow had 179 aim points and Leningrad 145. Elsewhere on the same page it calls these installations. The lettered aim points in the scan are far fewer: 14 for Moscow and 9 for Leningrad. We use the lettered ones.
- The study prints Amderma airfield at 59 degrees north. The town is at 69. We use 69.
- Names have changed. The file shows today's name and keeps the study's name in the note, such as Volgograd "as Stalingrad".

## Detroit and Leningrad, 1979

**What it was.** The US Congress asked its Office of Technology Assessment what nuclear war would do. The report takes two cities of about 4.3 million people and works through one attack at a time. These are separate cases, so they are six scenarios.

**Source.** [The Effects of Nuclear War](https://ota.fas.org/reports/7906.pdf), May 1979, chapter 2. Also at [Atomic Archive](https://atomicarchive.com/resources/documents/effects/ota/chapter-2-3-1.html).

| Case | Burst | Deaths | Injured |
|---|---|---|---|
| Detroit, 1 megaton | Ground | 220,000 | 420,000 |
| Detroit, 1 megaton | Air, 6,000 feet | 470,000 | 630,000 |
| Detroit, 25 megatons | Air, 17,500 feet | 1,840,000 | 1,360,000 |
| Leningrad, 1 megaton | Air | 890,000 | 1,260,000 |
| Leningrad, 9 megatons | Air | 2,460,000 | 1,100,000 |
| Leningrad, ten of 40 kilotons | Air | 1,020,000 | 1,000,000 |

These numbers are a useful check on the game's own. The scan we read prints 390,000 deaths for the fourth case, but the bar beside it is drawn at about 890,000.

**Assumed.** The report does not state a height for the Leningrad bursts, so it is blank. The position is set to the city centre.

**Spacing of several warheads.** This is the only source here that says how warheads were spread over a city. The ten bursts are placed so that their circles of 5 psi blast just touch, in rows of 2, 3, 2 and 3. The distance between neighbours is therefore twice the 5 psi radius of one warhead. The report assumes that every warhead lands exactly where it was aimed. The game can use the same rule wherever a line has more than one weapon.

## Looked at and left out

- **Seven Days to the River Rhine, 1979.** A Polish government release of 2005 showed a Warsaw Pact map. [The Guardian](https://www.theguardian.com/world/2005/nov/26/russia.poland) describes strikes on Bonn, Frankfurt, Cologne, Stuttgart, Munich, Hamburg, Brussels, Warsaw and Prague, and along the Vistula. We found no list of places, no number of weapons and no yields. One [commentary](https://www.wilsoncenter.org/sites/default/files/media/documents/publication/Kramer%20Commentary.pdf) speaks of Poland's 43 largest cities. Some web pages give yields for this map that belong to the 1965 exercise above.
- **Carte Blanche, 1955.** [Der Spiegel](https://www.spiegel.de/politik/ueberholt-wie-pfeil-und-bogen-a-8282a95e-0002-0001-0000-000031970707) reported 335 bombs, 268 of them on German soil, and about 1.7 million German dead. We found no list of places.
- **Britain, 1955.** Struggle for Survival says that planners assumed 132 bombs, 35 of them on London. It gives no list for the other cities.
- **The refinery case in the 1979 report.** It attacks an industry and not cities, and is outside the purpose of this data.
- **The books War Plan UK and Doomsday.** They are said to have fuller tables for Square Leg. We have not seen them.
- **Hiroshima, Nagasaki and the largest tests.** They are already in the game as single explosions. See `Source/ImpactCore/Private/Nuclear.cpp`.
