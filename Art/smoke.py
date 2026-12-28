# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "pymupdf"]
# ///
"""Make the file for the years after a nuclear war, for ImpactCore's Smoke.h.

Content/Data/Smoke.bin  how much colder and darker it gets on farmland and at sea, month by month for 15 years, for six
                        amounts of soot high in the air

Run with: uv run Art/smoke.py
It reads the lines of Fig. 1 a to d in Xia et al. (2022), "Global food insecurity and famine from reduced crop, marine
fishery and livestock production due to climate disruption from nuclear war soot injection", Nature Food 3, 586,
https://doi.org/10.1038/s43016-022-00573-0, licence CC BY 4.0. The figure is made of lines and not of dots, so the values are
as good as the drawing. The numbers in the paper's text are the check, and are printed beside ours.
"""

import os
import struct
import urllib.request

import numpy as np
import pymupdf

HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = os.path.join(HERE, "..", "Saved", "Smoke")
OUT = os.path.join(HERE, "..", "Content", "Data", "Smoke.bin")
PAPER = "https://publications.pik-potsdam.de/pubman/item/item_27336_3/component/file_27359/27336oa.pdf"

SOOT = (5, 16, 27, 37, 47, 150)  # millions of tonnes, in the order they are drawn
MONTHS = 180  # from January of the year of the war, which breaks out on 15 May
# For each plot: the values of its lowest and highest mark on the left, where those marks are, and the usual value of the
# quantity by the other scale on the right, as (change, per cent).
PLOTS = (
    ("temperature on farmland", -16, 2, 102.3, (70, 190)),
    ("temperature of the sea", -16, 2, 339.6, (70, 190)),
    ("sunlight on farmland", -150, 0, 101.3, (230, 335)),
    ("sunlight at sea", -150, 0, 335.7, (230, 335)),
)
USUAL = (187.5, 174.0)  # W/m2 of sunlight on farmland and at sea: 150 is 80% and 86% on the right-hand scales


def main():
    path = os.path.join(KEEP, "xia2022.pdf")
    if not os.path.exists(path):
        os.makedirs(KEEP, exist_ok=True)
        with urllib.request.urlopen(PAPER, timeout=60) as reply, open(path, "wb") as f:
            f.write(reply.read())
    drawings = pymupdf.open(path)[2].get_drawings()
    lines = [d["items"] for d in drawings if len(d["items"]) == MONTHS - 1]
    marks = [i[1] for d in drawings for i in d["items"] if i[0] == "l" and abs(i[1].y - i[2].y) < 0.1 and 1 < abs(i[1].x - i[2].x) < 8]
    assert len(lines) == 36, "another version of the paper"

    out = np.zeros((len(PLOTS), len(SOOT), MONTHS), np.float32)
    for p, (_, low, high, x, (top, bottom)) in enumerate(PLOTS):
        ys = [m.y for m in marks if abs(m.x - x) < 0.2 and top < m.y < bottom]
        for s in range(len(SOOT)):
            line = lines[p * 6 + s]
            y = np.array([line[0][1].y] + [i[2].y for i in line])
            out[p, s] = low + (max(ys) - y) / (max(ys) - min(ys)) * (high - low)
    out[:, :, :4] = 0  # before the war there is only weather
    with open(OUT, "wb") as f:
        f.write(struct.pack("<4sii", b"SMK1", len(SOOT), MONTHS) + np.array(SOOT, "<f4").tobytes() + np.array(USUAL, "<f4").tobytes() + out.astype("<f4").tobytes())

    year = np.apply_along_axis(lambda v: np.convolve(v, np.ones(12) / 12, "valid").min(), 2, out)
    for p, plot in enumerate(PLOTS):
        print(f"{plot[0]:25s} coldest or darkest month", np.round(out[p].min(1), 2), "year", np.round(year[p], 2))
    print("the paper's text: farmland 1.5 to 14.8 degrees colder")
    print(f"wrote {OUT}: {os.path.getsize(OUT)} bytes")


main()
