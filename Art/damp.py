# /// script
# dependencies = ["h5py", "numpy"]
# ///
"""Make Source/ImpactCore/Private/Damp.inc, how damp the air near the ground is over the whole globe.

Run with: uv run Art/damp.py
Fetches less than 1 MB. The source is credited in Art/Source/CREDITS.md.
"""

import io
import os
import urllib.request

import h5py
import numpy as np

URL = "https://downloads.psl.noaa.gov/Datasets/ncep.reanalysis.derived/surface/rhum.sig995.mon.ltm.1991-2020.nc"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Source", "ImpactCore", "Private", "Damp.inc")
LETTERS = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXY"  # every second per cent from 0 to 100

request = urllib.request.Request(URL, headers={"User-Agent": "curl/8"})  # it turns Python away
with urllib.request.urlopen(request, timeout=60) as reply, h5py.File(io.BytesIO(reply.read())) as f:
    months = f["rhum"][:].astype(float)
    assert months.shape == (12, 73, 144) and f["lat"][0] == 90 and f["lon"][1] == 2.5
assert 0 <= months.min() and months.max() <= 100
year = months.mean(axis=0)
with open(OUT, "w") as f:
    f.write("// Made by Art/damp.py. Relative humidity near the ground on average over 1991 to 2020, a letter for every two per\n")
    f.write("// cent, from the north pole down and from Greenwich eastwards in steps of 2.5 degrees.\n")
    for row in year:
        f.write('"%s"\n' % "".join(LETTERS[round(v / 2)] for v in row))
print("world average %.1f%%" % np.average(year.mean(axis=1), weights=np.cos(np.radians(np.linspace(90, -90, 73)))))
