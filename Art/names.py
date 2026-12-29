# /// script
# requires-python = ">=3.10"
# dependencies = ["opencc-python-reimplemented"]
# ///
"""What towns and regions are called in the languages of the app: Content/Data/Languages/Towns/*.tsv.gz.

Run with: uv run Art/names.py [FOLDER]
after Art/map.py places and Art/countries.py. The names come from GeoNames, CC BY 4.0. FOLDER may hold alternateNamesV2.zip
(200 MB) and cities1000.zip from https://download.geonames.org/export/dump/, or they are fetched.

Places.tsv.gz has every town under one name, usually the one its own people use. English has a file here too, so that
"Cologne" finds Köln. Each file begins with the number of towns it was made for. Then come the names that differ,
with the number of the region or of the town in Places.tsv.gz: "r213" for Bavaria and "321" for Munich. A name behind
a question mark is only for searching: GeoNames has many English names that are not the usual ones.
"""

import collections
import gzip
import io
import pathlib
import re
import sys
import unicodedata
import urllib.request
import zipfile

from opencc import OpenCC

ROOT = pathlib.Path(__file__).resolve().parent.parent
LANGUAGES = ROOT / "Content/Data/Languages"
DUMP = "https://download.geonames.org/export/dump/"
CODES = ["en"] + sorted(path.stem for path in LANGUAGES.glob("*.tsv"))
CHINESE = {"zh-Hans": 3, "zh-CN": 3, "zh": 2, "zh-Hant": 1, "zh-TW": 1}  # best first
simplified = OpenCC("t2s").convert
# GeoNames has the names that are used in Portugal, and the app speaks the Portuguese of Brazil.
BRAZIL = dict(pair.split(":") for pair in """Moscovo:Moscou;Amesterdão:Amsterdã;Copenhaga:Copenhague;Bagdade:Bagdá;Teerão:Teerã;Nova Iorque:Nova York;
Estugarda:Stuttgart;Madrid:Madri;Helsínquia:Helsinque;Nova Deli:Nova Délhi;Deli:Délhi;Banguecoque:Bangkok;Telavive:Tel Aviv;
Lípsia:Leipzig;Nuremberga:Nuremberg;Mogúncia:Mainz;Lausana:Lausanne;Roterdão:Roterdã;Quieve:Kiev;Talim:Tallinn;Escópia:Skopje;
Zagrebe:Zagreb;Tunes:Túnis;Marraquexe:Marrakech;Nova Orleães:Nova Orleans;Vancôver:Vancouver;Quebeque:Quebec;Otava:Ottawa;
Sídnei:Sydney;Melburne:Melbourne;Carachi:Karachi;Rangum:Yangon;Riade:Riad;Colónia:Colônia;Génova:Gênova;Salónica:Salônica;
Montevideu:Montevidéu;Bona:Bonn;Osaca:Osaka;Hiroxima:Hiroshima;Nagasáqui:Nagasaki;Iocoama:Yokohama;Reiquiavique:Reykjavik;
Taipé:Taipei;Nairobi:Nairóbi;Ilinóis:Illinois;Cuazulo-Natal:KwaZulu-Natal;Pionguiangue:Pyongyang;Quinxassa:Kinshasa;
Sujuão:Sichuan;Fuquiém:Fujian;Carcóvia:Kharkiv;Vílnius:Vilnius;Dublim:Dublin;Hanôver:Hanover;Brema:Bremen;
Ho Chi Minh City (HCMC):Ho Chi Minh""".replace("\n", "").split(";"))


def fetch(name):
    if len(sys.argv) > 1 and (pathlib.Path(sys.argv[1]) / name).exists():
        return (pathlib.Path(sys.argv[1]) / name).read_bytes()
    with urllib.request.urlopen(urllib.request.Request(DUMP + name, headers={"User-Agent": "Impactor/1.0"}), timeout=600) as reply:
        return reply.read()


def rows(text):
    return (line.split("\t") for line in text.splitlines() if line and line[0] != "#")


def drawable(text):
    """As in Art/map.py: without the few marks that the font does not have."""
    kept = lambda c: ord(c) < 0x180 or 0x1EA0 <= ord(c) <= 0x1EF9 or 0x2010 <= ord(c) <= 0x2044 or c in "ƠơƯưȘș"
    other = {"ʻ": "'", "ə": "a", "Ə": "A", "ǝ": "a"}
    simple = lambda c: other.get(c) or "".join(x for x in unicodedata.normalize("NFKD", c) if ord(x) < 0x180)
    return "".join(c if kept(c) else simple(c) for c in unicodedata.normalize("NFC", text))


def fits(name, code):
    """Written the way the language is written."""
    if code == "ja":  # kanji and katakana. Hiragana alone is how a name is read out, and some are Chinese
        if name.encode("cp932", "ignore").decode("cp932") != name:
            return False
        return re.fullmatch(r"[\u3040-\u30ff\u3005\u3400-\u9fff・ー゠＝ヶ]{1,20}", name) and re.search(r"[\u30a0-\u30ff\u3400-\u9fff]", name)
    if code == "zh":
        return re.fullmatch(r"[\u3400-\u9fff·]{2,14}", name)
    return len(name) < 40 and re.match(r"[^\W\d_]", name) and not re.search(r"[\d()/,;\"]", name) and all(unicodedata.name(c, "").startswith("LATIN") or not c.isalpha() for c in name)


lines = gzip.decompress((LANGUAGES.parent / "Places.tsv.gz").read_bytes()).decode().splitlines()
count = int(lines[0])
regions, towns = lines[1:count + 1], [line.split("\t") for line in lines[count + 1:]]
countries = {r[0]: r[4] for r in rows(fetch("countryInfo.txt").decode())}

# From the numbers of GeoNames to those of the app.
where = {(t[1], t[2]): i for i, t in enumerate(towns)}
wanted = {}
for r in rows(zipfile.ZipFile(io.BytesIO(fetch("cities1000.zip"))).read("cities1000.txt").decode()):
    index = where.get((f"{float(r[4]):.3f}", f"{float(r[5]):.3f}"))
    if index is not None and drawable(r[1])[:3] == towns[index][0][:3]:
        wanted[r[0]] = str(index)
index = {region: i for i, region in enumerate(regions)}
for r in rows(fetch("admin1CodesASCII.txt").decode()):
    region = drawable(r[1]) + ", " + countries[r[0].split(".")[0]]
    if region in index:
        wanted[r[3]] = f"r{index[region]}"

found = {code: collections.defaultdict(list) for code in CODES}
with zipfile.ZipFile(io.BytesIO(fetch("alternateNamesV2.zip"))).open("alternateNamesV2.txt") as file:
    for line in io.TextIOWrapper(file, encoding="utf-8"):
        _, place, code, name, preferred, short, colloquial, historic = line.rstrip("\n").split("\t")[:8]
        code, weight = ("zh", CHINESE[code]) if code in CHINESE else (code, 2)
        if place not in wanted or code not in found or colloquial or historic:
            continue
        name = simplified(name) if code == "zh" else unicodedata.normalize("NFC", name)
        if fits(name, code):
            found[code][wanted[place]].append((bool(preferred), weight, name if code in ("ja", "zh") else drawable(name)))

accents = lambda name: sum(ord(c) > 0x7F for c in name)


def bare(name):
    """Letters only, without accents, to see whether two spellings are one name."""
    return "".join(c for c in unicodedata.normalize("NFKD", name.replace("ł", "l").replace("ø", "o")).lower() if c.isalnum())


def choose(names, now, code):
    top = max(names, key=lambda n: n[:2])[:2]
    same = [n[2] for n in names if n[:2] == top]
    if code in ("ja", "zh"):  # 京都 rather than 京都市, if both are in use
        name = min(same, key=len)
        return min((n[2] for n in names if name.startswith(n[2]) and len(n[2]) > 1 and re.fullmatch("|(特別|特别|直辖|直轄)?市|[都府省]", name[len(n[2]):])), key=len, default=name)
    if now in same:
        return now
    # Several of the same standing: the one with its accents. What only adds "city" or "province" is no other name.
    name = max(same, key=lambda n: (accents(n), -len(n)))
    longer = len(bare(name)) > len(bare(now)) and re.search(r"\b" + re.escape(now) + r"\b", name)
    return now if longer or (code == "en" and bare(name) == bare(now)) else name


(LANGUAGES / "Towns").mkdir(exist_ok=True)
for code in CODES:
    theirs = {}
    if code != "en":
        theirs = dict(line.split("\t") for line in (LANGUAGES / "Countries" / f"{code}.tsv").read_text(encoding="utf-8").splitlines())
    out, best = [f"{len(towns)}"], {}
    for at, names in found[code].items():
        if at[0] != "r":
            best[at] = choose(names, towns[int(at)][0], code)
            if code == "en" and best[at] != towns[int(at)][0] and (re.search("[āēīōū]|^Changwat ", best[at]) or not any(n[0] and n[2] == best[at] for n in names)):
                best[at] = "?" + best[at]
        elif code != "en":  # those of the regions are English
            best[at] = choose(names, regions[int(at[1:])].split(", ")[0], code)
    for i, town in enumerate(towns):  # a region that is called like its town stays so
        if regions[int(town[4])].startswith(town[0] + ", ") and best.get(str(i), "?")[0] != "?":
            best[f"r{town[4]}"] = best[str(i)]
    for i, region in enumerate(regions):
        name, comma, country = region.partition(", ")
        while comma and theirs and country not in theirs and ", " in country:  # a region with a comma in its own name
            more, _, country = country.partition(", ")
            name += ", " + more
        new = ", ".join(filter(None, (best.get(f"r{i}", name), theirs.get(country, country)))) if comma else theirs.get(region, region)
        if new != region:
            out.append(f"r{i}\t{new}")
    if code == "pt":
        best = {at: BRAZIL.get(name, name) for at, name in best.items()}
        out = [out[0]] + [f"{at}\t{BRAZIL.get(name, name)}{comma}{rest}".replace("Polónia", "Polônia") for at, _, line in (o.partition("\t") for o in out[1:]) for name, comma, rest in [line.partition(", ")]]
    out += [f"{at}\t{best[str(at)]}" for at in sorted(int(at) for at in best if at[0] != "r") if best[str(at)] != towns[at][0]]
    packed = gzip.compress(("\n".join(out) + "\n").encode(), 9, mtime=0)
    (LANGUAGES / "Towns" / f"{code}.tsv.gz").write_bytes(packed)
    print(code, len(out) - 1, "names,", len(packed) // 1000, "kB")
