# /// script
# dependencies = ["numpy"]
# ///
"""Make Content/Data/Relief.bin, the height of the ground and sea floor used by ImpactCore's Relief class.

Run with: uv run Art/relief.py
Fetches about 1 GB the first time and keeps it in Saved/Relief. Sources are credited in Art/Source/CREDITS.md.
"""

import http.client
import json
import os
import struct
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = os.path.join(HERE, "..", "Saved", "Relief")
OUT = os.path.join(HERE, "..", "Content", "Data", "Relief.bin")
ETOPO = (
    "https://www.ngdc.noaa.gov/thredds/dodsC/global/ETOPO2022/60s/60s_surface_elev_netcdf/"
    "ETOPO_2022_v1_60s_N90W180_surface.nc.dods?z.z[%d:1:%d][0:1:21599]"
)
LAND = "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_10m_land.geojson"

ROWS, COLUMNS = 10800, 21600  # one arc minute, from the south pole and 180 W
STRIP = 200
MERGE = 10  # arc minutes per cell of the finished map
# The open ocean, then seas that join it through straits too narrow for the map.
SEAS = [(0, -150), (43, 34), (46.2, 36.8), (40.7, 28.2)]  # Pacific, Black Sea, Sea of Azov, Sea of Marmara


def fetch(url, name):
    path = os.path.join(KEEP, name)
    for wait in (5, 20, 60, None):  # NOAA's server drops a connection now and then
        if os.path.exists(path):
            break
        try:
            with urllib.request.urlopen(url, timeout=60) as reply:
                data = reply.read()
        except (OSError, http.client.HTTPException):
            if wait is None:
                raise
            time.sleep(wait)
            continue
        with open(path + ".part", "wb") as f:
            f.write(data)
        os.replace(path + ".part", path)
    with open(path, "rb") as f:
        return f.read()


def strip(first):
    data = fetch(ETOPO % (first, first + STRIP - 1), "etopo%05d.dods" % first)
    # Text up to "Data:", the number of values twice, then big-endian floats.
    start = data.index(b"\nData:\n") + 7
    count = STRIP * COLUMNS
    assert struct.unpack(">II", data[start : start + 8]) == (count, count)
    return np.frombuffer(data, ">f4", count, start + 8).reshape(STRIP, COLUMNS).astype(np.float32)


def land_mask():
    """Which arc minutes lie inside Natural Earth's coastlines. Tells polders and other low land from the sea."""
    shapes = json.loads(fetch(LAND, "land.geojson"))["features"]
    flips = np.zeros((ROWS, COLUMNS + 1), np.uint8)
    for shape in shapes:
        geometry = shape["geometry"]
        polygons = geometry["coordinates"] if geometry["type"] == "MultiPolygon" else [geometry["coordinates"]]
        for ring in (ring for polygon in polygons for ring in polygon):
            x, y = (np.array(ring)[:, :2] + (180, 90)).T * 60 - 0.5
            for x0, y0, x1, y1 in zip(x[:-1], y[:-1], x[1:], y[1:]):
                low, high = sorted((y0, y1))
                rows = np.arange(max(int(np.ceil(low)), 0), min(int(np.ceil(high)), ROWS))
                if rows.size:
                    crossing = np.ceil(x0 + (rows - y0) * (x1 - x0) / (y1 - y0)).astype(int)
                    flips[rows, np.clip(crossing, 0, COLUMNS)] ^= 1
    return np.bitwise_xor.accumulate(flips, axis=1)[:, :COLUMNS].astype(bool)


def connected(water):
    """The part of the water that can be reached from SEAS, moving north, south, east and west."""
    reached = np.zeros_like(water)
    for lat, lon in SEAS:
        spot = int((lat + 90) * 60), int((lon + 180) * 60)
        assert water[spot], (lat, lon)
        reached[spot] = True
    # Number the stretches of water in each row, joining the two ends of the row at the date line.
    stretch = np.cumsum(~water, axis=1, dtype=np.int32)
    stretch = np.where(stretch == stretch[:, -1:], 0, stretch)

    def spread(row, other):
        seeds = stretch[row][water[row] & (reached[row] | reached[other])]
        hit = np.zeros(COLUMNS + 1, bool)
        hit[seeds] = True
        reached[row] = hit[stretch[row]] & water[row]

    total = -1
    while total != (total := np.count_nonzero(reached)):
        for row in range(1, ROWS):
            spread(row, row - 1)
        for row in range(ROWS - 2, -1, -1):
            spread(row, row + 1)
    return reached


def main():
    os.makedirs(KEEP, exist_ok=True)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with ThreadPoolExecutor(3) as pool:
        height = np.concatenate(list(pool.map(strip, range(0, ROWS, STRIP))))
    ocean = connected((height < 0) & ~land_mask())

    # Each cell is whichever of sea and land fills more of it, with the average height of that part alone, so that a
    # cliff between the two stays a cliff.
    def merge(a):
        return a.reshape(ROWS // MERGE, MERGE, COLUMNS // MERGE, MERGE).sum(axis=(1, 3), dtype=np.float64)

    count = merge(ocean)
    wet = count * 2 > MERGE * MERGE
    sea, everything = merge(np.where(ocean, height, 0)), merge(height)
    mean = np.where(wet, sea / np.maximum(count, 1), (everything - sea) / np.maximum(MERGE * MERGE - count, 1))
    mean = np.where(wet, np.minimum(np.rint(mean), -1), np.rint(mean)).astype(int)

    with open(OUT, "wb") as f:
        f.write(struct.pack("<4sHH", b"RLF1", COLUMNS // MERGE, ROWS // MERGE))
        f.write((mean + 12000 + wet * 32768).astype("<u2").tobytes())  # see Relief.cpp
    area = np.cos(np.radians((np.arange(ROWS // MERGE) + 0.5) * MERGE / 60 - 90))[:, None]
    print("%d bytes, %.1f%% ocean, mean depth %.0f m, %.0f to %.0f m" % (
        os.path.getsize(OUT), 100 * (wet * area).sum() / (area.sum() * wet.shape[1]),
        -(mean * wet * area).sum() / (wet * area).sum(), mean.min(), mean.max()))


if __name__ == "__main__":
    main()
