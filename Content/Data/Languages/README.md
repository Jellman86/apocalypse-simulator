# Languages

One file for each language, named after its code: `de.tsv`, `pt.tsv`. Each line has the English text, a tab, and the
translation. The app lists every file it finds here, so a new language needs no code. The line `English` holds what the
language calls itself, such as `Deutsch`. Lines that start with `#` are notes.

- `{0}`, `{1}` and so on are filled in by the app. Keep all of them, in whatever order the sentence needs.
- Numbers and units are written by the app. The names of countries are in `Countries`, made by `Art/countries.py`, those of seas in `Seas`, made by `Art/seas.py`, and those of
  towns in `Towns`, made by `Art/names.py`. Decimal commas come by themselves.
- Some languages change the word after a number. Write the forms with a `|` between them. Polish: after 2, 3 and 4, then
  after 5, then maybe one for parts such as 2,5 (`{0} lata|{0} lat|{0} roku`). The others: for one thing, then for more
  (`{0} million de|{0} millions de`). French and Portuguese count everything below 2 as one.
- Japanese and Chinese count large numbers in ten thousands. The app does that by itself and puts the result into the plain
  text, such as `{0} tonnes`, so `{0} million tonnes` is not used there.
- `N`, `E`, `S` and `W` are the points of the compass. They can be typed in coordinates too.
- `{0} {1}` joins two sentences, `{0}. {1}` puts the full stop between two, and `{0}, {1}` makes a list.
- Keep it as short as the English where you can. Labels sit in narrow columns.

`Tools/words.py` lists every English text and says what a language lacks. `Tools/unreal.sh controls languages` walks through
the screens in every language, takes pictures, and reports text that does not fit.

Japanese and Chinese use fonts that hold only the characters found in their files. Run `Art/font.py` again after a change.
