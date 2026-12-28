# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "pillow"]
# ///
"""Download the world map and place names. Run with "uv run Art/map.py", then "Tools/unreal.sh materials".

Writes Art/Source/Earth.jpg, Lights.jpg and Borders.png, and Content/Data/Places.tsv.gz. See Art/Source/CREDITS.md.
To make only some of them: uv run Art/map.py lights places
"""

import concurrent.futures
import gzip
import io
import os
import struct
import sys
import unicodedata
import urllib.request
import zipfile

import numpy as np
from PIL import Image

WIDE, HIGH = 8192, 4096
KM_PER_DEGREE = 6371 * np.pi / 180
REACH_KM = 40  # of the distance stored around each border

here = os.path.dirname(os.path.abspath(__file__))
source = os.path.join(here, "Source")
data = os.path.join(here, "..", "Content", "Data")


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": "Impactor/1.0"})
    with urllib.request.urlopen(request, timeout=120) as reply:
        return reply.read()


def picture(layer):
    """The whole world from one layer of NASA's Global Imagery Browse Services."""
    tile = 1024
    image = Image.new("RGB", (WIDE, HIGH))

    def part(at):
        x, y = at
        step = 360 * tile / WIDE
        west, north = -180 + x * step, 90 - y * step
        return at, fetch(
            "https://gibs.earthdata.nasa.gov/wms/epsg4326/best/wms.cgi?SERVICE=WMS&REQUEST=GetMap&VERSION=1.1.1"
            f"&LAYERS={layer}&STYLES=&FORMAT=image/png&SRS=EPSG:4326"
            f"&BBOX={west},{north - step},{west + step},{north}&WIDTH={tile}&HEIGHT={tile}"
        )

    places = [(x, y) for y in range(HIGH // tile) for x in range(WIDE // tile)]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for (x, y), png in pool.map(part, places):
            image.paste(Image.open(io.BytesIO(png)).convert("RGB"), (x * tile, y * tile))
    return image


def world():
    picture("BlueMarble_ShadedRelief_Bathymetry").save(os.path.join(source, "Earth.jpg"), quality=86, optimize=True)


def lights():
    """The lights at night. The picture has them over land in blue moonlight, which has to go: it is twice as blue as red."""
    red, _, blue = np.moveaxis(np.asarray(picture("VIIRS_Black_Marble&TIME=2016-01-01")).astype(np.float32), 2, 0)
    light = np.clip((red - 0.52 * blue - 2) / 130, 0, 1)
    Image.fromarray(np.rint(255 * light).astype(np.uint8)).convert("RGB").save(os.path.join(source, "Lights.jpg"), quality=88, optimize=True)


def lines(name):
    """The lines of a Natural Earth shapefile, each as an array of (longitude, latitude)."""
    archive = zipfile.ZipFile(io.BytesIO(fetch(f"https://naciscdn.org/naturalearth/{name}.zip")))
    raw = archive.read(os.path.basename(name) + ".shp")
    at = 100
    while at < len(raw):
        length = 2 * struct.unpack(">i", raw[at + 4 : at + 8])[0]
        record = raw[at + 8 : at + 8 + length]
        at += 8 + length
        if struct.unpack("<i", record[:4])[0] == 0:
            continue
        parts, points = struct.unpack("<2i", record[36:44])
        starts = list(struct.unpack(f"<{parts}i", record[44 : 44 + 4 * parts])) + [points]
        xy = np.frombuffer(record, "<f8", 2 * points, 44 + 4 * parts).reshape(-1, 2)
        yield from (xy[a:b] for a, b in zip(starts, starts[1:]))


def distances(name):
    """How far each pixel of the map is from the nearest line, in km, up to REACH_KM."""
    field = np.full((HIGH, WIDE), REACH_KM, np.float32)
    degree = WIDE / 360
    for line in lines(name):
        for (x0, y0), (x1, y1) in zip(line, line[1:]):
            shrink = max(0.02, np.cos(np.radians((y0 + y1) / 2)))
            reach_y = REACH_KM / KM_PER_DEGREE
            reach_x = min(60, reach_y / shrink)
            top = max(0, int((90 - max(y0, y1) - reach_y) * degree))
            bottom = min(HIGH, int((90 - min(y0, y1) + reach_y) * degree) + 2)
            left = int(np.floor((min(x0, x1) - reach_x + 180) * degree))
            right = int((max(x0, x1) + reach_x + 180) * degree) + 2
            columns = np.arange(left, right)
            x = (columns + 0.5) / degree - 180
            y = 90 - (np.arange(top, bottom) + 0.5) / degree
            # Flat geometry around the middle of the segment, which is short.
            ax, ay = (x[None, :] - x0) * shrink, (y - y0)[:, None]
            bx, by = (x1 - x0) * shrink, y1 - y0
            along = np.clip((ax * bx + ay * by) / max(1e-12, bx * bx + by * by), 0, 1)
            away = np.hypot(ax - along * bx, ay - along * by) * KM_PER_DEGREE
            rows = np.arange(top, bottom)[:, None]
            wrapped = columns[None, :] % WIDE
            field[rows, wrapped] = np.minimum(field[rows, wrapped], away)
    return field


def borders():
    layers = [distances(n) for n in ("10m/cultural/ne_10m_admin_0_boundary_lines_land", "50m/physical/ne_50m_coastline")]
    layers.append(np.full((HIGH, WIDE), 0, np.float32))
    pixels = np.stack(layers, -1) * 255 / REACH_KM
    Image.fromarray(np.rint(pixels).astype(np.uint8)).save(os.path.join(source, "Borders.png"), optimize=True)


def drawable(text):
    """Without the few marks that Unreal's font does not have, such as the cedilla of h."""
    kept = lambda c: ord(c) < 0x180 or 0x1EA0 <= ord(c) <= 0x1EF9 or 0x2010 <= ord(c) <= 0x2044 or c in "ƠơƯưȘș"
    other = {"ʻ": "'", "ə": "a", "Ə": "A", "ǝ": "a"}
    simple = lambda c: other.get(c) or "".join(x for x in unicodedata.normalize("NFKD", c) if ord(x) < 0x180)
    return "".join(c if kept(c) else simple(c) for c in unicodedata.normalize("NFC", text))


def places():
    """Every town with more than 1000 people: name, latitude, longitude, people, region, plain spelling if different."""
    dump = "https://download.geonames.org/export/dump/"
    rows = lambda text: (line.split("\t") for line in text.decode().splitlines() if line and line[0] != "#")
    countries = {r[0]: r[4] for r in rows(fetch(dump + "countryInfo.txt"))}
    regions = {r[0]: r[1] for r in rows(fetch(dump + "admin1CodesASCII.txt"))}
    towns = zipfile.ZipFile(io.BytesIO(fetch(dump + "cities1000.zip"))).read("cities1000.txt")
    names, out = {}, []
    # PPLX is part of a town, and the last two no longer exist.
    kept = (r for r in rows(towns) if r[7] not in ("PPLX", "PPLH", "PPLQ"))
    for r in sorted(kept, key=lambda r: -int(r[14])):
        region = ", ".join(filter(None, (drawable(regions.get(r[8] + "." + r[10], "")), countries[r[8]])))
        index = names.setdefault(region, len(names))
        name = drawable(r[1]) if len(drawable(r[1])) > len(r[1]) / 2 else r[2]
        plain = r[2] if r[2] != name else ""
        out.append("\t".join((name, f"{float(r[4]):.3f}", f"{float(r[5]):.3f}", r[14], str(index), plain)).rstrip("\t"))
    text = f"{len(names)}\n" + "\n".join(names) + "\n" + "\n".join(out) + "\n"
    os.makedirs(data, exist_ok=True)
    with open(os.path.join(data, "Places.tsv.gz"), "wb") as file:
        file.write(gzip.compress(text.encode(), 9, mtime=0))
    print(len(out), "places")


def moon():
    """The whole Moon: its colours, and in the fourth channel how high the ground lies, from 10 km below to 10.5 km above the mean.
    NASA's Scientific Visualization Studio, CGI Moon Kit, https://svs.gsfc.nasa.gov/4720"""
    kit = "https://assets.science.nasa.gov/content/dam/science/cds/svs/a000000/a004700/a004720/"
    colour = Image.open(io.BytesIO(fetch(kit + "lroc_color_poles_2k.tif"))).convert("RGB")
    half_metres = np.asarray(Image.open(io.BytesIO(fetch(kit + "ldem_4_uint.tif")))).astype(np.float32)  # above 1727.4 km from its middle
    height = Image.fromarray((half_metres / 2 - 10000) / 1000).resize(colour.size, Image.BICUBIC)
    share = np.clip((np.asarray(height) + 10) / 20.5, 0, 1)
    colour.putalpha(Image.fromarray(np.rint(255 * share).astype(np.uint8)))
    colour.save(os.path.join(source, "Moon.png"), optimize=True)


everything = {"world": world, "lights": lights, "borders": borders, "places": places, "moon": moon}
for name in sys.argv[1:] or everything:
    everything[name]()
