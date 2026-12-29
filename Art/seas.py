# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow", "opencc-python-reimplemented"]
# ///
"""Which sea is where: Content/Data/Seas.tsv.gz, and what it is called in the languages of the app: Content/Data/Languages/Seas/*.tsv.

Run with: uv run Art/seas.py [FILE]
The outlines and the names are from Natural Earth, 1:50m, in the public domain. FILE may be ne_50m_geography_marine_polys.geojson, or it is fetched.

The first line has the size of the map and how many names there are. Then come the names, one on each line, and the rows of the map from north to
south, each from 180 degrees west to east. Each row is a list such as "3*120 0*8": the third name for 120 squares, then nothing for 8.
"""

import gzip
import itertools
import json
import pathlib
import sys
import urllib.request

from opencc import OpenCC
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
LANGUAGES = ROOT / "Content/Data/Languages"
URL = "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_50m_geography_marine_polys.geojson"
FINE = 4  # squares for each degree
WIDE, HIGH = 360 * FINE, 180 * FINE
# These say less than the sea around them, or lie on land.
LEFT_OUT = {"river", "reef"}
ENGLISH = {"The North Western Passages": "Northwest Passage", "Cook Inlet": "Cook Inlet"}
# Names that are wrong, too short to be understood here, or in another language.
THEIRS = {
    "de": {"Bay of Campeche": "Bucht von Campeche"},
    "es": {"Chukchi Sea": "mar de Chukotka", "Mediterranean Sea": "mar Mediterráneo", "Bay of Plenty": "bahía de Plenty", "Cook Inlet": "ensenada de Cook"},
    "fr": {"Seto Inland Sea": "mer intérieure de Seto"},
    "pl": {"Bay of Campeche": "Zatoka Campeche", "Gulf of Maine": "Zatoka Maine", "Ungava Bay": "Zatoka Ungava", "Seto Inland Sea": "Morze Wewnętrzne Seto"},
    "pt": {"Greenland Sea": "Mar da Groenlândia", "Seto Inland Sea": "Mar Interior de Seto"},
}
# What kind of water it is has a small first letter in these languages. The source is not of one mind about that.
SMALL = {"fr": "mer golfe baie détroit canal océan passage grande", "es": "mar golfo bahía estrecho canal océano pasaje paso ensenada gran",
         "it": "mare mar golfo baia stretto stretti canale oceano grande passaggio"}
simplified = OpenCC("t2s").convert

if len(sys.argv) > 1:
    data = json.loads(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8"))
else:
    with urllib.request.urlopen(urllib.request.Request(URL, headers={"User-Agent": "Impactor/1.0"}), timeout=120) as reply:
        data = json.load(reply)


def polygons(shape):
    return [shape["coordinates"]] if shape["type"] == "Polygon" else shape["coordinates"]


def area(rings):
    ring = rings[0]
    return abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in itertools.pairwise(ring))) / 2


seas = {}
for feature in data["features"]:
    of = feature["properties"]
    if of["featurecla"] in LEFT_OUT:
        continue
    english = ENGLISH.get(of["name"]) or of["name_en"] or of["name"]
    name, shapes = seas.setdefault(english, (of, []))
    shapes.extend(polygons(feature["geometry"]))

# The small ones are parts of the large ones, so they come later.
order = sorted(seas, key=lambda name: -sum(map(area, seas[name][1])))
chart = Image.new("L", (WIDE, HIGH), 0)
for number, name in enumerate(order, 1):
    draw = ImageDraw.Draw(chart)
    for rings in seas[name][1]:
        hole = Image.new("L", chart.size, 0)
        inside = ImageDraw.Draw(hole)
        for i, ring in enumerate(rings):
            inside.polygon([((x + 180) * FINE - 0.5, (90 - y) * FINE - 0.5) for x, y in ring], fill=0 if i else 255)
        chart.paste(number, mask=hole)
cells = list(chart.tobytes())
# The coast is not as fine here as on the map of the depths, which says what is sea. So each reaches over it a little.
for _ in range(3):
    old = cells[:]
    for i, value in enumerate(old):
        if value:
            continue
        y, x = divmod(i, WIDE)
        around = [old[v * WIDE + (x + dx) % WIDE] for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)) if 0 <= (v := y + dy) < HIGH]
        cells[i] = max(around)
rows = [" ".join(f"{value}*{len(list(run))}" for value, run in itertools.groupby(cells[y * WIDE:(y + 1) * WIDE])) for y in range(HIGH)]
text = "\n".join([f"{WIDE}\t{HIGH}\t{len(order)}", *order, *rows]) + "\n"
packed = gzip.compress(text.encode("utf-8"), 9, mtime=0)
(ROOT / "Content/Data/Seas.tsv.gz").write_bytes(packed)
print(len(order), "seas,", len(packed), "bytes")

(LANGUAGES / "Seas").mkdir(exist_ok=True)
for path in sorted(LANGUAGES.glob("*.tsv")):
    lines, missing = [], []
    for name in sorted(order):
        theirs = THEIRS.get(path.stem, {}).get(name) or seas[name][0].get(f"name_{path.stem}")
        if not theirs:
            missing.append(name)
            continue
        if theirs.split()[0].lower() in SMALL.get(path.stem, "").split():
            theirs = theirs[0].lower() + theirs[1:]
        lines.append(f"{name}\t{simplified(theirs) if path.stem == 'zh' else theirs}")
    (LANGUAGES / "Seas" / path.name).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(path.stem, len(lines), "missing:", missing)
