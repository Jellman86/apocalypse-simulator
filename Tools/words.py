"""Lists every English text that the app can show, and what each language still lacks. Standard library only.

    python3 Tools/words.py            check Content/Data/Languages against the list
    python3 Tools/words.py check DIR  or files somewhere else, before they are ready for the app
    python3 Tools/words.py update     bring the list, Art/Source/words.txt, up to date
    python3 Tools/words.py missing de print what one language lacks, ready to fill in

Everything on the screen goes through ImpactText::Say, with English as its key. Most texts stand right there in the source.
Others come from tables or from the physics core. Those are found by running the app: `Tools/unreal.sh controls` logs each
text once, and `update` adds the ones from the last run (Saved/Logs/controls.log).
"""
import gzip
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LITERAL = re.compile(r'(?:TEXT\()?"((?:[^"\\]|\\.)*)"')


def plain(text):
    return re.sub(r'\\(u[0-9A-Fa-f]{4}|.)', lambda m: chr(int(m[1][1:], 16)) if m[1][0] == "u" else {"n": "\n", "t": "\t"}.get(m[1], m[1]), text)


def argument(source, start, count=1):
    """The first arguments of a call whose opening bracket is just before `start`."""
    depth, at, quoted = 0, start, False
    while at < len(source):
        c = source[at]
        if quoted:
            if c == "\\":
                at += 1
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                break
            depth -= 1
        elif c == "," and depth == 0:
            count -= 1
            if count == 0:
                break
        at += 1
    return source[start:at]


def front():
    found = {}
    for file in sorted((ROOT / "Source/Impactor").glob("*.cpp")) + sorted((ROOT / "Source/Impactor").glob("*.h")):
        if file.name.startswith("ImpactControls"):
            continue
        source = file.read_text(encoding="utf-8")
        for call in re.finditer(r"\b(Say|Some)\(", source):
            for text in LITERAL.findall(argument(source, call.end(), 1 if call[1] == "Say" else 3)):
                found.setdefault(plain(text), file.name)
    return found


LIST = ROOT / "Art/Source/words.txt"
FOLDER = ROOT / "Content/Data/Languages"


def seen():
    """What the last run asked for."""
    log = ROOT / "Saved/Logs/controls.log"
    if not log.exists():
        return set()
    return {m[1].rstrip() for m in re.finditer(r"WORDS en\t(.*)", log.read_text(encoding="utf-8", errors="replace"))}


def tables():
    """Texts that stand in a table first and are looked up later: about real events, and in the physics core."""
    out = set()
    history = (ROOT / "Source/Impactor/ImpactHistory.cpp").read_text(encoding="utf-8")
    out |= {plain(t) for t in re.findall(r'TEXT\("((?:[^"\\]|\\.)*)"\)', history)}
    def source(name):
        return (ROOT / "Source/Impactor" / name).read_text(encoding="utf-8")
    written = source("ImpactText.cpp")
    for names in re.findall(r"Names\[\] = \{(.*?)\};", written, re.S):
        out |= {plain(t) for t in LITERAL.findall(names)}
    out |= {plain(t) for t in LITERAL.findall(written) if re.match(r"\{0\} [a-z]", t)}  # "{0} light years" and the like
    # Lists of names: the events on the start screen, the headings of the credits, months, volcanoes, and what to show.
    lists = source("ImpactStart.cpp")
    for row in re.findall(r'^\t\t\{"\w+", (TEXT.*)\},$', lists, re.M):
        out |= {plain(t) for t in LITERAL.findall(row)}
    out |= {plain(t) for t in re.findall(r'^\t\t\{TEXT\("([^"]+)"\), TEXT\(', lists, re.M)}
    out |= {plain(t) for t in re.findall(r'\{EKind::\w+, TEXT\("[^"]+"\), TEXT\("([^"]+)"\)\}', lists)}
    out |= {plain(t) for t in re.findall(r'\bOwn\(TEXT\("([^"]+)"\)\)', source("ImpactWaiting.cpp"))}
    out |= {plain(t) for t in re.findall(r'^\tWay\(.*?, TEXT\("([^"]+)"\), \[', source("ImpactColumn.cpp"), re.M)}
    settings = source("ImpactSetup.cpp")
    for names in re.findall(r"Months\[\] = \{(.*?)\};", settings, re.S):
        out |= {plain(t) for t in LITERAL.findall(names)}
    out |= {plain(t) for t in re.findall(r'TEXT\("([^"]+, [A-Z][^"]+)"\)', settings)}
    out |= {plain(t) for t in re.findall(r'\tAdd\(TEXT\("([^"]+)"\)', source("ImpactColumn.cpp"))}
    out |= {plain(t) for t in re.findall(r'\{Orb::\w+, TEXT\("(\w+)"\)', source("ImpactOrbits.cpp"))}
    core = set()
    for name in ("Simulation", "Zones", "Nuclear", "Strike", "Deaths", "Danger", "Sea", "Layers", "Aftermath", "Reentry", "Quake", "QuakeList", "Star", "Volcano", "SolarStorm", "StarPass", "Orbits", "StillEarth"):
        source = (ROOT / f"Source/ImpactCore/Private/{name}.cpp").read_text(encoding="utf-8")
        source = re.sub(r"^\s*(#|//).*$", "", source, flags=re.M)
        source = re.sub(r'(?<!\\)"\s*\n\s*"', "", source)  # one text on two lines
        # Whole sentences and names start with a capital. Codes, units and the names of columns in files do not.
        core |= {t for t in map(plain, LITERAL.findall(source)) if re.match(r"[A-Z][a-z]+([ ,-]|$)|\d+ c?m+ of |\d+\.\d+ [A-Za-z]", t) or re.match(r"A ", t)}
    return out | {t for t in core if t not in UNSEEN and not re.search(r" \d{4}$", t)}


# In the core for its own command-line tool.
UNSEEN = {"Push", "Pull", "Visitor", "No fireball modelled", "No ground shaking modelled", "Eltanin, in the sea", "Meteor Crater"}


def wars():
    """Names and descriptions in Wars.tsv are looked up by the app like any other text."""
    out = set()
    for line in (ROOT / "Content/Data/Wars.tsv").read_text(encoding="utf-8").splitlines():
        cells = line.split("\t")
        if len(cells) == 8:  # a war. Lines with a bomb have 11
            out |= {cells[1], cells[3], cells[4], cells[6], cells[7]}
    return out


def read(path):
    words = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        english, tab, theirs = line.partition("\t")
        if not tab or not theirs.strip():
            print(f"{path.name}:{number}: no translation: {english}")
        if english in words:
            print(f"{path.name}:{number}: twice: {english}")
        words[english] = theirs
    return words


def worth(text):
    """Has a word in it or puts something together, rather than being only a number."""
    return re.search(r"^(?!\s).*([A-Za-z]{2}|\{0\}.)", text) or text in ("N", "E", "S", "W")


def slots(text):
    return sorted(set(re.findall(r"\{\d\}", text)))


def drawn(font):
    """Every character that a font file can draw, from its table of characters (formats 4 and 12)."""
    data, out = font.read_bytes(), set()
    count = struct.unpack_from(">H", data, 4)[0]
    table = next(struct.unpack_from(">I", data, 12 + 16 * i + 8)[0] for i in range(count) if data[12 + 16 * i:16 + 16 * i] == b"cmap")
    for i in range(struct.unpack_from(">H", data, table + 2)[0]):
        at = table + struct.unpack_from(">I", data, table + 4 + 8 * i + 4)[0]
        form = struct.unpack_from(">H", data, at)[0]
        if form == 12:
            for k in range(struct.unpack_from(">I", data, at + 12)[0]):
                first, last = struct.unpack_from(">II", data, at + 16 + 12 * k)
                out.update(range(first, last + 1))
        elif form == 4:
            twice = struct.unpack_from(">H", data, at + 6)[0]
            for k in range(0, twice, 2):
                last, first = struct.unpack_from(">H", data, at + 14 + k)[0], struct.unpack_from(">H", data, at + 16 + twice + k)[0]
                out.update(range(first, last + 1))
    return {chr(c) for c in out}


def check(folder):
    known, wrong = set(LIST.read_text(encoding="utf-8").splitlines()), 0
    for text in sorted(filter(worth, (set(front()) | wars() | tables()) - known)):
        print(f"not in {LIST.name}: {text}")
        wrong += 1
    for path in sorted(folder.glob("*.tsv")):
        words = read(path)
        lacks, extra = known - set(words), set(words) - known - {"English"}
        for text in sorted(lacks):
            print(f"{path.name}: lacks: {text}")
        for text in sorted(extra):
            print(f"{path.name}: nothing uses: {text}")
        for english, theirs in words.items():
            for form in theirs.split("|"):
                if slots(form) != slots(english):
                    print(f"{path.name}: other numbers in: {english}  ->  {theirs}")
                    wrong += 1
        for font in sorted((ROOT / "Content/Fonts").glob(f"NotoSans-{path.stem}-*.ttf")):
            places = (folder / "Countries" / path.name, folder / "Seas" / path.name, folder / "Towns" / f"{path.name}.gz")
            names = "".join((gzip.decompress(f.read_bytes()) if f.suffix == ".gz" else f.read_bytes()).decode() for f in places if f.exists())
            blank = {c for c in "".join(words.values()) + names if ord(c) >= 0x2E80} - drawn(font)
            if blank:
                print(f"{font.name} cannot draw {len(blank)} characters, such as {''.join(sorted(blank)[:20])}: run Art/font.py")
                wrong += 1
        wrong += len(lacks) + len(extra)
        print(f"{path.name}: {len(words)} texts, {len(lacks)} missing")
    return wrong


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    if what == "update":
        texts = set(front()) | wars() | tables() | seen()
        # One run does not show everything, so what earlier runs found stays for as long as it is in the source.
        source = "\n".join(plain(re.sub(r'"\s*\n\s*"', "", f.read_text(encoding="utf-8"))) for f in (ROOT / "Source").rglob("*.cpp"))
        texts |= {t for t in LIST.read_text(encoding="utf-8").splitlines() if f'"{t}"' in source}
        LIST.write_text("\n".join(sorted(filter(worth, texts))) + "\n", encoding="utf-8")
        print(f"{LIST.name}: {len(set(filter(worth, texts)))} texts")
    elif what == "missing":
        path = FOLDER / f"{sys.argv[2]}.tsv"
        have = read(path) if path.exists() else {}
        for text in LIST.read_text(encoding="utf-8").splitlines():
            if text not in have:
                print(text + "\t")
    else:
        sys.exit(1 if check(pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else FOLDER) else 0)
