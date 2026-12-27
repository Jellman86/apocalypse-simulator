# /// script
# requires-python = ">=3.10"
# dependencies = []
# ///
"""Make Content/Data/Wars.tsv, nuclear wars imagined in published or declassified papers. Run with "uv run Art/wars.py".

All of it is typed in below from the papers linked in SCENARIOS, so each line can be checked against its source.
Nothing is downloaded. Docs/SCENARIOS.md says how each paper was read and where the papers disagree.

Wars.tsv is UTF-8 text with tabs between the fields.
Line 1 is the number of scenarios, n. The next n lines are the scenarios:
  id, short name, year, description, source, link to the source, what is documented, what is assumed
Every line after that is one or more weapons at one place:
  scenario   id of the scenario
  place      name of the town or site
  latitude   degrees north, two decimals (about 1 km)
  longitude  degrees east, two decimals
  yield      kilotons, of each weapon
  burst      "air" or "ground"
  height     metres above the ground. Blank when the source does not give it
  weapons    how many go off at this place. They are not all at the same point: spread them over the town
  minutes    after the start. "9", or "5-15" for a window. Blank when the source does not say
  assumed    which of these values are ours and not the source's: position, yield, burst, weapons. Commas between
  note       anything else worth showing. May be blank
A blank never means zero.
"""

import collections
import gzip
import math
import os
import re
import unicodedata

here = os.path.dirname(os.path.abspath(__file__))
data = os.path.join(here, "..", "Content", "Data")

CAMPBELL = "https://www.duncancampbell.org/menu/journalism/newstatesman/newstatesman-19"
OTA = ("US Congress, Office of Technology Assessment, The Effects of Nuclear War, May 1979",
       "https://ota.fas.org/reports/7906.pdf")

# id, short name, year, description, source, link, documented, assumed
SCENARIOS = [
    ("squareleg", "Britain, exercise Square Leg", 1980,
     "A British government exercise in September 1980 that imagined about 130 nuclear weapons falling on Britain "
     "within about three hours.",
     "Duncan Campbell, maps in New Statesman, 3 October 1980 and 6 March 1981",
     CAMPBELL + "80/WW3.pdf",
     "The places, whether each burst was in the air or on the ground, the yield of ten weapons, and the times of the "
     "two waves.",
     "The yield of the other 119 weapons, set to 1.5 megatons so that the total is close to the published 200."),
    ("hardrock", "Britain, exercise Hard Rock", 1982,
     "A British civil defence exercise planned for autumn 1982 and then cancelled. Its 54 weapons mostly missed the "
     "big cities, which critics called unrealistic.",
     "Duncan Campbell, Bad Day at Hard Rock, New Statesman, 1982",
     CAMPBELL + "82/hard%20rock.pdf",
     "The places, the kind of burst, the total of about 48 megatons, one yield and four times.",
     "The yield of 53 weapons, which share out the rest of the total equally. Positions of the bombs that missed "
     "their town are read off a small map, to within about 5 km."),
    ("britain1972", "Britain, list of probable targets", 1972,
     "A secret list by British defence chiefs of the 106 places they thought the Soviet Union would probably attack.",
     "Chiefs of Staff paper COS 1311/2/5/72, 2 May 1972, National Archives DEFE 11/646",
     "https://web.archive.org/web/2014/https://www.robedwards.com/2014/06/revealed-the-106-cold-war-nuclear-targets-across-the-uk.html",
     "The 106 places, and the size and kind of attack expected on each type of place. Three weapons would be sent at "
     "each aim point, and at least one would arrive.",
     "One weapon arrives at each place and two at London, the lowest numbers in the paper. Where it gives 1 to 5 "
     "megatons, 1 is used."),
    ("britain1967", "Britain, intelligence list of targets", 1967,
     "An earlier British intelligence list of probable Soviet targets, with four weapons for most places and ten for "
     "London.",
     "Joint Intelligence Committee list of 1967, printed by Steve Fox in Struggle for Survival, appendix 5",
     "https://www.subbrit.org.uk/features/struggle-for-survival/",
     "The places, the usual attack of four 500 kiloton air bursts, and ten weapons totalling 9 megatons on London.",
     "That the usual attack applies to every place except London, and that London's ten weapons are equal."),
    ("danube1965", "Austria, Italy and Bavaria, Warsaw Pact exercise", 1965,
     "A Hungarian army war game of June 1965 that opened with nuclear strikes on Vienna, Munich and northern Italy.",
     "Plan of the Easterners' First Massive Nuclear Strike, Hungarian army, June 1965, Parallel History Project",
     "https://phpisn.ethz.ch/lory1.ethz.ch/collections/colltopic5b8f.html?lng=en&id=19632&navinfo=16606",
     "The places, yields and times of 13 weapons. The paper counts 30, but the rest were aimed at troops whose "
     "positions it does not give.",
     "Which bursts were in the air and which on the ground. The paper only gives totals for each kind of target."),
    ("sac1956", "Soviet bloc and China, US Air Force study", 1956,
     "A US Strategic Air Command study of 1956 that listed the airfields and cities it wanted to destroy in a war "
     "in 1959.",
     "SAC Atomic Weapons Requirements Study for 1959, June 1956, released by the National Security Archive",
     "https://nsarchive2.gwu.edu/nukevault/ebb538-Cold-War-Nuclear-Target-List-Declassified-First-Ever/",
     "The places, their order of priority, the number of aim points in each city, ground bursts on airfields and "
     "bursts at 1,200 feet over cities.",
     "The number and type of weapons are blacked out. One weapon per aim point is assumed, with 160 kilotons for "
     "cities and 1.7 megatons for airfields. Only the first 300 cities and 100 airfields are used."),
    ("detroit1ground", "Detroit, 1 megaton on the ground", 1979,
     "One of the cases the US Congress was shown to explain what a single weapon would do to a city.",
     *OTA, "The yield, the ground burst and the place, a motorway junction near the centre.", "Nothing."),
    ("detroit1air", "Detroit, 1 megaton in the air", 1979,
     "One weapon over the middle of Detroit, set off high enough to knock down more of the city than on the ground.",
     *OTA, "The yield, the height of 6,000 feet and the place.", "Nothing."),
    ("detroit25air", "Detroit, 25 megatons in the air", 1979,
     "One very large weapon over the middle of Detroit, 25 times the size of the study's usual example.",
     *OTA, "The yield, the height of 17,500 feet and the place.", "Nothing."),
    ("leningrad1air", "Leningrad, 1 megaton in the air", 1979,
     "One US weapon over a Soviet city of about the same size as Detroit, now Saint Petersburg.",
     *OTA, "The yield and the air burst.", "The position, set to the city centre. The height is not given."),
    ("leningrad9air", "Leningrad, 9 megatons in the air", 1979,
     "One large weapon over Leningrad, now Saint Petersburg, 9 times the size of the study's usual example.",
     *OTA, "The yield and the air burst.", "The position, set to the city centre. The height is not given."),
    ("leningrad10x40", "Leningrad, ten warheads of 40 kilotons", 1979,
     "Ten small warheads spread over one city. Together they are less than half a megaton, but the study expects about "
     "as many deaths as from one of 1 megaton.",
     *OTA, "The number, the yield, the air bursts, and a spacing where the circles of 5 psi blast just touch.",
     "The position, set to the city centre. The height is not given."),
]

# Sites that are not towns: degrees north and east, to two decimals. From the coordinates in English Wikipedia, or
# OpenStreetMap for Gatwick and St Fergus.
SITES = {
    "RAF Boulmer": (55.42, -1.60), "RAF Fylingdales": (54.36, -0.67), "Windscale": (54.42, -3.50),
    "Catterick Garrison": (54.38, -1.72), "RAF Finningley": (53.48, -1.01), "RAF Binbrook": (53.45, -0.21),
    "RAF Scampton": (53.31, -0.55), "RAF Waddington": (53.17, -0.53), "RAF Cranwell": (53.03, -0.48),
    "RAF Digby": (53.09, -0.43), "RAF Valley": (53.25, -4.54), "Ditton Priors": (52.50, -2.58),
    "Criggion radio station": (52.72, -3.06), "RAF Cottesmore": (52.73, -0.65), "RAF Wittering": (52.61, -0.48),
    "RAF Molesworth": (52.38, -0.41), "RAF Alconbury": (52.36, -0.22), "RAF Marham": (52.65, 0.55),
    "RAF Coltishall": (52.76, 1.36), "RAF Lakenheath": (52.41, 0.56), "RAF Honington": (52.34, 0.77),
    "RAF Chicksands": (52.04, -0.36), "RAF Upper Heyford": (51.94, -1.25), "RAF Fairford": (51.68, -1.79),
    "RAF Lyneham": (51.51, -1.99), "RAF Brawdy": (51.88, -5.12), "RNAS Yeovilton": (51.01, -2.64),
    "Boscombe Down": (51.16, -1.75), "Greenham Common": (51.38, -1.28), "RAF High Wycombe": (51.68, -0.80),
    "Dungeness": (50.92, 0.97), "RAF Manston": (51.35, 1.35), "Dounreay": (58.58, -3.74),
    "RAF Lossiemouth": (57.71, -3.34), "RAF Buchan": (57.46, -1.81), "RAF Leuchars": (56.37, -2.87),
    "Coulport": (56.05, -4.88), "Faslane": (56.07, -4.82), "Gare Loch": (56.04, -4.82), "Holy Loch": (55.99, -4.93),
    "RAF Machrihanish": (55.44, -5.69), "Prestwick Airport": (55.51, -4.59), "Devonport": (50.39, -4.19),
    "Rosyth dockyard": (56.02, -3.45), "Edinburgh Airport": (55.95, -3.37), "Heathrow Airport": (51.48, -0.46),
    "Gatwick Airport": (51.15, -0.19), "Filton": (51.52, -2.59), "Sullom Voe": (60.47, -1.28),
    "St Fergus gas terminal": (57.58, -1.84), "RAF Coningsby": (53.09, -0.17), "RAE Bedford": (52.23, -0.48),
    "RAF Kinloss": (57.65, -3.56), "RAF Wattisham": (52.13, 0.96), "RAF Wyton": (52.36, -0.11),
    "RAF St Mawgan": (50.44, -5.01), "RAF Leeming": (54.29, -1.54), "RAF Bentwaters": (52.13, 1.44),
    "RAF Woodbridge": (52.09, 1.40), "RAF Wethersfield": (51.98, 0.51), "RAF Pershore": (52.14, -2.04),
    "RAF Mildenhall": (52.37, 0.48), "RAF Sculthorpe": (52.85, 0.76), "RAF Patrington": (53.66, -0.04),
    "RAF Bawdsey": (51.99, 1.40), "RAF Neatishead": (52.71, 1.47), "RAF Saxa Vord": (60.83, -0.84),
    "RAF Staxton Wold": (54.19, -0.43), "RAF Feltwell": (52.48, 0.52), "Orford Ness": (52.08, 1.56),
    "Northwood headquarters": (51.62, -0.41), "Pitreavie Castle": (56.05, -3.42), "Fort Southwick": (50.86, -1.11),
    "RAF West Drayton": (51.51, -0.46), "Rugby radio station": (52.37, -1.19),
    "Anthorn radio station": (54.91, -3.28), "Inskip radio station": (53.82, -2.83), "New Waltham": (53.53, -0.06),
    "RAF Gaydon": (52.19, -1.49), "RAF Ballykelly": (55.05, -7.02), "RAF Leconfield": (53.88, -0.44),
    "RAF Bentley Priory": (51.63, -0.33), "RAF Woodhall Spa": (53.13, -0.18), "RAF North Coates": (53.50, 0.07),
    "RAF West Raynham": (52.79, 0.74), "Tay Bridge": (56.44, -2.99), "Forth Bridge": (56.00, -3.39),
    "Portsmouth dockyard": (50.80, -1.10), "Spithead": (50.75, -1.14), "Skipwith": (53.84, -1.00),
    "Defford": (52.09, -2.12), "Staverton": (51.89, -2.17), "West Hanney": (51.63, -1.42),
    "Culmhead": (50.93, -3.13), "RNAS Eglinton": (55.04, -7.16), "Sydenham, Belfast": (54.62, -5.87),
    "Fawley refinery": (50.83, -1.37), "Mallaig": (57.00, -5.83), "Shotton, Flintshire": (53.21, -3.04),
    "Erding air base": (48.32, 11.95), "Aviano air base": (46.03, 12.60), "Ghedi air base": (45.43, 10.27),
    "Piacenza air base": (44.91, 9.72), "Linz Airport": (48.23, 14.19), "Klagenfurt Airport": (46.64, 14.34),
    "Oberammergau": (47.60, 11.06),
    "Junction of I-75 and I-94, Detroit": (42.37, -83.06),
}

# place | bursts: A in the air, G on the ground, A4572 at that height in metres, 2A two of them | minutes | kilotons | note
# Minute 0 is the attack warning at 11:55. The first wave fell from 12:00 to 12:10, the second from 13:00 to 15:00.
SQUARE_LEG = """
RAF Boulmer | G
Newcastle upon Tyne | A G | 5-15
RAF Fylingdales | A G
Windscale | G
Catterick Garrison | G
Fleetwood | G
Bradford | G | 65-185
Leeds | A | 65-185
Kingston upon Hull | G
RAF Finningley | G | | 1000 | Marked Doncaster on the map
RAF Binbrook | G
RAF Scampton | A G
RAF Waddington | A G
RAF Digby | A
RAF Cranwell | G
Sheffield | G | 65-185 | 3000
Liverpool | G | 65-185
Birkenhead | A
Burtonwood | A
Salford | A | 5-15
Manchester | G
RAF Valley | G
Nottingham | 2A | 5-15
Derby | A | 5-15
Wolverhampton | G
Leicester | G | 5-15
Ditton Priors | A G
Criggion radio station | A
Machynlleth | A
Birmingham | A G | 65-185
Coventry | A | 65-185
Rugby | A
RAF Cottesmore | A
RAF Wittering | A
RAF Molesworth | A
RAF Alconbury | A G
RAF Marham | A G
RAF Coltishall | 2A G
RAF Lakenheath | A G
RAF Honington | A G
Haverhill | A G
RAF Chicksands | G
Luton | A
RAF Upper Heyford | G
Oxford | A
Cheltenham | A | 5-15
RAF Fairford | A G
RAF Lyneham | A
Filton | A G
Cardiff | G | 65-185
Port Talbot | G | 5-15
Swansea | G | 65-185
Aberporth | A
RAF Brawdy | A
Penzance | A
Falmouth | G
Plymouth | A G
Exeter | G
Portland | G
RNAS Yeovilton | A
Boscombe Down | A G | 5-9 | | Among the first two places hit
Greenham Common | A4572 | 9 | 3000 | Among the first two places hit
Newbury | G | 9 | 2000 | About the same time as Greenham Common
High Wycombe | 3G
Heathrow Airport | A G
Brentford | G
Potters Bar | A
Chipping Ongar | A
Croydon | G
Sevenoaks | A
Canvey Island | G | | 5000 | In the Thames estuary
Gatwick Airport | A
Aldershot | 2A
Southampton | A G
Portsmouth | 2A 2G
Eastbourne | G
Dungeness | G
Dover | G
RAF Manston | G
Dounreay | A
Inverness | A
RAF Lossiemouth | G
RAF Buchan | A G
Aberdeen | A
Tay Bridge | G
RAF Leuchars | G
Grangemouth | A G
Forth Bridge | G
Edinburgh Airport | A
Coulport | 2G | | 1000
Faslane | G | 5-15 | 5000
Gare Loch | G | | 1000 | Under water in the source
Holy Loch | G | 5-15
Greenock | G | | 1000 | Under water in the Clyde, off Greenock, in the source
Bearsden | G
Rutherglen | A G
Prestwick Airport | A
RAF Machrihanish | A G
"""

# place | burst | km east, km north of the place, when the map shows the bomb missing it | minutes | kilotons | note
# Minute 0 is 20:00 on 2 October 1982 and the last bomb falls at 02:46.
HARD_ROCK = """
Sullom Voe | A
Runcorn | A
Walsall | A
Leicester | A
RAF Honington | A | -10 3
Aylesbury | A | -8 8
Brentwood | A
Hastings | A
Fawley refinery | A
Spithead | A | 0 7
RAF Lossiemouth | G | -6 -7
St Fergus gas terminal | G
Mallaig | G
Perth | G | -8 -2
Forth Bridge | G | | | | The mark on the map is unclear
Glasgow | G | 13 -1
Prestwick | G
Dumfries | G
RNAS Eglinton | G
Sydenham, Belfast | G
Carlisle | G | 6 -5
Chester-le-Street | G
Catterick Garrison | G | | 0
Barrow in Furness | G
Leeds | G | 0 10
Skipwith | G | | 406 | 500 | The last bomb
Shotton, Flintshire | G
Sandbach | G
Stoke-on-Trent | G | -1 9
RAF Scampton | G | 0 7
Nottingham | G | 0 -10
RAF Wittering | G
Downham Market | G
RAF Wyton | G
Waterbeach | G
RAF Wattisham | G
Bedford | G | 7 -9
Colchester | G | -6 -7
Defford | G
Staverton | G
West Hanney | G
West Drayton | G | | 0
Netheravon | G
Crawley | G
Newhaven | G | | 0
Spithead | G | | | | In the sea
Builth Wells | G
Fishguard | G
Milford Haven | G
Swansea | G | 5 4
Bideford | G | -8 -5
Culmhead | G
Plymouth | G | | | | A near miss in the source
Falmouth | G | -7 -10
"""

# The paper's own headings, with the attack it expects on each. * marks where it does not say which attack applies
BRITAIN_1972 = {
    "Major city | A | yield": "Glasgow, Birmingham, Liverpool, Cardiff, Manchester, Southampton, Leeds, Newcastle upon Tyne, "
    "Bristol, Sheffield, Swansea, Kingston upon Hull, Middlesbrough, Coventry, Wolverhampton, Leicester, Stoke-on-Trent, "
    "Belfast, Huddersfield, Sunderland, Gillingham, Rochester, Chatham, Maidstone",
    "Centre of government | 2A | yield": "London",
    "Centre of government | A | yield,burst": "Cheltenham, Edinburgh, Nottingham",
    "Centre of government, possible rather than probable | A | yield,burst": "Catterick Garrison, York, Preston, Cambridge, "
    "Dover, Reading, Salcombe, Brecon, Kidderminster, Armagh",
    "Airfield with nuclear weapons | G |": "RAF Scampton, RAF Waddington",
    "RAF or Navy airfield | A | burst": "RAF Honington, RAF Wittering, RAF Marham, RAF Coningsby, RAF Lossiemouth, "
    "RAF Finningley, RAE Bedford, RAF Kinloss, RAF Manston, RAF Wattisham, RAF Cottesmore, RAF Wyton, RAF St Mawgan, "
    "RAF Machrihanish, RAF Leeming, RAF Valley, RAF Brawdy, RAF Coltishall, RNAS Yeovilton, RAF Leuchars, RAF Binbrook",
    "Airfield for US aircraft | A | burst": "RAF Alconbury, RAF Bentwaters, RAF Woodbridge, RAF Wethersfield, RAF Lakenheath, "
    "RAF Upper Heyford, RAF Fairford, Boscombe Down, RAF Pershore, Greenham Common, RAF Mildenhall, RAF Sculthorpe, "
    "RAF Cranwell, RAF Lyneham",
    "Radar | A |": "RAF Fylingdales",
    "Radar | A | burst": "RAF Boulmer, RAF Patrington, RAF Bawdsey, RAF Neatishead, RAF Buchan, RAF Saxa Vord, "
    "RAF Staxton Wold, RAF Feltwell, Orford Ness",
    "Military headquarters | G |": "Northwood headquarters, Plymouth, Pitreavie Castle, Fort Southwick, RAF High Wycombe, "
    "Ruislip, Bawtry",
    "Military headquarters | A |": "RAF West Drayton",
    "Navy radio station | A | burst": "Rugby radio station, Criggion radio station, Anthorn radio station, "
    "Inskip radio station, New Waltham, Derry, Thurso",
    "Naval base | A |": "Rosyth dockyard, Portsmouth dockyard, Devonport",
    "Naval base | A | burst": "Faslane, Coulport, Holy Loch",
}

BRITAIN_1967 = {
    "Headquarters": "Cheltenham, Northwood headquarters, Plymouth, Pitreavie Castle, Fort Southwick, RAF High Wycombe, "
    "Ruislip, Bawtry",
    "Bomber base": "RAF Scampton, RAF Wittering, RAF Waddington, RAF Honington, RAF Cottesmore, RAF Marham, RAF Coningsby, "
    "RAF St Mawgan, RAF Lossiemouth, RAF Machrihanish, RAF Leeming, RAF Gaydon, RAF Finningley, RAF Valley, RAE Bedford, "
    "RAF Brawdy, RNAS Yeovilton, RAF Lyneham, RAF Wyton, RAF Pershore, Boscombe Down, RAF Kinloss, RAF Manston, "
    "RAF Ballykelly, Filton, RAF Leconfield, RAF Alconbury, RAF Bentwaters, RAF Woodbridge, RAF Wethersfield, "
    "RAF Lakenheath, RAF Upper Heyford",
    "Naval base": "Gare Loch, Holy Loch, Rosyth dockyard, Portsmouth dockyard, Devonport",
    "Navy radio station": "Rugby radio station, Criggion radio station, Anthorn radio station, Inskip radio station, "
    "New Waltham, Derry, Thurso",
    "City": "Glasgow, Birmingham, Liverpool, Cardiff, Manchester, Southampton, Leeds, Newcastle upon Tyne, Bristol, Sheffield, "
    "Swansea, Kingston upon Hull, Middlesbrough, Coventry, Wolverhampton, Leicester, Stoke-on-Trent, Belfast, Edinburgh, "
    "Nottingham",
    "Air defence": "RAF Bentley Priory, RAF West Drayton",
    "Fighter base": "RAF Coltishall, RAF Leuchars, RAF Wattisham, RAF Binbrook",
    "Missile base": "RAF Woodhall Spa, RAF North Coates, RAF West Raynham",
    "Radar": "RAF Fylingdales, RAF Boulmer, RAF Patrington, RAF Bawdsey, RAF Neatishead, RAF Buchan, RAF Saxa Vord, "
    "RAF Staxton Wold, RAF Feltwell",
}

# place | burst, ours | minutes after 07:00 on 23 June | kilotons | note
DANUBE = """
Vienna, Austria | 2A | 0 | 500
Erding air base | G | 2 | 500
Munich, Germany | A | 2 | 500
Oberammergau | G | 2 | 500 | A depot
Aviano air base | G | 2 | 500
Verona, Italy | A | 2 | 500
Vicenza, Italy | A | 2 | 500
Ghedi air base | G | 3 | 500
Piacenza air base | G | 3 | 500
Graz, Austria | G | 0 | 40 | An ammunition depot
Linz Airport | G | 13 | 20
Klagenfurt Airport | G | 13 | 20
"""

# SAC's priority | name in the study | its coordinates, degrees and minutes | aim points with a letter | name today, for
# Places.tsv.gz. Numbers 97, 146 and 281 could not be found in the scan. A city with no aim point of its own is left out.
SAC_CITIES = """
1 | MOSCOW | 5545-03737 | 14 | Moscow
2 | LENINGRAD | 5956-03020 | 9 | Saint Petersburg
3 | SMOLENSK | 5447-03203 | 3 | Smolensk
4 | VINNITSA | 4913-02829 | 2 | Vinnytsya
5 | SPASSK DALNIY | 4437-13248 | 1 | Spassk-Dal’niy
6 | NOVOSIBIRSK | 5502-08256 | 5 | Novosibirsk
7 | BAKU | 4023-04952 | 6 | Baku
8 | KUYBYSHEV | 5312-05006 | 4 | Samara
9 | UFA | 5443-05556 | 3 | Ufa
10 | NOGINSK | 5551-03826 | 3 | Noginsk
11 | ISTRA | 5556-03652 | 4 | Istra
12 | DZERZHINSK | 5615-04324 | 2 | Dzerzhinsk
13 | PEI PING CHINA | 3955-11624 | 3 | Beijing
14 | TASHKENT | 4118-06916 | 2 | Tashkent
15 | TBILISI | 4143-04449 | 4 | Tbilisi
16 | KAZAN | 5547-04908 | 3 | Kazan
17 | SARATOV | 5132-04601 | 4 | Saratov
18 | MINSK | 5354-02733 | 4 | Minsk
19 | VLADIVOSTOK | 4307-13154 | 3 | Vladivostok
20 | VORONEZH | 5140-03912 | 3 | Voronezh
21 | LVOV | 4951-02402 | 3 | Lviv
22 | KHARKOV | 4958-03615 | 5 | Kharkiv
23 | RIGA | 5659-02409 | 3 | Riga
24 | GROZNYY | 4319-04541 | 2 | Grozny
25 | VOROSHILOV | 4348-13157 | 4 | Ussuriysk
26 | GORKIY | 5619-04400 | 4 | Nizhniy Novgorod
27 | KIYEV | 5027-03030 | 3 | Kyiv
28 | SHANG HAI CHINA | 3115-12129 | 6 | Shanghai
29 | SHCHERBAKOV | 5803-03852 | 3 | Rybinsk
30 | CHIRCHIK | 4130-06937 | 6 | Chirchiq
31 | KALININGRAD | 5442-02031 | 5 | Kaliningrad
32 | SEVASTOPOL | 4437-03332 | 5 | Sevastopol
33 | DNEPRODZERZHINSK | 4831-03438 | 3 | Kamyanske
34 | TALLIN | 5926-02445 | 4 | Tallinn
35 | KHABAROVSK | 4828-13505 | 5 | Khabarovsk
36 | MOLOTOV | 5800-05615 | 5 | Perm
37 | BELOMORSK | 6430-03445 | 2 | Belomorsk
38 | ODESSA | 4628-03044 | 3 | Odesa
39 | ZAPOROZHYE | 4750-03508 | 3 | Zaporizhzhya
40 | OMSK | 5500-07323 | 3 | Omsk
41 | KYSHTYM | 5544-06034 | 4 | Kyshtym
42 | SVERDLOVSK | 5650-06036 | 5 | Yekaterinburg
43 | ROSTOV | 4714-03942 | 6 | Rostov-on-Don
44 | MUKDEN MANCH | 4148-12327 | 6 | Shenyang
45 | NORILSK | 6920-08806 | 2 | Norilsk
46 | ALEKSIN | 5431-03706 | 2 | Aleksin
47 | HAN KOW CHINA | 3034-11416 | 3 | Wuhan
48 | CHITA | 5203-11330 | 2 | Chita
49 | TSING TAO CHINA | 3605-12020 | 0 | Qingdao
50 | USOLYE SIBIRSKOYE | 5245-10341 | 2 | Usol’ye-Sibirskoye
51 | VILNYUS | 5441-02518 | 2 | Vilnius
52 | PETROZAVODSK | 6147-03421 | 2 | Petrozavodsk
53 | KOMSOMOLSK NA AMURE | 5033-13703 | 3 | Komsomolsk-on-Amur
54 | BATUMI | 4139-04139 | 3 | Batumi
55 | IRKUTSK | 5217-10418 | 4 | Irkutsk
56 | KIROVGRAD | 5725-06005 | 3 | Kirovgrad
57 | BRANDENBURG E GER | 5225-01233 | 9 | Brandenburg an der Havel
58 | PRAGUE CZECH | 5005-01425 | 15 | Prague
59 | PLOESTI RUM | 4457-02602 | 12 | Ploieşti
60 | BUDAPEST HUNG | 4730-01905 | 11 | Budapest
61 | BERLIN GER SOVZONE | 5231-01324 | 6 | Berlin
62 | WARSAW POL | 5215-02100 | 8 | Warsaw
63 | BUCHAREST RUM | 4425-02606 | 6 | Bucharest
64 | KRASNODAR | 4502-03900 | 2 | Krasnodar
65 | TUAPSE | 4405-03905 | 2 | Tuapse
66 | GORLOVKA | 4818-03803 | 5 | Horlivka
67 | STALINO | 4759-03750 | 13 | Donetsk
68 | KIROVAKAN | 4049-04429 | 3 | Vanadzor
69 | BEREZNIKI | 5925-05642 | 3 | Berezniki
70 | YAROSLAVL | 5738-03953 | 6 | Yaroslavl
71 | SEROV | 5937-06035 | 2 | Serov
72 | DAIREN MANCH | 3855-12136 | 4 | Dalian
73 | SYZRAN | 5309-04828 | 3 | Syzran
74 | CONSTANTA RUM | 4410-02840 | 6 | Constanţa
75 | CHELYABINSK | 5510-06125 | 5 | Chelyabinsk
76 | AN TUNG MANCH | 4008-12424 | 2 | Dandong
77 | PYONGYANG N KOREA | 3901-12546 | 0 | Pyongyang
78 | TOMSK | 5629-08459 | 2 | Tomsk
79 | KRASNOVODSK | 4000-05300 | 3 | Türkmenbaşy
80 | CHKALOV | 5147-05507 | 4 | Orenburg
81 | ORSK | 5112-05835 | 4 | Orsk
82 | YUZHNO SAKHALINSK | 4657-14244 | 1 | Yuzhno-Sakhalinsk
83 | KRASNOYARSK | 5601-09250 | 3 | Krasnoyarsk
84 | HANG CHOW CHINA | 3015-12010 | 3 | Hangzhou
85 | STALINGRAD | 4842-04430 | 6 | Volgograd
86 | TIEN TSIN CHINA | 3908-11711 | 4 | Tianjin
87 | FU SHUN MANCH | 4152-12353 | 3 | Fushun
88 | COTTBUS E GER | 5146-01420 | 4 | Cottbus
89 | DNEPROPETROVSK | 4828-03502 | 5 | Dnipro
90 | CANTON CHINA | 2307-11315 | 4 | Guangzhou
91 | CHAPAYEVSK | 5258-04942 | 2 | Chapayevsk
92 | SUKHUMI | 4300-04100 | 3 | Sokhumi
93 | OSTASHKOV | 5709-03306 | 2 | Ostashkov
94 | GLAZOV | 5808-05240 | 1 | Glazov
95 | KAPUSTIN YAR | 4834-04547 | 3 | Kapustin Yar
96 | NAN KING CHINA | 3203-11848 | 5 | Nanjing
98 | FERGANA | 4023-07146 | 3 | Fergana
99 | BRESLAU POL | 5107-01703 | 12 | Wrocław
100 | POZNAN POL | 5224-01655 | 7 | Poznań
101 | YEREVAN | 4011-04430 | 5 | Yerevan
102 | MURMANSK | 6858-03305 | 5 | Murmansk
103 | SOVETSKAYA GAVAN | 4858-14018 | 0 | Sovetskaya Gavan’
104 | NIZHNIY TAGIL | 5755-05957 | 4 | Nizhny Tagil
105 | ULAN UDE | 5149-10736 | 4 | Ulan-Ude
106 | TAGANROG | 4713-03855 | 3 | Taganrog
107 | ARKHANGELSK | 6433-04032 | 4 | Arkhangel’sk
108 | BARNAUL | 5320-08348 | 2 | Barnaul
109 | KORSAKOV | 4638-14246 | 0 | Korsakov
110 | KEMEROVO | 5521-08604 | 4 | Kemerovo
111 | CHUNG KING CHINA | 2934-10635 | 3 | Chongqing
112 | MAKHACHKALA | 4259-04730 | 4 | Makhachkala
113 | KIROV | 5836-04942 | 4 | Kirov
114 | ALMA ATA | 4312-07657 | 3 | Almaty
115 | VOLOGDA | 5914-03953 | 3 | Vologda
116 | DROGOBYCH | 4921-02330 | 4 | Drohobych
117 | MALOYAROSLAVETS | 5501-03629 | 2 | Maloyaroslavets
118 | STALINSK | 5345-08707 | 4 | Novokuznetsk
119 | HSIAN CHINA | 3416-10854 | 1 | Xi’an
120 | KALININ | 5652-03555 | 4 | Tver
121 | KHERSON | 4638-03237 | 2 | Kherson
122 | TULA | 5412-03737 | 6 | Tula
123 | NIKOLAYEV | 4658-03200 | 2 | Mykolayiv
124 | ULYANOVSK | 5419-04825 | 4 | Ulyanovsk
125 | NAKHODKA | 4249-13254 | 0 | Nakhodka
126 | MAGNITOGORSK | 5324-05905 | 2 | Magnitogorsk
127 | SIMFEROPOL | 4458-03407 | 2 | Simferopol
128 | FOO CHOW CHINA | 2605-11918 | 0 | Fuzhou
129 | BENDERY | 4649-02928 | 2 | Bender
130 | GURYEV | 4707-05155 | 2 | Atyrau
131 | AN SHAN MANCH | 4107-12257 | 4 | Anshan
132 | HARBIN MANCH | 4545-12639 | 3 | Harbin
133 | TSI NAN CHINA | 3640-11659 | 1 | Jinan
134 | STERLITAMAK | 5337-05558 | 2 | Sterlitamak
135 | IVANOVO | 5700-04100 | 2 | Ivanovo
136 | KURSK | 5144-03611 | 2 | Kursk
137 | CHANG SHA CHINA | 2812-11258 | 1 | Changsha
138 | KUYBYSHEVKA | 5055-12829 | 1 | Belogorsk
139 | POLYARNYY | 6911-03328 | 1 | Polyarnyy
140 | STRYY | 4916-02351 | 1 | Stryi
141 | ALEKSANDROVSK | 5054-14210 | 2 | Aleksandrovsk-Sakhalinskiy
142 | SOFIYA BULG | 4240-02318 | 10 | Sofia
143 | DARMANESTI RUM | 4622-02628 | 4 | Dărmăneşti
144 | LEIPZIG E GER | 5120-01223 | 11 | Leipzig
145 | LIEGNITZ POL | 5112-01610 | 2 | Legnica
147 | GDANSK POL | 5422-01838 | 5 | Gdańsk
148 | DRESDEN E GER | 5103-01345 | 15 | Dresden
149 | VSETIN CZECH | 4920-01802 | 4 | Vsetín
150 | HALLE-MERSEBURG E GER | 5130-01200 | 10 | Halle (Saale)
151 | ERFURT E GER | 5100-01102 | 9 | Erfurt
152 | BRNO CZECH | 4912-01639 | 7 | Brno
153 | JENA E GER | 5056-01135 | 5 | Jena
154 | GLIWICE-SOSNOWIEC POL | 5018-01900 | 45 | Katowice
155 | SAALFELD E GER | 5039-01121 | 5 | Saalfeld
156 | RZESZOW POL | 5001-02159 | 2 | Rzeszów
157 | BRATISLAVA CZECH | 4809-01709 | 4 | Bratislava
158 | GERA E GER | 5052-01205 | 10 | Gera
159 | ZILINA CZECH | 4913-01844 | 3 | Žilina
160 | MORAVSKA OSTRAVA CZECH | 4950-01817 | 14 | Ostrava
161 | CHEMNITZ E GER | 5050-01255 | 8 | Chemnitz
162 | SUHL E GER | 5036-01042 | 4 | Suhl
163 | KOMARNO CZECH | 4746-01808 | 8 | Komárno
164 | PARDUBICE CZECH | 5003-01545 | 7 | Pardubice
165 | ZHDANOV | 4706-03733 | 3 | Mariupol
166 | DESSAU E GER | 5150-01214 | 6 | Dessau
167 | PLZEN CZECH | 4945-01322 | 3 | Pilsen
168 | STALINOGORSK | 5405-03815 | 4 | Novomoskovsk
169 | SOLIKAMSK | 5939-05647 | 2 | Solikamsk
170 | KRAKOW POL | 5003-01958 | 5 | Kraków
171 | PETROPAVLOVSK | 5452-06908 | 2 | Petropavl
172 | TOPOLCANY CZECH | 4833-01812 | 3 | Topoľčany
173 | MAGDEBURG E GER | 5210-01140 | 5 | Magdeburg
174 | SLAVYANSK | 4851-03737 | 5 | Slovyansk
175 | IZHEVSK | 5650-05314 | 1 | Izhevsk
176 | BALKHASH | 4650-07504 | 1 | Balqash
177 | VOROSHILOVGRAD | 4834-03920 | 4 | Luhansk
178 | MOST CZECH | 5032-01339 | 4 | Most
179 | TAMBOV | 5243-04127 | 2 | Tambov
180 | BEZHITSA | 5319-03419 | 6 | Bryansk
181 | USTI NAD LABEM CZECH | 5040-01402 | 4 | Ústí nad Labem
182 | MISKOLC HUNG | 4806-02047 | 1 | Miskolc
183 | LODZ POL | 5145-01926 | 3 | Łódź
184 | BYDGOSZCZ POL | 5310-01800 | 2 | Bydgoszcz
185 | KAMENSK URALSKIY | 5626-06153 | 2 | Kamensk-Ural’skiy
186 | MONCHEGORSK | 6755-03258 | 2 | Monchegorsk
187 | ROSTOCK E GER | 5405-01208 | 0 | Rostock
188 | DUBNICE NAD VAHOM CZECH | 4858-01811 | 3 | Dubnica nad Váhom
189 | STETTIN POL | 5327-01434 | 0 | Szczecin
190 | KRIVOY ROG | 4754-03321 | 3 | Kryvyy Rih
191 | UST KAMENOGORSK | 4958-08239 | 3 | Öskemen
192 | BERNBURG E GER | 5148-01144 | 4 | Bernburg
193 | AKTYUBINSK | 5020-05709 | 2 | Aktobe
194 | PENZA | 5312-04501 | 4 | Penza
195 | KARAGANDA | 4952-07310 | 3 | Karagandy
196 | OSWIECIM POL | 5002-01914 | 5 | Oświęcim
197 | KADIYEVKA | 4833-03839 | 5 | 
198 | ZWICKAU E GER | 5044-01230 | 3 | Zwickau
199 | TAI YUAN CHINA | 3751-11233 | 2 | Taiyuan
200 | VESZPREM HUNG | 4705-01754 | 6 | Veszprém
201 | ORASUL STALIN RUM | 4538-02534 | 3 | Braşov
202 | RATIBOR POL | 5005-01813 | 3 | Racibórz
203 | MOLOTOVSK | 6434-03950 | 0 | Severodvinsk
204 | VOTKINSK | 5703-05358 | 1 | Votkinsk
205 | CLUJ RUM | 4644-02337 | 3 | Cluj-Napoca
206 | GALATI RUM | 4527-02803 | 3 | Galaţi
207 | GORLITZ E GER | 5110-01500 | 2 | Görlitz
208 | DZAUDZHIKAU | 4302-04440 | 3 | Vladikavkaz
209 | KONSTANTINOVKA | 4832-03746 | 2 | Kostyantynivka
210 | ROUDNICE NAD LABEM CZECH | 5025-01415 | 2 | Roudnice nad Labem
211 | KIRIN MANCH | 4351-12635 | 3 | Jilin
212 | ZESTAFONI | 4207-04302 | 1 | Zestaponi
213 | KOLOMNA | 5506-03847 | 1 | Kolomna
214 | LISICHANSK | 4855-03824 | 2 | Lysychansk
215 | SCHWARZHEIDE E GER | 5131-01353 | 4 | Schwarzheide
216 | BREST | 5206-02342 | 2 | Brest
217 | SHAKHTY | 4743-04014 | 2 | Shakhty
218 | KAMENSK SHAKHTINSKIY | 4819-04015 | 2 | Kamensk-Shakhtinsky
219 | KRASNYY LUCH | 4808-03856 | 4 | Khrustalnyi
220 | KANDALAKSHA | 6709-03225 | 3 | Kandalaksha
221 | BALTIYSK | 5438-01954 | 0 | Baltiysk
222 | VLADIMIR | 5608-04025 | 2 | Vladimir
223 | DEBRECEN HUNG | 4731-02139 | 1 | Debrecen
224 | KASHIRA | 5451-03810 | 4 | Kashira
225 | LIPETSK | 5237-03936 | 3 | Lipetsk
226 | ARAD RUM | 4611-02119 | 1 | Arad
227 | NIZHNIY UFALEY | 5553-06001 | 2 | Nizhniy Ufaley
228 | OPPELN POL | 5040-01757 | 2 | Opole
229 | PODOLSK | 5526-03734 | 4 | Podolsk
230 | GOMEL | 5225-03100 | 2 | Homyel'
231 | CHIMKENT | 4220-06937 | 1 | Shymkent
232 | OLOMOUC CZECH | 4936-01715 | 2 | Olomouc
233 | CHANG CHUN MANCH | 4352-12521 | 0 | Changchun
234 | ZLATOUST | 5510-05940 | 2 | Zlatoust
235 | RYAZAN | 5438-03945 | 2 | Ryazan’
236 | PEN CHI MANCH | 4120-12345 | 2 | Benxi
237 | CHEB CZECH | 5005-01222 | 0 | Cheb
238 | URALSK | 5113-05123 | 1 | Oral
239 | SHATURA | 5534-03934 | 2 | Shatura
240 | CZESTOCHOWA POL | 5048-01905 | 2 | Częstochowa
241 | CHENG TU CHINA | 3040-10405 | 1 | Chengdu
242 | RIESA E GER | 5118-01318 | 0 | Riesa
243 | KRONSHTADT | 5959-02947 | 0 | Kronstadt
244 | BALAKHNA | 5629-04337 | 2 | Novaya Balakhna
245 | FRANKFURT E GER | 5221-01433 | 0 | Frankfurt (Oder)
246 | KUTAISI | 4216-04242 | 3 | Kutaisi
247 | OTROKOVICE CZECH | 4913-01731 | 2 | Otrokovice
248 | LUBLIN POL | 5115-02234 | 1 | Lublin
249 | WU CHIN CHINA | 3144-11956 | 2 | Changzhou
250 | KONOTOP | 5115-03312 | 2 | Konotop
251 | HUNEDOARA RUM | 4546-02254 | 2 | Hunedoara
252 | PRZEMYSL POL | 4947-02247 | 2 | Przemyśl
253 | CHEREPOVETS | 5908-03756 | 2 | Cherepovets
254 | MIASS | 5459-06007 | 2 | Miass
255 | TARNOW POL | 5000-02059 | 1 | Tarnów
256 | BELOVO | 5425-08620 | 2 | Belovo
257 | RUBTSOVSK | 5130-08116 | 1 | Rubtsovsk
258 | ALTENBURG E GER | 5059-01227 | 0 | Altenburg
259 | CESKA LIPA CZECH | 5041-01432 | 0 | Česká Lípa
260 | VOLKHOV | 5955-03221 | 2 | Volkhov
261 | TSITSIHAR MANCH | 4722-12356 | 4 | Qiqihar
262 | MICHURINSK | 5254-04030 | 2 | Michurinsk
263 | EISENACH E GER | 5059-01019 | 0 | Eisenach
264 | TIMISOARA RUM | 4547-02113 | 1 | Timişoara
265 | KOLIN CZECH | 5002-01512 | 1 | Kolín
266 | GUBAKHA | 5852-05735 | 1 | Gubakha
267 | DUBROVKA | 5951-03055 | 3 | Dubrovka
268 | EISLEBEN E GER | 5132-01133 | 0 | Eisleben Lutherstadt
269 | ORADEA RUM | 4703-02157 | 1 | Oradea
270 | SMELA | 4914-03153 | 4 | Smila
271 | GYOR HUNG | 4741-01738 | 1 | Győr
272 | ROYA | 4759-03720 | 1 | Kurakhove
273 | ZAGORSK | 5618-03808 | 3 | Sergiyev Posad
274 | INOWROCLAW POL | 5248-01815 | 1 | Inowrocław
275 | BIROBIDZHAN | 4848-13256 | 1 | Birobidzhan
276 | RECITA RUM | 4519-02155 | 0 | Reşiţa
277 | TRINEC CZECH | 4941-01839 | 0 | Třinec
278 | KUEI YANG CHINA | 2635-10643 | 1 | Guiyang
279 | STALIN BULG | 4312-02754 | 1 | Varna
280 | SUPUNG DONG N KOREA | 4027-12457 | 0 | 
282 | BOLOGOYE | 5753-03403 | 3 | Bologoye
283 | LEPAYA | 5632-02100 | 0 | Liepāja
284 | PAVLOGRAD | 4833-03551 | 2 | Pavlohrad
285 | IASI RUM | 4710-02737 | 1 | Iaşi
286 | CHEREMKHOVO | 5309-10303 | 3 | Cheremkhovo
287 | ORSHA | 5431-03026 | 2 | Orsha
288 | SZOLNOK HUNG | 4710-02011 | 0 | Szolnok
289 | KERCH | 4521-03629 | 4 | Kerch
290 | KATAV IVANOVSK | 5446-05811 | 4 | Katav-Ivanovsk
291 | LGOV | 5139-03515 | 1 | L’govskiy
292 | NORDHAUSEN E GER | 5131-01048 | 0 | Nordhausen
293 | PORT ARTHUR MANCH | 3848-12115 | 0 | Lüshun
294 | VITEBSK | 5512-03011 | 1 | Viciebsk
295 | BERDICHEV | 4954-02835 | 3 | Berdychiv
296 | BUNZLAU POL | 5118-01535 | 0 | Bolesławiec
297 | KOHTLA JARVE | 5924-02714 | 3 | Kohtla-Järve
298 | LAN CHOU CHINA | 3603-10345 | 1 | Lanzhou
299 | MOGILEV | 5354-03019 | 3 | Mahilioŭ
300 | KARTALY | 5303-06038 | 1 | Kartaly
"""

# SAC's priority | name in the study | its coordinates. Numbers 53, 87 and 89 could not be found in the scan
SAC_AIRFIELDS = """
1 | BYKHOV | 5331-03012
2 | ORSHA S.W. | 5426-03017
3 | BARANOVICHI | 5306-02603
4 | BOBRUYSK | 5306-02913
5 | PRILUKI | 5034-03219
6 | MINSK/MACHULISHCHE | 5347-02734
7 | POLTAVA | 4937-03430
8 | POCHINOK | 5420-03229
9 | SESHCHA | 5343-03321
10 | OSTROV/GOROKHOVO | 5718-02826
11 | ZHITOMIR/SKOMOROKHI | 5010-02844
12 | SOLTSY | 5808-03019
13 | TARTU | 5824-02646
14 | GOMEL/PRIBYTKI | 5218-03110
15 | STRYY | 4915-02348
16 | SPASSK DALNIY E. | 4436-13253
17 | MELITOPOL | 4654-03519
18 | MIRGOROD | 4956-03339
19 | VOZDVIZHENKA | 4355-13156
20 | KHOROL E. | 4427-13208
21 | BORISPOL | 5022-03055
22 | BELAYA TSERKOV | 4948-03002
23 | CHEPELEVKA | 4947-03025
24 | MOZDOK E. | 4343-04454
25 | TIKSI | 7141-12852
26 | MYS SHMIDTA | 6853-17924W
27 | ANADYR/LENINKA | 6444-17747
28 | PROVIDENIYA/URELIK | 6424-17313W
29 | MURMANSK/VAYENGA | 6902-03325
30 | NIZHNIYE KRESTY | 6845-16121
31 | BRIEG | 5051-01725
32 | SAKI | 4505-03336
33 | BADA N. | 5124-10952
34 | CHERNYAKHOVSK | 5437-02149
35 | KALININ | 5650-03545
36 | KOLOMYYA | 4832-02508
37 | KIROVOGRAD/KANATOVO | 4834-03223
38 | TU CHENG TZU | 3855-12114
39 | SAMTREDIA E. | 4211-04228
40 | PANEVEZYS | 5544-02428
41 | DALLYAR | 4053-04557
42 | KAMI SHIKUKA | 4917-14256
43 | GDOV | 5846-02748
44 | ZELTS E. | 4638-03006
45 | CHERNIGOVKA | 4419-13233
46 | KALININGRAD/ZEYERAPPEN | 5445-02017
47 | AFRIKANDA | 6728-03248
48 | ALAKURTTI | 6658-03021
49 | ARKHANGELSK/YAGODNIK | 6424-04054
50 | OKHOTSK | 5925-14302
51 | MURMASHI | 6849-03248
52 | AMDERMA | 5945-06140
54 | PECHENGA | 6924-03100
55 | PETROZAVODSK N.W. | 6153-03409
56 | DIKSON | 7330-08024
57 | BELOMORSK | 6431-03446
58 | TANYURER | 6451-17413
59 | CHOKURDAKH | 7032-14745
60 | MURMANSK N.E. | 6901-03318
61 | SEYMCHAN | 6253-15225
62 | ARKHANGELSK/OSTROV KEG | 6432-04028
63 | MARKOVO | 6441-17026
64 | ANADYR/MYS NIZMENNY | 6448-17736
65 | KOLA | 6851-03301
66 | KERCH/BAGEROVO | 4524-03616
67 | RAMENSKOYE | 5534-03808
68 | LUKHOVITSY | 5454-03901
69 | SEMIPALATINSK | 5021-08017
70 | GROSS DOLLN | 5302-01333
71 | POWIDZ | 5223-01750
72 | NOVOROSSIYSKOYE | 4321-13235
73 | STANISLAV | 4854-02442
74 | SARABUZ | 4507-03359
75 | ZAPOROZHYE E. | 4752-03519
76 | HANG CHOW | 3020-12013
77 | SIAULIAI | 5554-02323
78 | PARNU | 5824-02429
79 | DEBRECEN | 4730-02138
80 | MODLIN | 5227-02040
81 | KRECHEVITSY | 5837-03123
82 | WERNEUCHEN | 5238-01346
83 | NIKOLAYEVKA | 4305-13312
84 | ARTEM N. | 4324-13210
85 | UKRAINA | 5108-12833
86 | KETON | 4944-14252
88 | KEDAINIAI | 5519-02357
90 | BRIYENI | 4550-02923
91 | ALEKSEYEVSKOYE | 4917-14016
92 | OSH | 4033-07246
93 | CHIAO HSIEN | 3620-12001
94 | TAMBOV | 5242-04122
95 | ORANIENBURG | 5244-01313
96 | WELZOW | 5135-01409
97 | KUNG CHU LING | 4331-12445
98 | PUSHKIN | 5941-03021
99 | OLONETS/NURMALITSY | 6103-03259
100 | KEM/UZHMANA | 6455-03417
"""

ORDER = "scenario place latitude longitude yield burst height weapons minutes assumed note".split()


def places():
    """Towns by name and country, the largest of each name, from the game's own list."""
    with gzip.open(os.path.join(data, "Places.tsv.gz"), "rt", encoding="utf-8") as file:
        lines = file.read().split("\n")
    regions = lines[1 : int(lines[0]) + 1]
    towns = collections.defaultdict(list)
    for line in lines[int(lines[0]) + 1 :]:
        if line:
            name, lat, lon, _, region = line.split("\t")[:5]
            towns[name].append((float(lat), float(lon), regions[int(region)].split(", ")[-1]))
    return towns


def distance(a, b):
    return 111.2 * math.hypot(a[0] - b[0], (a[1] - b[1]) * math.cos(math.radians(a[0])))


def find(name, country="United Kingdom"):
    if name in SITES:
        return SITES[name]
    if ", " in name:
        name, country = name.split(", ")
    return next(at[:2] for at in towns[name] if at[2] == country)


def degrees(text):
    """5545-03737 is 55 degrees 45 minutes north, 37 degrees 37 minutes east."""
    lat, lon, west = re.fullmatch(r"(\d{4})-(\d{5})(W?)", text).groups()
    east = int(lon[:3]) + int(lon[3:]) / 60
    return int(lat[:2]) + int(lat[2:]) / 60, -east if west else east


def letters(name):
    """A name without accents, spaces or capitals, to tell a new name from a new spelling."""
    plain = unicodedata.normalize("NFKD", name.replace("ł", "l").replace("Ł", "L"))
    return re.sub("[^a-z]", "", plain.lower())


def table(text, width):
    for line in text.strip().split("\n"):
        fields = [field.strip() for field in line.split("|")]
        yield fields + [""] * (width - len(fields))


def add(scenario, place, at, kt, burst, weapons=1, height="", minutes="", assumed=(), note=""):
    order = [name for name in ("position", "yield", "burst", "weapons") if name in assumed]
    row = scenario, place, f"{at[0]:.2f}", f"{at[1]:.2f}", f"{kt:g}", burst, height, weapons, minutes, ",".join(order), note
    out.append("\t".join(map(str, row)))


def bursts(text):
    """"2A G" is two air bursts and one ground burst."""
    for word in text.split():
        count, kind, height = re.fullmatch(r"(\d*)([AG])(\d*)", word).groups()
        yield int(count or 1), "air" if kind == "A" else "ground", height


def square_leg():
    for place, kinds, minutes, kt, note in table(SQUARE_LEG, 5):
        for count, burst, height in bursts(kinds):
            add("squareleg", place, find(place), float(kt or 1500), burst, count, height, minutes, [] if kt else ["yield"], note)


def hard_rock():
    share = (48000 - 500) / 53
    for place, kind, off, minutes, kt, note in table(HARD_ROCK, 6):
        lat, lon = find(place)
        if off:
            east, north = map(float, off.split())
            lat, lon = lat + north / 111.2, lon + east / 111.2 / math.cos(math.radians(lat))
            note = f"Missed: about {math.hypot(east, north):.0f} km from the place named"
        flags = ["position"] * bool(off) + ["yield"] * (not kt) + ["burst"] * ("unclear" in note)
        for count, burst, height in bursts(kind):
            add("hardrock", place, (lat, lon), float(kt or round(share)), burst, count, height, minutes or "0-406", flags, note)


def britain():
    for heading, names in BRITAIN_1972.items():
        what, kind, flags = [part.strip() for part in heading.split("|")]
        for place in names.split(", "):
            for count, burst, height in bursts(kind):
                note = f"{what}. {3 * count} weapons sent"
                add("britain1972", place, find(place), 1000, burst, count, height, "", flags.split(",") + ["weapons"], note)
    add("britain1967", "London", find("London"), 900, "air", 10, assumed=["yield"], note="Ten weapons, 9 megatons in all")
    for what, names in BRITAIN_1967.items():
        for place in names.split(", "):
            add("britain1967", place, find(place), 500, "air", 4, note=what + ", usual attack")


def danube():
    for place, kinds, minutes, kt, note in table(DANUBE, 5):
        for count, burst, height in bursts(kinds):
            flags = ["burst"] + ["position"] * ("depot" in note)
            add("danube1965", place.split(",")[0], find(place), float(kt), burst, count, height, minutes, flags, note)


def sac():
    for number, name, at, count, today in table(SAC_CITIES, 5):
        at, plain = degrees(at), re.sub(r" (POL|CZECH|HUNG|RUM|BULG|MANCH|CHINA|E GER|GER SOVZONE|N KOREA)$", "", name)
        if today:
            at = min((town[:2] for town in towns[today]), key=lambda town: distance(at, town))
            assert distance(at, degrees(table_at[number])) < 10, name
        if int(count):
            note = f"City {number} on the list" + ("" if letters(today or plain) == letters(plain) else f", as {plain.title()}")
            add("sac1956", today or plain.title(), at, 160, "air", count, 366, "", ["yield", "weapons"], note)
    for number, name, at in table(SAC_AIRFIELDS, 3):
        flags, note, at = ["yield", "weapons"], f"Airfield {number} on the list", degrees(at)
        if name == "AMDERMA":  # printed ten degrees too far south
            at, flags, note = (69.76, 61.67), flags + ["position"], note + ". The study prints 59 degrees north, not 69"
        title = re.sub(r"\b([NSEW])\.([EW]?)", lambda m: m[0].upper(), name.title().replace("/", ", "))
        add("sac1956", title + " airfield", at, 1700, "ground", 1, "", "", flags, note)


def ota():
    junction = "Junction of I-75 and I-94, Detroit"
    add("detroit1ground", junction, SITES[junction], 1000, "ground", minutes=0)
    add("detroit1air", junction, SITES[junction], 1000, "air", 1, 1829, 0)
    add("detroit25air", junction, SITES[junction], 25000, "air", 1, 5334, 0)
    for name, kt, count in ("leningrad1air", 1000, 1), ("leningrad9air", 9000, 1), ("leningrad10x40", 40, 10):
        add(name, "Leningrad", find("Saint Petersburg, Russia"), kt, "air", count, "", 0, ["position"], "Now Saint Petersburg")


out = []
towns = places()
table_at = {number: at for number, _, at, _, _ in table(SAC_CITIES, 5)}
square_leg()
hard_rock()
britain()
danube()
sac()
ota()
lines = [str(len(SCENARIOS))] + ["\t".join(map(str, scenario)) for scenario in SCENARIOS] + out
with open(os.path.join(data, "Wars.tsv"), "w", encoding="utf-8", newline="\n") as file:
    file.write("\n".join(lines) + "\n")
for scenario in SCENARIOS:
    rows = [dict(zip(ORDER, line.split("\t"))) for line in out if line.startswith(scenario[0] + "\t")]
    weapons = sum(int(row["weapons"]) for row in rows)
    print(f"{scenario[0]:15} {weapons:5} weapons {sum(int(r['weapons']) * float(r['yield']) for r in rows) / 1000:7.1f} Mt")
