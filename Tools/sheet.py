"""Tile Saved/Shots/*.png into one contact sheet. Needs PyMuPDF."""

import glob
import math
import os

import pymupdf

folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Saved", "Shots")
files = sorted(glob.glob(os.path.join(folder, "[0-9]*.png")))
page = pymupdf.open().new_page(width=2400, height=500 * math.ceil(len(files) / 3))
for i, name in enumerate(files):
    small = pymupdf.Pixmap(pymupdf.Pixmap(name), 800, 500, None)
    page.insert_image(pymupdf.Rect(i % 3 * 800, i // 3 * 500, i % 3 * 800 + 800, i // 3 * 500 + 500), pixmap=small)
page.get_pixmap().save(os.path.join(folder, "sheet.png"))
