# /// script
# dependencies = ["fonttools"]
# ///
"""Make the typefaces of the interface, in the two weights that it uses. Unreal cannot choose a weight in a variable font.

Run with: uv run Art/font.py FOLDER
where FOLDER holds these files from Google Fonts, all under the SIL Open Font License:
    LibreFranklin[wght].ttf   https://github.com/googlefonts/Libre-Franklin
    NotoSansJP[wght].ttf      https://github.com/google/fonts/tree/main/ofl/notosansjp
    NotoSansSC[wght].ttf      https://github.com/google/fonts/tree/main/ofl/notosanssc

A full Japanese or Chinese font has more characters than the whole interface has letters. So those two keep only what the
translations in Content/Data/Languages use, and have to be made again when these change.
"""

import pathlib
import sys

from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "Content" / "Fonts"
FOLDER = pathlib.Path(sys.argv[1])
WEIGHTS = {"Regular": 400, "SemiBold": 600}

for name, weight in WEIGHTS.items():
    font = instantiateVariableFont(TTFont(FOLDER / "LibreFranklin[wght].ttf"), {"wght": weight}, updateFontNames=True)
    font.save(OUT / f"LibreFranklin-{name}.ttf")

for code, file, numbers in (("ja", "NotoSansJP[wght].ttf", "万億兆"), ("zh", "NotoSansSC[wght].ttf", "万亿")):
    words = ROOT / "Content/Data/Languages" / f"{code}.tsv"
    if not words.exists():
        continue
    # What each language calls itself is shown in the list of languages too.
    needed = {c for c in words.read_text(encoding="utf-8") if ord(c) >= 0x2E80} | set(numbers)  # and the large numbers, see Myriads() in ImpactText.cpp
    for name, weight in WEIGHTS.items():
        font = TTFont(FOLDER / file)
        options = Options(layout_features=["kern", "vert", "locl"], name_IDs=[0, 1, 2, 13, 14], notdef_outline=True)
        subsetter = Subsetter(options)
        subsetter.populate(unicodes=[ord(c) for c in needed])
        subsetter.subset(font)
        lacks = needed - {chr(c) for c in font.getBestCmap()}
        assert not lacks, f"{file} lacks {''.join(sorted(lacks))}"
        font = instantiateVariableFont(font, {"wght": weight})
        font.save(OUT / f"NotoSans-{code}-{name}.ttf")
        print(f"NotoSans-{code}-{name}.ttf: {len(needed)} characters, {(OUT / f'NotoSans-{code}-{name}.ttf').stat().st_size // 1024} KB")
