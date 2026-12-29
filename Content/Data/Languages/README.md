# Languages

Each language has one tab-separated file named by its code (`de.tsv`, `pt.tsv`), pairing each English string with its translation. The app loads every file in this folder automatically, so adding a language takes no code changes. The entry `English` holds the language's own name (such as `Deutsch`), and lines starting with `#` are comments.

- Keep every placeholder (`{0}`, `{1}`, and so on) in whatever word order the target sentence needs.
- The app formats numbers, units and decimal commas automatically. Country names live in `Countries` (built by `Art/countries.py`), seas in `Seas` (`Art/seas.py`) and towns in `Towns` (`Art/names.py`).
- Where nouns inflect after numbers, separate forms with `|`. Polish takes forms for 2, 3 and 4, then 5 and up, plus an optional fractional form such as 2,5 (`{0} lata|{0} lat|{0} roku`). Other languages take singular then plural (`{0} million de|{0} millions de`), with French and Portuguese treating everything below 2 as singular.
- Japanese and Chinese group large numbers in ten thousands, and the app does that automatically and inserts them into plain strings such as `{0} tonnes`, so `{0} million tonnes` is unused there.
- `N`, `E`, `S` and `W` name the compass points and can also be typed inside coordinates.
- `{0} {1}` joins two sentences, `{0}. {1}` places a full stop between them, and `{0}, {1}` builds a list.
- Stay close to the English length where possible, as labels sit in narrow columns.

Run `Tools/words.py` to list every English string and spot missing translations. Run `Tools/unreal.sh controls languages` to step through every screen in every language, capture screenshots and flag any clipped text.

Japanese and Chinese use fonts that hold only the characters found in their files. Run `Art/font.py` again after a change.
