# /// script
# requires-python = ">=3.10"
# dependencies = ["babel"]
# ///
"""What every country is called in the languages of the app: Content/Data/Languages/Countries/*.tsv.

Run with: uv run Art/countries.py
The English names are those of GeoNames, as in Places.tsv.gz. The others come from the Unicode CLDR, by way of Babel.
"""

import pathlib
import urllib.request

from babel import Locale

ROOT = pathlib.Path(__file__).resolve().parent.parent
FOLDER = ROOT / "Content/Data/Languages"
LIST = "https://download.geonames.org/export/dump/countryInfo.txt"
# In a list of towns the short name will do.
SHORT = {"HK": {"de": "Hongkong", "fr": "Hong Kong", "es": "Hong Kong", "it": "Hong Kong", "pl": "Hongkong", "pt": "Hong Kong", "ja": "香港", "zh": "香港"},
         "MO": {"de": "Macau", "fr": "Macao", "es": "Macao", "it": "Macao", "pl": "Makau", "pt": "Macau", "ja": "マカオ", "zh": "澳门"}}

request = urllib.request.Request(LIST, headers={"User-Agent": "Impactor/1.0"})
with urllib.request.urlopen(request, timeout=60) as reply:
    rows = [line.split("\t") for line in reply.read().decode("utf-8").splitlines() if line and not line.startswith("#")]
countries = sorted((row[4], row[0]) for row in rows)
(FOLDER / "Countries").mkdir(exist_ok=True)
for path in sorted(FOLDER.glob("*.tsv")):
    names = Locale.parse(path.stem).territories
    lines = [f"{english}\t{SHORT.get(code, {}).get(path.stem) or names[code]}" for english, code in countries if code in names]
    (FOLDER / "Countries" / path.name).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(path.stem, len(lines), "of", len(countries))
