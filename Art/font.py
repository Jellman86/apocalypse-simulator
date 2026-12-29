# /// script
# dependencies = ["fonttools"]
# ///
"""Make the typefaces of the interface, in the two weights that it uses. Unreal cannot choose a weight in a variable font.

Run with: uv run Art/font.py FOLDER
where FOLDER holds these files from Google Fonts, all under the SIL Open Font License:
    LibreFranklin[wght].ttf   https://github.com/googlefonts/Libre-Franklin
    NotoSansJP[wght].ttf      https://github.com/google/fonts/tree/main/ofl/notosansjp
    NotoSansSC[wght].ttf      https://github.com/google/fonts/tree/main/ofl/notosanssc

and, for the formulas of the loading screen, from https://github.com/stipub/stixfonts under source/, without the ".input" in their names:
    STIXTwoText-Italic.ttf, STIXTwoMath.ttf

A full Japanese or Chinese font has more characters than the whole interface has letters. So those two keep only what the
translations and the names of towns in Content/Data/Languages use, and have to be made again when these change.
"""

import gzip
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

# The formulas of ImpactSums.cpp: slanted letters from one font, everything else from the other. Their lines get the same height, because
# that of a font for mathematics leaves room for signs as tall as a page.
LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyzαβγδεζηθικλμνξπρστυφχψωΓΔΘΛΞΠΣΦΨΩ"
SIGNS = LETTERS + "àâäãáåæçéèêëíìîïñóòôöõúùûüýąćęłńśźżœß" + "0123456789+−=<>≤≥≈≠±×·/()[]{}|,.;:!?%°′″∞∂∇∑∏∫√→∝⊗∈′ⁿ∴"
for name, file, wanted in (("Slanted", "STIXTwoText-Italic.ttf", LETTERS), ("Upright", "STIXTwoMath.ttf", SIGNS)):
    if not (FOLDER / file).exists():
        continue
    font = TTFont(FOLDER / file)
    subsetter = Subsetter(Options(layout_features=["kern"], name_IDs=[0, 1, 2, 13, 14], notdef_outline=True, drop_tables=["MATH", "DSIG"]))
    subsetter.populate(unicodes=[ord(c) for c in wanted + " "])
    subsetter.subset(font)
    lacks = set(wanted) - {chr(c) for c in font.getBestCmap()}
    assert not lacks, f"{file} lacks {''.join(sorted(lacks))}"
    font["hhea"].ascent, font["hhea"].descent, font["hhea"].lineGap = 950, -350, 0
    font["OS/2"].sTypoAscender, font["OS/2"].sTypoDescender, font["OS/2"].sTypoLineGap = 950, -350, 0
    font["OS/2"].usWinAscent, font["OS/2"].usWinDescent = 950, 350
    font.save(OUT / f"Formulas-{name}.ttf")

for code, file, numbers, coded, last in (("ja", "NotoSansJP[wght].ttf", "万億兆", "euc_jp", 0xCF), ("zh", "NotoSansSC[wght].ttf", "万亿", "gb2312", 0xD7)):
    words = ROOT / "Content/Data/Languages" / f"{code}.tsv"
    if not words.exists():
        continue
    # What each language calls itself is shown in the list of languages too.
    places = "".join((words.parent / of / words.name).read_text(encoding="utf-8") for of in ("Countries", "Seas")) + gzip.decompress((words.parent / "Towns" / f"{words.name}.gz").read_bytes()).decode()
    needed = {c for c in words.read_text(encoding="utf-8") + places if ord(c) >= 0x2E80} | set(numbers)  # and the large numbers, see Myriads() in ImpactText.cpp
    # Somebody may type any other in the search. Those in everyday use come first in JIS X 0208 and in GB 2312, from row 16 on.
    typed = {c for row in range(0xB0, last + 1) for c in bytes(b for cell in range(0xA1, 0xFF) for b in (row, cell)).decode(coded, "ignore")}
    for name, weight in WEIGHTS.items():
        font = TTFont(FOLDER / file)
        options = Options(layout_features=["kern", "vert", "locl"], name_IDs=[0, 1, 2, 13, 14], notdef_outline=True)
        subsetter = Subsetter(options)
        subsetter.populate(unicodes=[ord(c) for c in needed | (typed if name == "Regular" else set())])
        subsetter.subset(font)
        lacks = needed - {chr(c) for c in font.getBestCmap()}
        assert not lacks, f"{file} lacks {''.join(sorted(lacks))}"
        font = instantiateVariableFont(font, {"wght": weight})
        font.save(OUT / f"NotoSans-{code}-{name}.ttf")
        print(f"NotoSans-{code}-{name}.ttf: {len(font.getBestCmap())} characters, {(OUT / f'NotoSans-{code}-{name}.ttf').stat().st_size // 1024} KB")
