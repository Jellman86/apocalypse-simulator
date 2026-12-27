# /// script
# dependencies = ["resvg-py", "pillow"]
# ///
"""Draws the small icons for the documentation and puts them on one sheet to look at.

Run with: uv run Art/Icons/make.py [sheet.png]

Each icon is a few strokes on a 24 by 24 grid, 1.6 wide, like the lines of the interface. They are
written as SVG in the colour of the text around them, one version for light pages and one for dark ones, because GitHub
does not pass the colour of its text on to pictures.
"""

import io
import pathlib
import sys

FOLDER = pathlib.Path(__file__).resolve().parent
RED, YELLOW = "#d6402f", "#d9a400"

# "S" stands for a stroke in the colour of the text, "F" for a filled shape in it.
ICONS = {
    # A rock coming in, with its trail.
    "asteroid": '<path S d="M3.5 13.2 6 10.3l3.8-.5 2.9 2.4.6 3.7-2.3 3.3-4 .9-3-2.4z"/><path S d="M7.2 14.3h.1M9.7 16.8h.1"/><path S d="M12.6 9.4 20.5 3.5M15.4 12.2l5.1-3.6M9.8 7.2l3.7-3.3"/>',
    # The mushroom cloud, with the ring of air that it pulls up around its stem.
    "nuclear": '<path S d="M9.8 11.6c-1.4 1-3.1.9-4.2 0-2 .2-3.3-1-3.3-2.7 0-1.5 1-2.5 2.2-2.8C5.2 4 8.3 2.8 12 2.8s6.8 1.2 7.5 3.3c1.2.3 2.2 1.3 2.2 2.8 0 1.7-1.3 2.9-3.3 2.7-1.1.9-2.8 1-4.2 0z"/><path S d="M10.2 12c.1 3.4-.4 6-2.7 8.6M13.8 12c-.1 3.4.4 6 2.7 8.6M4 20.6h16M7 15.4c1.2 1 3 1.4 5 1.4s3.8-.4 5-1.4"/>',
    # Several warheads coming down.
    "war": '<path S d="M5 3.5v6.2M12 3.5v9.8M19 3.5v6.2"/><path F d="M5 14.5 3.2 9.7h3.6zM12 18.1l-1.8-4.8h3.6zM19 14.5l-1.8-4.8h3.6z"/><path S d="M3 20.5h18"/>',
    # A front running outwards from a point.
    "blast": '<circle F cx="4.6" cy="12" r="1.9"/><path S d="M9.2 7.2a6.7 6.7 0 0 1 0 9.6M13 4.6a11 11 0 0 1 0 14.8M17 2.6a15.4 15.4 0 0 1 0 18.8"/>',
    "wind": '<path S d="M3 9h11.2a2.7 2.7 0 1 0-2.6-3.4M3 13h15.4a2.9 2.9 0 1 1-2.8 3.7M3 17h7.6a2.1 2.1 0 1 1-2 2.6"/>',
    "heat": '<circle S cx="12" cy="12" r="4"/><path S d="M12 2.8v2.6M12 18.6v2.6M2.8 12h2.6M18.6 12h2.6M5.5 5.5l1.8 1.8M16.7 16.7l1.8 1.8M18.5 5.5l-1.8 1.8M7.3 16.7l-1.8 1.8"/>',
    "temperature": '<path S d="M9.4 13.6V5.4a2.6 2.6 0 0 1 5.2 0v8.2a4.4 4.4 0 1 1-5.2 0z"/><path S d="M12 9v7"/><circle F cx="12" cy="17" r="1.7"/>',
    "radiation": '<circle F cx="12" cy="12" r="1.8"/><path F d="M10 8.5 6.7 2.9a10.5 10.5 0 0 1 10.6 0L14 8.5a4 4 0 0 0-4 0zM8 12H1.5a10.5 10.5 0 0 0 5.3 9.1L10 15.5A4 4 0 0 1 8 12zM16 12a4 4 0 0 1-2 3.5l3.2 5.6a10.5 10.5 0 0 0 5.3-9.1z"/>',
    # Grains sinking from a cloud that the wind carries off.
    "fallout": '<path S d="M7 10.5a3.3 3.3 0 0 1 .3-6.5 4.6 4.6 0 0 1 8.7 1 2.8 2.8 0 0 1 .8 5.5z"/><path S stroke-dasharray=".1 3.6" d="M8 14.2l-1.6 6.6M12.4 14.2l-1.6 6.6M16.8 14.2l-1.6 6.6"/>',
    "shaking": '<path S d="M2 12h4l2-6 3 13 3.2-15 2.6 11 1.6-3H22"/>',
    "tsunami": '<path S d="M2.5 17.5C6 17.5 6.8 5 14.8 5c3.4 0 5.4 2.2 5.4 4.6 0 1.9-1.4 3.1-2.9 3.1-1.3 0-2.2-.8-2.2-1.9"/><path S d="M2.5 20.8c2 0 2-1.3 4-1.3s2 1.3 4 1.3 2-1.3 4-1.3 2 1.3 4 1.3 1.6-.8 3-1.2"/>',
    # A crater with what it threw out.
    "crater": '<path S d="M2 13.5h4.2c.8 0 1.2 4.5 5.8 4.5s5-4.5 5.8-4.5H22"/><path S d="M8 9.8 6.4 6.6M12 9V4.8M16 9.8l1.6-3.2"/>',
    "people": '<circle S cx="8.4" cy="7.4" r="3"/><path S d="M2.8 19.5v-1.7a5.6 5.6 0 0 1 11.2 0v1.7"/><path S d="M15.4 4.7a3 3 0 0 1 0 5.4M17.2 13a5.6 5.6 0 0 1 4 5.1v1.4"/>',
    # Yellow belongs to the reader's own place, as in the app.
    "place": f'<path fill="none" stroke="{YELLOW}" stroke-width="1.6" d="M12 21c4.2-4.7 6.3-8.2 6.3-11.2a6.3 6.3 0 0 0-12.6 0C5.7 12.8 7.8 16.3 12 21z"/><circle cx="12" cy="9.8" r="2.2" fill="{YELLOW}"/>',
    "map": '<path S d="M3 5.8 9 3.5l6 2.3 6-2.3v14.7l-6 2.3-6-2.3-6 2.3zM9 3.5v14.7M15 5.8v14.7"/>',
    "time": '<circle S cx="12" cy="12" r="8.8"/><path S d="M12 6.8V12l3.6 2.2"/>',
    "numbers": '<path S d="M3.5 3.5v17h17"/><path S d="M7.5 16.5v-4M12 16.5v-9M16.5 16.5v-6"/>',
    "evidence": '<circle S cx="10.5" cy="10.5" r="6.8"/><path S d="m15.5 15.5 5.3 5.3M7.7 10.7l2 2 3.7-4.2"/>',
    "language": '<circle S cx="12" cy="12" r="8.8"/><path S d="M3.2 12h17.6M12 3.2c5 5.2 5 12.4 0 17.6M12 3.2c-5 5.2-5 12.4 0 17.6"/>',
    "download": '<path S d="M12 3.5v11.5M7.2 10.4l4.8 4.8 4.8-4.8M4 20.5h16"/>',
}


def svg(name, colour):
    body = ICONS[name].replace(" S ", f' fill="none" stroke="{colour}" stroke-width="1.6" stroke-linejoin="round" stroke-linecap="round" ').replace(" F ", f' fill="{colour}" ')
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">{body}</svg>\n'


if __name__ == "__main__":
    for name in ICONS:
        for kind, colour in (("light", "#1f1f1d"), ("dark", "#f4f4f2")):
            (FOLDER / kind).mkdir(exist_ok=True)
            (FOLDER / kind / f"{name}.svg").write_text(svg(name, colour), encoding="utf-8")
    if len(sys.argv) > 1:
        import resvg_py
        from PIL import Image

        size, across = 160, 7
        rows = -(-len(ICONS) // across)
        sheet = Image.new("RGB", (across * size, 2 * rows * size), "#ffffff")
        sheet.paste("#161615", (0, rows * size, across * size, 2 * rows * size))
        for half, colour in enumerate(("#1f1f1d", "#f4f4f2")):
            for i, name in enumerate(ICONS):
                for side, at in ((96, 16), (24, 124)):
                    png = resvg_py.svg_to_bytes(svg_string=svg(name, colour), width=side, height=side)
                    picture = Image.open(io.BytesIO(bytes(png))).convert("RGBA")
                    sheet.paste(picture, (i % across * size + at, (half * rows + i // across) * size + 20), picture)
        sheet.save(sys.argv[1])
