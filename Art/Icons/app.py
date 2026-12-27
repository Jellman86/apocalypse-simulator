# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy", "pillow", "scipy"]
# ///
"""The app's icon: the real Earth from space with an asteroid hitting it where the one that ended the dinosaurs did.

    uv run Art/Icons/app.py draw        # draw Art/Icons/app/{large,small}.png again (slow)
    uv run Art/Icons/app.py sizes       # cut them to every size Mac, Windows and iPad ask for

It is a drawing. The rings stand for the ones on the app's map and have no scale. `small.png` has fewer and thicker lines, for
sizes under 64 pixels. Any other 1024 x 1024 picture can take the place of the two.
"""
import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, zoom

HERE = Path(__file__).parent
ROOT = HERE.parent.parent
SIDE = 1024
EARTH_KM = 6371.0


def towards(latitude, longitude):
    a, o = math.radians(latitude), math.radians(longitude)
    return np.array([math.cos(a) * math.cos(o), math.cos(a) * math.sin(o), math.sin(a)])


def unit(v):
    return v / np.linalg.norm(v)


def draw(rings, trail, glow_km):
    n = SIDE * 2
    picture = np.asarray(Image.open(ROOT / "Art/Source/Earth.jpg").convert("RGB")).astype(np.float32) / 255
    picture = picture ** 2.2
    high, wide, _ = picture.shape

    hit = towards(21.4, -89.5)
    up = np.cross(hit, unit(np.cross(np.array([0, 0, 1.0]), hit)))
    tilt = math.radians(33)  # how far above the middle of the disc the strike is
    forward = hit * math.cos(tilt) - up * math.sin(tilt)
    top = up * math.cos(tilt) + hit * math.sin(tilt)
    right = unit(np.cross(top, forward))
    top = unit(np.cross(forward, right))
    cx, cy, radius = 0.5, 0.655, 0.60

    rows, columns = np.mgrid[0:n, 0:n].astype(np.float32)
    x = ((columns + 0.5) / n - cx) / radius
    y = -((rows + 0.5) / n - cy) / radius
    r2 = x * x + y * y
    globe = r2 < 1
    z = np.sqrt(np.clip(1 - r2, 0, 1))
    at = x[..., None] * right + y[..., None] * top + z[..., None] * forward

    column = (np.arctan2(at[..., 1], at[..., 0]) / (2 * math.pi) + 0.5) * wide - 0.5
    row = (0.5 - np.arcsin(np.clip(at[..., 2], -1, 1)) / math.pi) * high - 0.5
    c0, r0 = np.floor(column).astype(int), np.floor(row).astype(int)
    fc, fr = (column - c0)[..., None], (row - r0)[..., None]

    def pixel(r, c):
        return picture[np.clip(r, 0, high - 1), c % wide]

    ground = (pixel(r0, c0) * (1 - fc) + pixel(r0, c0 + 1) * fc) * (1 - fr) + (
        pixel(r0 + 1, c0) * (1 - fc) + pixel(r0 + 1, c0 + 1) * fc) * fr
    sun = unit(right * -0.62 + top * 0.42 + forward * 0.66)
    lit = at @ sun
    light = ground * np.clip(lit * 1.05 + 0.05, 0, 1)[..., None] * 1.5 + ground * 0.02

    far = np.arccos(np.clip(at @ hit, -1, 1)) * EARTH_KM

    def glow(km):
        return np.exp(-((far / km) ** 2))[..., None]

    light += np.array([1.0, 0.30, 0.06]) * glow(glow_km * 3.9) * (0.10 + ground * 2.2)
    light += np.array([1.0, 0.42, 0.10]) * glow(glow_km * 1.9) * 1.1
    light += np.array([1.0, 0.78, 0.42]) * glow(glow_km) * 3 + np.array([1.0, 0.97, 0.9]) * glow(glow_km * 0.57) * 9
    for km, width, strength in rings:
        light += np.array([1.0, 0.95, 0.86]) * (np.exp(-(((far - km) / width) ** 2)) * strength)[..., None]

    # The air, as a blue edge on the sunny side.
    edge = np.where(globe, np.exp(-z * 7.5), 0)[..., None] * np.clip(lit + 0.45, 0, 1)[..., None]
    light = light * (1 - 0.55 * edge) + np.array([0.28, 0.55, 1.0]) * edge * 0.85
    distance = np.sqrt(r2)
    air = np.exp(-(distance - 1) / 0.018) * (distance >= 1) * np.clip(x * -0.62 + y * 0.42 + 0.45, 0, 1)
    space = np.array([0.0006, 0.0006, 0.0008]) + np.array([0.22, 0.5, 1.0]) * (air * 0.9)[..., None]
    light = np.where(globe[..., None], light, space)

    # The way in, brightest at the strike.
    sx, sy = 0.03, -0.03
    dx, dy = cx - sx, cy - radius * math.sin(tilt) - sy
    length = math.hypot(dx, dy)
    dx, dy = dx / length, dy / length
    px, py = (columns + 0.5) / n - sx, (rows + 0.5) / n - sy
    along = (px * dx + py * dy) / length
    beside = np.abs(py * dx - px * dy)
    inside = along < 1
    along = np.clip(along, 0, 1)
    width = (0.005 + 0.026 * along) * trail
    light += np.array([1.0, 0.72, 0.38]) * (np.exp(-((beside / width) ** 2)) * along ** 1.7 * inside * 1.4)[..., None]
    light += np.array([1.0, 0.96, 0.88]) * (np.exp(-((beside / (width * 0.42)) ** 2)) * along ** 1.2 * inside * 1.6)[..., None]

    bright = np.clip(light - 1, 0, 7)[::8, ::8]
    for pixels, strength in ((18, 1.2), (60, 1.3), (150, 1.1)):
        halo = np.stack([gaussian_filter(bright[..., i], pixels / 8) for i in range(3)], -1)
        light += zoom(halo, (8, 8, 1), order=1) * strength * np.array([1, 0.62, 0.30])
    shown = np.clip(1 - np.exp(-light * 1.25), 0, 1) ** (1 / 2.2)
    return Image.fromarray((shown * 255).astype(np.uint8)).resize((SIDE, SIDE), Image.LANCZOS)


def tile(picture, side, share):
    """The picture with Apple's rounded corners, filling `share` of a clear square. Mac icons are 824 of 1024."""
    inner = round(side * share)
    mask = Image.new("L", (inner * 8, inner * 8), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, inner * 8 - 1, inner * 8 - 1), radius=round(inner * 8 * 0.225), fill=255)
    out = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    left = (side - inner) // 2
    out.paste(picture.resize((inner, inner), Image.LANCZOS), (left, left), mask.resize((inner, inner), Image.LANCZOS))
    return out


def sizes():
    large = Image.open(HERE / "app/large.png").convert("RGB")
    small = Image.open(HERE / "app/small.png").convert("RGB")

    def best(side):
        return small if side < 64 else large

    info = {"author": "xcode", "version": 1}

    def catalogue(platform, images):
        top = ROOT / "Build" / platform / "Resources/Assets.xcassets"
        icons = top / "AppIcon.appiconset"
        icons.mkdir(parents=True, exist_ok=True)
        (top / "Contents.json").write_text(json.dumps({"info": info}, indent=2) + "\n")
        (icons / "Contents.json").write_text(json.dumps({"images": images, "info": info}, indent=2) + "\n")
        return icons

    entries = [(points, scale) for points in (16, 32, 128, 256, 512) for scale in (1, 2)]

    def named(points, scale):
        return f"icon_{points}x{points}{'@2x' if scale == 2 else ''}.png"

    mac = catalogue("Mac", [{"filename": named(p, s), "idiom": "mac", "scale": f"{s}x", "size": f"{p}x{p}"} for p, s in entries])
    for points, scale in entries:
        side = points * scale
        tile(best(side), side, 824 / 1024).save(mac / named(points, scale))

    # iPad: one square picture without see-through parts. The system cuts the corners and makes the smaller ones.
    ipad = catalogue("IOS", [{"filename": "icon.png", "idiom": "universal", "platform": "ios", "size": "1024x1024"}])
    large.save(ipad / "icon.png")

    frames = [tile(best(side), side, 1) for side in (16, 24, 32, 48, 64, 128, 256)]
    windows = ROOT / "Build/Windows/Application.ico"
    windows.parent.mkdir(parents=True, exist_ok=True)
    frames[-1].save(windows, sizes=[f.size for f in frames], append_images=frames[:-1])

    tile(large, 256, 1).save(ROOT / "Docs/icon.png")


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what == "draw":
        (HERE / "app").mkdir(exist_ok=True)
        draw(((1050, 42, 1.3), (1750, 34, 0.75), (2600, 28, 0.42)), 1.0, 230).save(HERE / "app/large.png")
        draw(((1500, 150, 1.6), (2700, 130, 0.9)), 1.9, 330).save(HERE / "app/small.png")
    elif what == "sizes":
        sizes()
    else:
        sys.exit(__doc__)
