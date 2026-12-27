# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "pillow", "pypdfium2"]
# ///
"""Make the file that exploding stars need, for ImpactCore's Star.h.

Content/Data/Ozone.bin  how much of the ozone layer a gamma-ray burst destroys, by where and when it strikes, by latitude, and
                        month by month for four years

Run with: uv run Art/star.py
It reads the colours of Fig. 6 in Thomas et al. (2005), "Gamma-Ray Bursts and the Earth: Exploration of Atmospheric,
Biological, Climatic, and Biogeochemical Effects", https://arxiv.org/abs/astro-ph/0505472. The figure has bands of about 6.6
percentage points, so single values are good to about 3. Their Tables 1 and 2 are the check, and are printed beside ours.
"""

import io
import os
import struct
import urllib.request

import numpy as np
import pypdfium2
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = os.path.join(HERE, "..", "Saved", "Star")
OUT = os.path.join(HERE, "..", "Content", "Data", "Ozone.bin")
PAPER = "https://arxiv.org/pdf/astro-ph/0505472"

# Where the frames of the 20 plots are in the picture, and the ends of its key.
LEFT, WIDE = (77, 197, 317, 437), 108
ROWS = ((31, 132), (139, 239), (247, 347), (356, 455), (464, 564))
KEY, KEY_TOP, KEY_BOTTOM = slice(586, 591), 60, 541
MOST, LEAST = 62.41, -74.13
BAND = 6.6  # every colour stands for the lower end of a band this wide

LATITUDES = np.arange(-85, 86, 10)
MONTHS = 48
BURSTS = (90, 45, 0, -45, -90)  # rows of the figure: latitude under the burst
# Tables 1 and 2: the greatest loss, over the whole world and in one place. Columns are March, June, September, December.
WORLD = ((26, 29, 32, 31), (30, 32, 33, 31), (36, 37, 38, 36), (32, 31, 31, 31), (31, 30, 26, 36))
PLACE = ((60, 66, 74, 70), (56, 63, 72, 66), (55, 55, 60, 55), (67, 63, 55, 66), (71, 66, 59, 62))


def figure():
    path = os.path.join(KEEP, "thomas2005.pdf")
    if not os.path.exists(path):
        os.makedirs(KEEP, exist_ok=True)
        with urllib.request.urlopen(PAPER, timeout=60) as reply, open(path, "wb") as f:
            f.write(reply.read())
    page = pypdfium2.PdfDocument(path)[41]
    picture = next(o for o in page.get_objects() if o.type == 3).get_bitmap().to_pil().convert("RGB")
    assert picture.size == (601, 601), "another version of the paper"
    return np.asarray(picture).astype(float)


def main():
    a = figure()
    y = np.arange(KEY_TOP + 2, KEY_BOTTOM - 1)
    change = MOST + (y - KEY_TOP) / (KEY_BOTTOM - KEY_TOP) * (LEAST - MOST)
    key = a[y, KEY].mean(1)
    loss = np.zeros((len(BURSTS), 4, len(LATITUDES), MONTHS))
    for b, (top, bottom) in enumerate(ROWS):
        for season, left in enumerate(LEFT):
            for i, latitude in enumerate(LATITUDES):
                row = int(np.clip(round(top + (90 - latitude) / 180 * (bottom - top)), top + 5, bottom - 5))
                for month in range(MONTHS):
                    column = int(np.clip(round(left + (month + 0.5) / MONTHS * WIDE), left + 3, left + WIDE - 3))
                    seen = np.median(a[row - 1 : row + 2, column - 1 : column + 2].reshape(-1, 3), 0)
                    loss[b, season, i, month] = -change[((key - seen) ** 2).sum(1).argmin()] - BAND / 2
    # Two passes that take the steps out of the bands. A month or two of more ozone at the poles goes with them.
    for _ in range(2):
        for axis in (2, 3):
            ends = np.concatenate([np.take(loss, [0], axis), loss, np.take(loss, [-1], axis)], axis)
            n = loss.shape[axis]
            loss = 0.25 * np.take(ends, range(n), axis) + 0.5 * np.take(ends, range(1, n + 1), axis) + 0.25 * np.take(ends, range(2, n + 2), axis)
    loss = np.clip(loss, 0, 100)
    area = np.cos(np.radians(LATITUDES))
    world = (loss * (area / area.sum())[None, None, :, None]).sum(2)
    print("greatest loss, %: whole world (theirs), one place (theirs)")
    for b, latitude in enumerate(BURSTS):
        print(f"{latitude:4d}  " + "  ".join(f"{world[b, s].max():.0f} ({WORLD[b][s]}), {loss[b, s].max():.0f} ({PLACE[b][s]})" for s in range(4)))
    off = np.array([[world[b, s].max() - WORLD[b][s], loss[b, s].max() - PLACE[b][s]] for b in range(5) for s in range(4)])
    print(f"off by {off[:, 0].mean():+.1f} and {off[:, 1].mean():+.1f} on average, scatter {off[:, 0].std():.1f} and {off[:, 1].std():.1f}")
    with open(OUT, "wb") as f:
        f.write(b"OZ01" + struct.pack("<4H", *loss.shape) + np.round(loss * 2).astype(np.uint8).tobytes())
    print(os.path.getsize(OUT), "bytes")


main()
