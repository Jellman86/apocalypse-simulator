# /// script
# dependencies = ["numpy", "pillow"]
# ///
"""Make Content/Data/Trees.bin, how much of the land is wooded, from the colour of the world map.

Run with: uv run Art/trees.py
Forests are dark and green from space, and deserts bright and brown. That is enough to decide whether to draw trees around somebody.
720 x 360 bytes from the north pole down and from 180 degrees west, 0 for none to 255 for trees everywhere.
"""

import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
Image.MAX_IMAGE_PIXELS = None
earth = Image.open(os.path.join(HERE, "Source", "Earth.jpg")).convert("RGB").resize((1440, 720), Image.BOX)
r, g, b = np.moveaxis(np.asarray(earth, float), 2, 0)
bright = (r + g + b) / 3
green = np.clip((g - np.maximum(r * 0.98, b)) / np.maximum(bright, 8) / 0.22, 0, 1)
dark = np.clip((105 - bright) / 60, 0, 1)
wooded = green * dark
wooded = wooded.reshape(360, 2, 720, 2).max(axis=(1, 3))
with open(os.path.join(HERE, "..", "Content", "Data", "Trees.bin"), "wb") as f:
    f.write((255 * wooded).round().astype(np.uint8).tobytes())
for name, latitude, longitude in (("Amazon", -5, -62), ("Sahara", 23, 10), ("England", 53, -1.5), ("Siberia", 60, 100), ("Kansas", 38.5, -98.5), ("Luzon", 15.15, 120.59), ("Congo", 0, 22), ("Berlin", 52.5, 13.4), ("Cairo", 30, 31.2), ("Black Forest", 48.3, 8.2), ("Tokyo", 35.7, 139.7), ("Greenland", 72, -40), ("Atlantic", 30, -40), ("Delhi", 28.6, 77.2), ("Sydney", -33.8, 151)):
    print(f"{name:14s}{wooded[int((90 - latitude) * 2), int((longitude + 180) * 2)]:.2f}", earth.getpixel((int((longitude + 180) * 4), int((90 - latitude) * 4))))
