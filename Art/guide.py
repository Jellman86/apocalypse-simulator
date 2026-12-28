# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow"]
# ///
"""Puts the pictures of Docs/GUIDE.md and README.md in place: uv run Art/guide.py [FOLDER]

Take them first with "Tools/unreal.sh controls guide" (or Tools/unreal.ps1), which reaches each screen as a reader would and leaves
them in Saved/Controls, where this looks for them unless told otherwise."""
import re
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
taken = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "Saved/Controls"
newest = {}
for picture in sorted(taken.glob("*_guide_*.png"), key=lambda p: p.stat().st_mtime):
    newest[re.sub(r"^\d+_guide_", "", picture.stem)] = picture
if not newest:
    sys.exit(f"No pictures in {taken}")
for name, picture in newest.items():
    out = ROOT / "Docs/images" / f"{name}.jpg"
    Image.open(picture).convert("RGB").save(out, quality=88, optimize=True, progressive=True)
    print(f"{out.name}: {out.stat().st_size // 1024} KB")
text = (ROOT / "Docs/GUIDE.md").read_text() + (ROOT / "README.md").read_text()
for picture in sorted((ROOT / "Docs/images").glob("*.jpg")):
    if picture.name not in text:
        print(f"{picture.name} is not used")
for name in sorted(set(re.findall(r"images/([\w-]+\.jpg)", text))):
    if not (ROOT / "Docs/images" / name).exists():
        print(f"{name} is missing")
