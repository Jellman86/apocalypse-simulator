# /// script
# requires-python = ">=3.10"
# dependencies = []
# ///
"""Check Content/Data/Wars.tsv: it parses, places are in the right countries, totals match the published ones.

Run with: uv run Tests/wars_check.py
"""

import collections
import gzip
import math
import os
import re

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Data")
FIELDS = "scenario place latitude longitude yield burst height weapons minutes assumed note".split()

BLOC = {"Russia", "Belarus", "Ukraine", "Moldova", "Estonia", "Latvia", "Lithuania", "Georgia", "Armenia", "Azerbaijan",
        "Kazakhstan", "Uzbekistan", "Turkmenistan", "Kyrgyzstan", "Tajikistan", "Poland", "Germany", "Czechia", "Slovakia",
        "Hungary", "Romania", "Bulgaria", "China", "North Korea"}
UK = {"United Kingdom"}
# scenario: countries, places, weapons, megatons (None where nothing was published to compare with, see Docs/SCENARIOS.md)
EXPECTED = {
    "squareleg": (UK, None, (125, 131), (195, 210)),       # 125 without Northern Ireland and about 200 Mt; 131 and 205 Mt
    "hardrock": (UK, None, (54, 54), (47.9, 48.1)),        # 54 weapons, about 48 Mt
    "britain1972": (UK, 106, (107, 107 * 3), None),        # 106 targets, at least one weapon each
    "britain1967": (UK, None, None, None),                 # the source says 81 targets but names 91
    "danube1965": ({"Austria", "Germany", "Italy"}, 12, (13, 30), (5.08, 7.45)),  # 30 weapons, 7.45 Mt with the rest
    "sac1956": (BLOC, None, (1, 3400), None),              # 3,400 aim points in the whole study
    "detroit1ground": ({"United States", "Canada"}, 1, (1, 1), (1, 1)),
    "detroit1air": ({"United States", "Canada"}, 1, (1, 1), (1, 1)),
    "detroit25air": ({"United States", "Canada"}, 1, (1, 1), (25, 25)),
    "leningrad1air": ({"Russia"}, 1, (1, 1), (1, 1)),
    "leningrad9air": ({"Russia"}, 1, (1, 1), (9, 9)),
    "leningrad10x40": ({"Russia"}, 1, (10, 10), (0.4, 0.4)),
}
problems = []


def check(good, message):
    if not good:
        problems.append(message)


def read():
    path = os.path.join(DATA, "Wars.tsv")
    check(os.path.getsize(path) < 300_000, "the file is too large")
    with open(path, encoding="utf-8") as file:
        lines = file.read().rstrip("\n").split("\n")
    n = int(lines[0])
    return [line.split("\t") for line in lines[1 : n + 1]], [line.split("\t") for line in lines[n + 1 :]]


def country_finder():
    """The country of the nearest town, looking further out until there is one."""
    with gzip.open(os.path.join(DATA, "Places.tsv.gz"), "rt", encoding="utf-8") as file:
        lines = file.read().rstrip("\n").split("\n")
    n = int(lines[0])
    regions, cells = lines[1 : n + 1], collections.defaultdict(list)
    for line in lines[n + 1 :]:
        _, lat, lon, _, region = line.split("\t")[:5]
        cells[math.floor(float(lat)), math.floor(float(lon))].append((float(lat), float(lon), int(region)))

    def nearest(lat, lon):
        wide = math.cos(math.radians(lat))
        for reach in (1, 3, 9):
            near = [
                (111.2 * math.hypot(lat - a, ((lon - b + 180) % 360 - 180) * wide), region)
                for y in range(math.floor(lat) - reach, math.floor(lat) + reach + 1)
                for x in range(math.floor(lon) - 2 * reach, math.floor(lon) + 2 * reach + 1)
                for a, b, region in cells.get((y, (x + 180) % 360 - 180), [])
            ]
            if near:
                km, region = min(near)
                return regions[region].split(", ")[-1], km
        return None, math.inf

    return nearest


scenarios, rows = read()
check(all(len(s) == 8 and all(s) for s in scenarios), "a scenario has a missing field")
check([s[0] for s in scenarios] == list(EXPECTED), "the scenarios are not the expected ones")
for s in scenarios:
    check(s[5].startswith("https://"), f"{s[0]} has no link to its source")
    check(1945 <= int(s[2]) <= 2000, f"{s[0]} is not a historical scenario")

country = country_finder()
groups = collections.defaultdict(list)
for line in rows:
    if len(line) != len(FIELDS):
        check(False, f"wrong number of fields: {line}")
        continue
    row = dict(zip(FIELDS, line))
    where = f"{row['scenario']}, {row['place']}"
    groups[row["scenario"]].append(row)
    check(row["scenario"] in EXPECTED and row["place"], f"{where}: unknown scenario or no place")
    check(re.fullmatch(r"-?\d+\.\d\d", row["latitude"]) and re.fullmatch(r"-?\d+\.\d\d", row["longitude"]), f"{where}: position")
    check(1 <= float(row["yield"]) <= 25000 and int(row["weapons"]) >= 1, f"{where}: yield or number of weapons")
    check(row["burst"] in ("air", "ground"), f"{where}: burst")
    check(not row["height"] or (row["burst"] == "air" and 100 < float(row["height"]) < 12000), f"{where}: height")
    check(re.fullmatch(r"(\d+(-\d+)?)?", row["minutes"]), f"{where}: minutes")
    check(set(filter(None, row["assumed"].split(","))) <= {"position", "yield", "burst", "weapons"}, f"{where}: assumed")
    found, km = country(float(row["latitude"]), float(row["longitude"]))
    check(found in EXPECTED[row["scenario"]][0], f"{where}: in {found}")
    check(km < (700 if row["scenario"] == "sac1956" else 90), f"{where}: {km:.0f} km from the nearest town")

for name, (_, sites, weapons, megatons) in EXPECTED.items():
    group = groups[name]
    n = sum(int(row["weapons"]) for row in group)
    mt = sum(int(row["weapons"]) * float(row["yield"]) for row in group) / 1000
    places = len({row["place"] for row in group})
    check(not sites or places == sites, f"{name}: {places} places, not {sites}")
    check(not weapons or weapons[0] <= n <= weapons[1], f"{name}: {n} weapons, not {weapons}")
    check(not megatons or megatons[0] <= round(mt, 2) <= megatons[1], f"{name}: {mt:.2f} megatons, not {megatons}")
    print(f"{name:15} {places:4} places {n:5} weapons {mt:7.2f} Mt")


def total(name, **want):
    """Weapons and megatons in the rows that have these values."""
    some = [row for row in groups[name] if all(row[key] == value for key, value in want.items())]
    return sum(int(r["weapons"]) for r in some), sum(int(r["weapons"]) * float(r["yield"]) for r in some) / 1000


check(total("squareleg", burst="ground")[0] == 69, "Square Leg should have 69 ground bursts")
check(total("squareleg", assumed="") == (10, 23.0), "Square Leg should have 10 known yields adding to 23 megatons")
check(total("britain1967", place="London") == (10, 9.0), "London in 1967 should have 10 weapons and 9 megatons")
check(total("danube1965", **{"yield": "500"})[0] == 10, "the 1965 paper should have ten weapons of 500 kilotons")
order = [int(re.search(r"City (\d+)", r["note"])[1]) for r in groups["sac1956"] if r["note"].startswith("City")]
check(order == sorted(set(order)) and max(order) <= 300, "SAC cities are out of order")

print("\n".join(problems) or f"All good: {len(scenarios)} scenarios, {len(rows)} lines")
raise SystemExit(bool(problems))
