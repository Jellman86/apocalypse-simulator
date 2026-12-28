# /// script
# requires-python = ">=3.10"
# dependencies = ["netCDF4", "numpy"]
# ///
"""Make the file that volcanoes need, for ImpactCore's Ash.h.

Content/Data/Weather.bin  the usual temperature of the air near the ground and the usual winds up to 31 km, for each month
                          and every 5 degrees, and how much the winds of single days differ from them

Run with: uv run Art/weather.py
It fetches 350 MB once, into Saved/Weather. The source is credited in Art/Source/CREDITS.md.
"""

import os
import struct
import urllib.request

import netCDF4
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = os.path.join(HERE, "..", "Saved", "Weather")
OUT = os.path.join(HERE, "..", "Content", "Data", "Weather.bin")
SITE = "https://downloads.psl.noaa.gov/Datasets/"
FILES = {
    "air.nc": "ncep.reanalysis.derived/surface/air.sig995.mon.ltm.1991-2020.nc",
    "uwnd.nc": "ncep.reanalysis.derived/pressure/uwnd.mon.ltm.1991-2020.nc",
    "vwnd.nc": "ncep.reanalysis.derived/pressure/vwnd.mon.ltm.1991-2020.nc",
    "uwnd.2005.nc": "ncep.reanalysis.dailyavgs/pressure/uwnd.2005.nc",  # any year would do
    "vwnd.2005.nc": "ncep.reanalysis.dailyavgs/pressure/vwnd.2005.nc",
}
WIND = 0.75  # m/s for each step of a byte


def fetch(name):
    path = os.path.join(KEEP, name)
    if not os.path.exists(path):
        os.makedirs(KEEP, exist_ok=True)
        request = urllib.request.Request(SITE + FILES[name], headers={"User-Agent": "curl/8"})  # it turns Python away
        with urllib.request.urlopen(request, timeout=60) as reply, open(path + ".part", "wb") as f:
            while piece := reply.read(1 << 20):
                f.write(piece)
        os.rename(path + ".part", path)
    return netCDF4.Dataset(path)


def cells(a):
    """From points every 2.5 degrees, north pole and Greenwich first, to the middles of 5-degree cells, south pole and 180 west first."""
    a = a[..., ::-1, :]
    a = np.roll(a, 72, axis=-1)
    near = np.concatenate([a, a[..., :1]], axis=-1)
    return near[..., 1::2, 1::2].astype(float)


def main():
    u, v = fetch("uwnd.nc"), fetch("vwnd.nc")
    levels = np.asarray(u["level"][:], float)
    assert levels[0] == 1000 and levels[-1] == 10 and len(levels) == 17 and u["lat"][0] == 90 and u["lon"][1] == 2.5
    east, north = cells(np.asarray(u["uwnd"][:])), cells(np.asarray(v["vwnd"][:]))
    heat = fetch("air.nc")
    warm = np.asarray(heat["air"][:], float)
    warm = cells(warm) - (273.15 if warm.mean() > 100 else 0)
    assert east.shape == (12, 17, 36, 72) and warm.shape == (12, 36, 72)

    # How far the winds of single days are from the average of their month, along each belt of latitude, and how long that lasts.
    spread, last = [], []
    for name, what in (("uwnd.2005.nc", "uwnd"), ("vwnd.2005.nc", "vwnd")):
        data = fetch(name)[what]
        ends = np.cumsum([0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31])
        by_month, kept = np.zeros((12, 17, 36)), np.zeros((12, 17, 36))
        for m in range(12):
            days = cells(np.asarray(data[ends[m] : ends[m + 1], :, :, :], float))
            days -= days.mean(0)
            by_month[m] = (days**2).mean((0, 3))
            kept[m] = (days[1:] * days[:-1]).mean((0, 3))
        spread.append(np.sqrt(by_month))
        last.append(kept.sum() / by_month.sum())
    after_a_day = float(np.mean(last))
    hours = -24 / np.log(after_a_day)

    area = np.cos(np.radians(np.arange(-87.5, 90, 5)))
    print("near the ground: %.1f C on average" % np.average(warm.mean((0, 2)), weights=area))
    print("a day later %.2f of a difference from the average is left, so it lasts %.0f hours" % (after_a_day, hours))
    for k in (2, 5, 9, 12, 16):
        rows = [int((lat + 87.5) // 5) for lat in (0, 45)]
        print("%4d hPa: " % levels[k] + ", ".join("%s: %.0f m/s eastwards on average, days differ by %.0f east and %.0f north" % (n, east[:, k, r].mean(), spread[0][:, k, r].mean(), spread[1][:, k, r].mean()) for n, r in zip(("equator", "45 N"), rows)))
    assert max(abs(east).max(), abs(north).max()) < 127 * WIND
    pack = lambda a, step: np.clip(np.round(a / step), -127, 127).astype(np.int8).tobytes()
    with open(OUT, "wb") as f:
        f.write(b"WE01" + struct.pack("<4Hf", 12, 17, 36, 72, hours) + levels.astype("<f4").tobytes())
        f.write(np.round(warm * 100).astype("<i2").tobytes())
        f.write(pack(east, WIND) + pack(north, WIND) + pack(spread[0], WIND / 3) + pack(spread[1], WIND / 3))
    print(os.path.getsize(OUT), "bytes")


main()
