# /// script
# dependencies = ["resvg-py", "pillow"]
# ///
"""Draw the thinker of the loading screen, a Tyrannosaurus at the limit of its understanding, in layers that move by themselves.

Run with: uv run Art/Thinker/draw.py
It writes Content/Interface/Thinker_*.png, each cut to what is on it, and Thinker.tsv, which says where they go: name, left, top, width
and height on a sheet of 1600 by 1000. Source/Impactor/ImpactThinker.cpp moves them. With a file name behind it, it only draws all of
them together into that file.
"""

import io
import pathlib
import sys

import resvg_py
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
WIDE, HIGH = 1600, 1000

SKIN, SHADE, DEEP, LIGHT = "#6f8461", "#53684b", "#3a4a37", "#93a67f"
BELLY, BELLY_SHADE = "#b9b18c", "#968e6c"
HAIR, HAIR_SHADE, HAIR_DEEP, HAIR_LIGHT = "#d9b36a", "#b98f49", "#8d6a33", "#f0d596"
OUTLINE = "#20261f"

HEAD = "M 520 470 C 500 360 560 262 680 238 C 740 226 800 232 850 262 C 900 290 950 300 1010 306 C 1090 314 1150 340 1176 392 C 1196 432 1188 480 1160 500 C 1120 520 1040 508 960 520 C 880 532 820 560 770 600 C 700 640 560 640 520 470 Z"
JAW = "M 700 560 C 780 540 860 545 940 532 C 1020 520 1090 520 1130 512 C 1150 540 1140 580 1100 596 C 1020 622 930 640 850 660 C 780 678 700 680 660 640 Z"
NECK = "M 545 420 C 470 560 420 700 330 1000 L 930 1000 C 930 900 880 800 800 740 C 760 700 740 670 745 620 C 690 560 600 480 545 420 Z"
CHEST = "M 745 640 C 750 690 790 720 822 760 C 880 830 925 900 925 1000 L 760 1000 C 770 880 720 760 690 640 Z"

DEFS = f"""
<linearGradient id="skin" x1="0" y1="0" x2="0.25" y2="1">
  <stop offset="0" stop-color="{LIGHT}"/><stop offset="0.35" stop-color="{SKIN}"/><stop offset="1" stop-color="{SHADE}"/>
</linearGradient>
<linearGradient id="neck" x1="0" y1="0" x2="1" y2="0.3">
  <stop offset="0" stop-color="{DEEP}"/><stop offset="0.5" stop-color="{SHADE}"/><stop offset="1" stop-color="{SKIN}"/>
</linearGradient>
<linearGradient id="hair" x1="0" y1="0" x2="0.2" y2="1">
  <stop offset="0" stop-color="{HAIR_LIGHT}"/><stop offset="0.4" stop-color="{HAIR}"/><stop offset="1" stop-color="{HAIR_SHADE}"/>
</linearGradient>
<linearGradient id="belly" x1="0" y1="0" x2="1" y2="1">
  <stop offset="0" stop-color="{BELLY}"/><stop offset="1" stop-color="{BELLY_SHADE}"/>
</linearGradient>
<radialGradient id="iris"><stop offset="0" stop-color="#e8b23c"/><stop offset="0.6" stop-color="#b87a1f"/><stop offset="1" stop-color="#5f3a0e"/></radialGradient>
<radialGradient id="ball" cx="0.42" cy="0.35"><stop offset="0" stop-color="#fffdf4"/><stop offset="0.75" stop-color="#e9e3cf"/><stop offset="1" stop-color="#b9b199"/></radialGradient>
<clipPath id="chest"><path d="{CHEST}"/></clipPath>
<filter id="blur" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="26"/></filter>
"""

def teeth(start, end, count, long, down=True):
    (x0, y0), (x1, y1) = start, end
    out = ""
    for i in range(count):
        a, b = i / count, (i + 0.86) / count
        ax, ay, bx, by = x0 + a * (x1 - x0), y0 + a * (y1 - y0), x0 + b * (x1 - x0), y0 + b * (y1 - y0)
        size = long * (0.72 + 0.45 * ((i * 7) % 5) / 5)
        tip = size if down else -size
        out += f'<path d="M {ax:.0f} {ay:.0f} Q {(ax + bx) / 2 + 2:.0f} {(ay + by) / 2 + tip * 0.9:.0f} {(ax + bx) / 2 + 4:.0f} {(ay + by) / 2 + tip:.0f} Q {bx + 1:.0f} {(ay + by) / 2 + tip * 0.4:.0f} {bx:.0f} {by:.0f} Z" fill="#f3eeda" stroke="{OUTLINE}" stroke-width="3" stroke-linejoin="round"/>'
    return out


def spots():
    out = ""
    for x, y, r, s in ((600, 330, 17, 1.4), (640, 292, 12, 1.3), (572, 392, 13, 1.2), (900, 318, 10, 1.7), (948, 332, 8, 1.6), (990, 330, 6, 1.6), (612, 452, 12, 1.2), (566, 452, 8, 1.2), (860, 296, 9, 1.8)):
        out += f'<ellipse cx="{x}" cy="{y}" rx="{r * s:.0f}" ry="{r}" fill="{DEEP}" opacity="0.32" transform="rotate(12 {x} {y})"/>'
    return out


LAYERS = {
    # A sitting room in the evening, out of focus.
    "Room": f"""
      <rect width="1600" height="1000" fill="#2a211a"/>
      <g filter="url(#blur)">
        <rect x="-60" y="-60" width="1720" height="720" fill="#4a3727"/>
        <rect x="-60" y="640" width="1720" height="420" fill="#271d16"/>
        <rect x="120" y="110" width="250" height="330" fill="#6d5136"/><rect x="150" y="140" width="190" height="270" fill="#2f3f45"/>
        <circle cx="1330" cy="330" r="230" fill="#a87434" opacity="0.55"/>
        <path d="M 1230 330 L 1430 330 L 1390 170 L 1270 170 Z" fill="#ffdf9d"/><rect x="1318" y="330" width="24" height="330" fill="#3a2a1b"/>
        <rect x="980" y="600" width="700" height="60" fill="#5b412a"/>
        <rect x="1040" y="430" width="60" height="180" fill="#7a3d2c"/><rect x="1104" y="450" width="46" height="160" fill="#38524a"/><rect x="1156" y="420" width="54" height="190" fill="#86683c"/>
      </g>""",
    # The hair that falls behind the neck.
    "Back": f"""
      <path d="M 640 190 C 500 160 390 240 372 380 C 356 500 330 590 290 690 C 270 742 300 790 350 800 C 330 760 352 742 372 730 C 380 790 420 826 480 822 C 450 780 470 750 492 736 C 520 780 566 800 612 780 C 590 700 600 600 610 500 Z" fill="url(#hair)" stroke="{OUTLINE}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M 470 300 C 430 420 420 540 372 700 M 540 280 C 490 420 500 580 480 740 M 420 330 C 394 440 380 560 330 690 M 590 330 C 560 470 570 640 580 760" fill="none" stroke="{HAIR_DEEP}" stroke-width="7" stroke-linecap="round" opacity="0.55"/>
      <path d="M 505 262 C 455 390 452 520 425 660 M 440 280 C 400 380 392 470 360 580" fill="none" stroke="{HAIR_LIGHT}" stroke-width="6" stroke-linecap="round" opacity="0.7"/>""",
    "Body": f"""
      <path d="{NECK}" fill="url(#neck)" stroke="{OUTLINE}" stroke-width="8" stroke-linejoin="round"/>
      <path d="{CHEST}" fill="url(#belly)"/>
      <path d="M 728 690 C 760 706 800 716 818 740 M 742 750 C 790 760 840 780 862 804 M 754 820 C 800 826 870 850 898 876 M 760 892 C 820 896 890 916 920 936" fill="none" stroke="#6f684c" stroke-width="5" stroke-linecap="round" opacity="0.7" clip-path="url(#chest)"/>
      <path d="M 560 470 C 610 560 700 640 745 650 C 720 700 690 720 660 700 C 600 640 560 560 540 480 Z" fill="{DEEP}" opacity="0.45"/>
      <path d="{NECK}" fill="none" stroke="{OUTLINE}" stroke-width="8" stroke-linejoin="round"/>""",
    "Jaw": f"""
      <path d="{JAW}" fill="url(#belly)" stroke="{OUTLINE}" stroke-width="8" stroke-linejoin="round"/>
      <path d="M 700 566 C 800 548 900 548 1000 534 C 1060 526 1100 524 1128 518 C 1130 534 1118 546 1096 552 C 1000 570 860 580 720 610 Z" fill="#5d2a28"/>
      {teeth((800, 574), (1104, 540), 13, 20, False)}
      <path d="M 690 660 C 780 672 880 640 960 622 C 1030 606 1090 600 1120 580" fill="none" stroke="#6f684c" stroke-width="6" stroke-linecap="round" opacity="0.6"/>""",
    "Head": f"""
      {teeth((790, 556), (1150, 496), 15, 27)}
      <path d="{HEAD}" fill="url(#skin)" stroke="{OUTLINE}" stroke-width="8" stroke-linejoin="round"/>
      <path d="M 522 470 C 540 560 620 616 700 606 C 770 590 840 530 960 516 C 1040 506 1120 516 1160 498 C 1130 486 1060 484 980 486 C 880 490 800 520 740 552 C 660 590 560 560 522 470 Z" fill="{DEEP}" opacity="0.42"/>
      {spots()}
      <path d="M 1086 352 C 1100 340 1126 346 1130 362 C 1116 372 1096 370 1086 352 Z" fill="{OUTLINE}"/>
      <path d="M 1072 338 C 1096 322 1130 328 1144 350" fill="none" stroke="{DEEP}" stroke-width="6" stroke-linecap="round"/>
      <path d="M 700 262 C 770 250 830 262 868 286" fill="none" stroke="{LIGHT}" stroke-width="10" stroke-linecap="round" opacity="0.7"/>
      <path d="M 900 420 C 960 430 1040 420 1100 424 M 880 456 C 940 462 1000 452 1040 456" fill="none" stroke="{DEEP}" stroke-width="5" stroke-linecap="round" opacity="0.45"/>
      <path d="M 676 498 C 690 520 720 528 748 520" fill="none" stroke="{DEEP}" stroke-width="6" stroke-linecap="round" opacity="0.6"/>
      <ellipse cx="742" cy="388" rx="92" ry="80" fill="{DEEP}" opacity="0.55"/>""",
    "Ball": f"""<ellipse cx="744" cy="386" rx="72" ry="64" fill="url(#ball)" stroke="{OUTLINE}" stroke-width="7"/>""",
    "Pupil": f"""
      <circle cx="744" cy="386" r="33" fill="url(#iris)" stroke="#3d2508" stroke-width="4"/>
      <ellipse cx="744" cy="386" rx="13" ry="18" fill="#120c04"/><circle cx="733" cy="374" r="8" fill="#ffffff"/><circle cx="755" cy="398" r="4" fill="#ffffff" opacity="0.7"/>""",
    # Drawn above the eye, and lowered over it. Only its edge has an outline, so the rest is lost against the head.
    "Lid": f"""
      <path d="M 655 330 C 664 292 700 262 744 260 C 792 260 826 290 834 326 C 806 306 700 306 655 330 Z" fill="{SKIN}"/>
      <path d="M 655 330 C 700 306 806 306 834 326" fill="none" stroke="{OUTLINE}" stroke-width="8" stroke-linecap="round"/>
      <path d="M 672 306 C 710 286 790 286 820 304" fill="none" stroke="{DEEP}" stroke-width="5" stroke-linecap="round" opacity="0.5"/>""",
    # The eye closed, for a moment.
    "Shut": f"""
      <path d="M 655 330 C 664 292 700 262 744 260 C 792 260 826 290 834 326 C 838 410 800 460 744 460 C 690 460 650 410 655 330 Z" fill="{SKIN}"/>
      <path d="M 672 404 C 700 446 790 446 818 402" fill="none" stroke="{OUTLINE}" stroke-width="8" stroke-linecap="round"/>
      <path d="M 676 350 C 706 372 786 372 814 348" fill="none" stroke="{DEEP}" stroke-width="5" stroke-linecap="round" opacity="0.4"/>""",
    "Bag": f"""<path d="M 674 424 C 700 470 790 470 816 422 C 812 480 690 486 674 424 Z" fill="{SHADE}" stroke="{OUTLINE}" stroke-width="6" stroke-linejoin="round"/>""",
    "Brow": f"""<path d="M 642 306 C 680 250 790 238 860 290 C 866 300 858 308 848 304 C 790 272 706 276 662 318 C 648 326 636 318 642 306 Z" fill="{HAIR_SHADE}" stroke="{OUTLINE}" stroke-width="6" stroke-linejoin="round"/>""",
    # The fringe, in front of the forehead.
    "Fringe": f"""
      <path d="M 640 176 C 740 150 830 190 846 262 C 812 236 786 232 770 236 C 780 250 782 262 778 278 C 740 244 700 240 672 256 C 610 290 580 360 580 440 C 584 520 612 600 596 690 C 588 740 560 770 520 776 C 540 740 536 716 526 700 C 500 640 470 560 474 450 C 478 320 530 200 640 176 Z" fill="url(#hair)" stroke="{OUTLINE}" stroke-width="7" stroke-linejoin="round"/>
      <path d="M 640 206 C 560 250 520 350 524 460 C 528 560 556 620 556 720 M 700 206 C 610 232 556 330 552 440 M 742 204 C 790 206 816 226 826 240" fill="none" stroke="{HAIR_DEEP}" stroke-width="6" stroke-linecap="round" opacity="0.55"/>
      <path d="M 604 240 C 540 300 506 380 506 470 C 508 540 524 590 536 640 M 670 196 C 720 184 770 196 796 214" fill="none" stroke="{HAIR_LIGHT}" stroke-width="8" stroke-linecap="round" opacity="0.8"/>""",
    # An arm that would like to reach the chin.
    "Arm": f"""
      <path d="M 700 1010 C 700 950 740 900 800 880 C 850 862 880 850 896 820 C 900 806 922 806 926 822 C 930 840 926 856 916 870 C 936 852 950 838 968 836 C 984 836 988 852 976 864 C 956 884 940 896 920 908 C 880 940 850 960 836 1010 Z" fill="url(#skin)" stroke="{OUTLINE}" stroke-width="8" stroke-linejoin="round"/>
      <path d="M 896 822 C 890 796 898 776 912 764 C 920 782 926 800 924 820 Z M 966 838 C 976 818 992 808 1010 808 C 1006 826 996 842 980 854 Z" fill="#efe8cf" stroke="{OUTLINE}" stroke-width="6" stroke-linejoin="round"/>
      <path d="M 760 960 C 780 930 820 910 850 900" fill="none" stroke="{DEEP}" stroke-width="6" stroke-linecap="round" opacity="0.5"/>""",
}


def drawn(names, wide=WIDE):
    inside = "".join(LAYERS[name] for name in names)
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {WIDE} {HIGH}" width="{wide}" height="{wide * HIGH // WIDE}"><defs>{DEFS}</defs>{inside}</svg>'
    return Image.open(io.BytesIO(bytes(resvg_py.svg_to_bytes(svg_string=svg)))).convert("RGBA")


if len(sys.argv) > 1:
    drawn([name for name in LAYERS if name != "Shut"]).save(sys.argv[1])
else:
    out = ROOT / "Content" / "Interface"
    out.mkdir(exist_ok=True)
    table = []
    for name in LAYERS:
        finer = 0.25 if name == "Room" else 2  # it is out of focus anyway
        picture = drawn([name], round(finer * WIDE))
        left, top, right, bottom = picture.getbbox()
        # With an empty edge, so that it stays smooth however it is turned.
        left, top, right, bottom = (left, top, right, bottom) if name == "Room" else (left - 2, top - 2, right + 2, bottom + 2)
        picture.crop((left, top, right, bottom)).save(out / f"Thinker_{name}.png", optimize=True)
        table.append("\t".join([name] + [f"{n / finer:g}" for n in (left, top, right - left, bottom - top)]))
        print(table[-1], (out / f"Thinker_{name}.png").stat().st_size // 1024, "KB")
    (out / "Thinker.tsv").write_text("\n".join(table) + "\n")
