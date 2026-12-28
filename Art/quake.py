# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "netCDF4", "pillow"]
# ///
"""Make the three files that earthquakes need, for ImpactCore's Quake.h.

Content/Data/Faults.bin     how deep the plates lie where one slides under another
Content/Data/Countries.bin  which country is where, and how deadly shaking has been in it
Content/Data/Edges.bin      where two plates meet, and how they move there

Run with: uv run Art/quake.py, or name some of them: uv run Art/quake.py edges
Slab2 (140 MB) has to be saved by hand as Saved/Quake/slab2.tar.gz, because its site refuses scripts:
https://www.sciencebase.gov/catalog/item/5aa1b00ee4b0b1c392e86467
Sources are credited in Art/Source/CREDITS.md. Docs/QUAKES.md explains what they are used for.
"""

import io
import os
import re
import struct
import sys
import tarfile
import urllib.request
import zipfile

import netCDF4
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = os.path.join(HERE, "..", "Saved", "Quake")
DATA = os.path.join(HERE, "..", "Content", "Data")
DEATHS = "https://raw.githubusercontent.com/usgs/pager/master/losspager/data/fatality.xml"
BORDERS = "https://naciscdn.org/naturalearth/50m/cultural/ne_50m_admin_0_map_units.zip"
STATES = "https://naciscdn.org/naturalearth/50m/cultural/ne_50m_admin_1_states_provinces.zip"

EDGES = "https://raw.githubusercontent.com/fraxen/tectonicplates/master/original/PB2002_steps.dat.txt"
CLASSES = ("CRB", "CTF", "CCB", "OSR", "OTF", "OCB", "SUB")  # in the order of PlateEdges::Kind

STEP = 0.1  # degrees between points, in both files
DEEPEST = 70  # km. Plates do not stick to each other below about 50
# Where two continents collide or an old plate sinks under one. Their earthquakes are like others in the crust.
CONTINENTS = {"him", "hin", "pam"}


def fetch(url):
    path = os.path.join(KEEP, os.path.basename(url))
    if not os.path.exists(path):
        with urllib.request.urlopen(url, timeout=60) as reply:
            data = reply.read()
        with open(path, "wb") as f:
            f.write(data)
    with open(path, "rb") as f:
        return f.read()


def ground(x, y):
    """Height of the ground above sea level in km, from the file that Art/relief.py makes."""
    with open(os.path.join(DATA, "Relief.bin"), "rb") as f:
        data = f.read()
    wide, high = struct.unpack("<2H", data[4:8])
    heights = (np.frombuffer(data, "<u2", offset=8).reshape(high, wide) & 0x7FFF) - 12000.0
    column, row = ((x + 180) / 360 % 1) * wide, (y + 90) / 180 * high
    return heights[np.minimum(row.astype(int), high - 1)[:, None], column.astype(int)[None, :]] / 1000


def faults():
    out, count, points = [], 0, 0
    with tarfile.open(os.path.join(KEEP, "slab2.tar.gz")) as archive:
        for member in sorted(archive.getmembers(), key=lambda m: m.name):
            name = os.path.basename(member.name)
            if not re.fullmatch(r"\w{3}_slab2_dep_.*\.grd", name) or name[:3] in CONTINENTS:
                continue
            grid = netCDF4.Dataset(name, memory=archive.extractfile(member).read())
            x, y = np.asarray(grid["x"][:]), np.asarray(grid["y"][:])
            depth = -np.ma.filled(grid["z"][:].astype(np.float64), np.nan)
            every = round(STEP / (x[1] - x[0]))
            x, y, depth = x[::every], y[::every], depth[::every, ::every]
            depth = depth + ground(x, y)  # below the ground or the sea floor, instead of below the sea
            depth[~(depth <= DEEPEST)] = np.nan
            assert abs(x[1] - x[0] - STEP) < 1e-6 and abs(y[1] - y[0] - STEP) < 1e-6
            rows = []
            for row in depth:
                there = np.flatnonzero(np.diff(np.concatenate([[0], np.isfinite(row), [0]])))
                runs = there.reshape(-1, 2)
                rows.append(struct.pack("<H", len(runs)))
                for a, b in runs:
                    rows.append(struct.pack("<2H", a, b - a) + np.rint(np.maximum(row[a:b], 0) * 100).astype("<u2").tobytes())
                    points += b - a
            out.append(name[:3].encode() + b"\0" + struct.pack("<2f2H", x[0], y[0], len(x), len(y)) + b"".join(rows))
            count += 1
    data = b"SLAB" + struct.pack("<If", count, STEP) + b"".join(out)
    with open(os.path.join(DATA, "Faults.bin"), "wb") as f:
        f.write(data)
    print(f"{count} plates, {points} points, {len(data) / 1e3:.0f} kB")


def shapes(url, column):
    """The outlines in a Natural Earth file, each with one column of its table."""
    archive = zipfile.ZipFile(io.BytesIO(fetch(url)))
    name = os.path.basename(url)[:-4]
    table, raw = archive.read(name + ".dbf"), archive.read(name + ".shp")
    records, head, wide = struct.unpack("<IHH", table[4:12])
    offset = 1
    for at in range(32, head - 1, 32):
        size = table[at + 16]
        if table[at : at + 11].split(b"\0")[0].decode() == column:
            break
        offset += size
    else:
        raise KeyError(column)
    names = [table[head + i * wide + offset : head + i * wide + offset + size].decode().strip("\0 ") for i in range(records)]
    at = 100
    for name in names:
        length = 2 * struct.unpack(">i", raw[at + 4 : at + 8])[0]
        record = raw[at + 8 : at + 8 + length]
        at += 8 + length
        parts, points = struct.unpack("<2i", record[36:44])
        starts = list(struct.unpack(f"<{parts}i", record[44 : 44 + 4 * parts])) + [points]
        xy = np.frombuffer(record, "<f8", 2 * points, 44 + 4 * parts).reshape(-1, 2)
        yield name, [xy[a:b] for a, b in zip(starts, starts[1:])]


def countries():
    models = {}
    for tag in re.findall(rb"<model [^>]*>", fetch(DEATHS)):
        get = lambda key: re.search(rb'\b%s="([^"]*)"' % key, tag)[1].decode()
        assert get(b"fform") == "lognormal"
        models[get(b"ccode")] = (float(get(b"theta")), float(get(b"beta")), float(get(b"gnormvalue")))

    # Places without a code of their own go by the numbers of the country around them.
    around = {"SOL": "SO", "CYN": "CY", "KAS": "IN", "KOS": "RS"}
    codes = [around.get(name) for name, _ in shapes(BORDERS, "ADM0_A3")]
    places = [(code or name, ring) for code, (name, rings) in zip(codes, shapes(BORDERS, "ISO_A2_EH")) for ring in rings]
    size = lambda ring: abs(np.sum(ring[:-1, 0] * ring[1:, 1] - ring[1:, 0] * ring[:-1, 1])) / 2
    places.sort(key=lambda p: -size(p[1]))  # so that Lesotho lies on top of South Africa
    # The model has numbers of its own for California.
    places += [("XF", ring) for name, rings in shapes(STATES, "iso_3166_2") if name == "US-CA" for ring in rings]
    known = sorted({name for name, _ in places if name in models})
    assert all(name in models for name, _ in places if name != "-99")
    wide, high = round(360 / STEP), round(180 / STEP)
    image = Image.new("L", (wide, high))
    draw = ImageDraw.Draw(image)
    for name, ring in places:
        if name in models:
            draw.polygon([((x + 180) / STEP - 0.5, (90 - y) / STEP - 0.5) for x, y in ring], fill=known.index(name) + 1)
    cells = np.asarray(image).copy()
    for _ in range(8):  # so that nobody on a coast or a small island is left out
        for axis, by in ((0, 1), (0, -1), (1, 1), (1, -1)):
            beside = np.roll(cells, by, axis)
            cells = np.where(cells == 0, beside, cells)
    out = [b"LAND", struct.pack("<I", len(known))]
    out += [name.encode() + struct.pack("<3f", *models[name]) for name in known]
    out.append(struct.pack("<2H", wide, high))
    flat = cells.ravel()
    starts = np.concatenate([[0], np.flatnonzero(np.diff(flat)) + 1, [flat.size]])
    for a, b in zip(starts, starts[1:]):
        for left in range(int(b - a), 0, -65535):
            out.append(struct.pack("<BH", flat[a], min(left, 65535)))
    data = b"".join(out)
    with open(os.path.join(DATA, "Countries.bin"), "wb") as f:
        f.write(data)
    print(f"{len(known)} countries, {len(data) / 1e3:.0f} kB")


def edges():
    """The columns are described in PB2002_steps_desc.txt beside the file."""
    out = []
    for line in fetch(EDGES).decode().splitlines():
        ends = [float(line[a:b]) for a, b in ((12, 20), (21, 28), (29, 37), (38, 45))]
        apart, right = float(line[66:72]), float(line[73:79])
        out.append(struct.pack("<6fB", *ends, apart, right, CLASSES.index(re.sub("[^A-Z]", "", line[90:96]))))
    data = b"EDGE" + struct.pack("<I", len(out)) + b"".join(out)
    with open(os.path.join(DATA, "Edges.bin"), "wb") as f:
        f.write(data)
    print(f"{len(out)} pieces of the edges of plates, {len(data) / 1e3:.0f} kB")


if __name__ == "__main__":
    os.makedirs(KEEP, exist_ok=True)
    for make in [globals()[name] for name in sys.argv[1:]] or (faults, countries, edges):
        make()
