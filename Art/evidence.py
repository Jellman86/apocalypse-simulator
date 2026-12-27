# /// script
# dependencies = ["matplotlib"]
# ///
"""Draw the charts of Docs/EVIDENCE.md from what Tests/EvidenceTests.cpp prints.

Run with: uv run Art/evidence.py path/to/evidence_tests
The numbers come from the program itself, so the charts always show the present model. Takes about half a minute.
"""

import math
import pathlib
import re
import subprocess
import sys

import matplotlib

matplotlib.use("svg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter, NullFormatter

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "Docs" / "evidence"
BLUE, ORANGE, INK, SOFT, GRID = "#257de0", "#f47230", "#191919", "#666666", "#e4e4e4"

plt.rcParams.update({
    "font.family": "sans-serif", "font.size": 11, "text.color": INK, "axes.labelcolor": SOFT, "axes.edgecolor": GRID,
    "xtick.color": SOFT, "ytick.color": SOFT, "axes.spines.top": False, "axes.spines.right": False,
    "axes.titlesize": 13, "axes.titleweight": "bold", "axes.titlelocation": "left", "axes.titlecolor": INK,
    "svg.fonttype": "none", "svg.hashsalt": "evidence", "figure.facecolor": "white", "legend.frameon": False,
})


def run(program):
    """Rows of (published, model, name). A published range keeps its two ends."""
    text = subprocess.run([program, "table"], cwd=ROOT, stdout=subprocess.PIPE, text=True, check=False).stdout
    rows = []
    for line in text.splitlines():
        if line.count("\t") == 2:
            published, model, name = line.split("\t")
            ends = [float(v) for v in published.split(" to ")] if published else []
            rows.append((ends, float(model), name))
        else:
            print(line)
    return rows


def save(figure, name):
    figure.savefig(OUT / name, metadata={"Date": None}, bbox_inches="tight", pad_inches=0.15)
    plt.close(figure)
    print(name, (OUT / name).stat().st_size // 1000, "KB")


def plain(value, _=None):
    return f"{value:g}"


def ratio(ends, model):
    """How many times too high the model is. Inside a published range it is 1."""
    low, high = ends[0], ends[-1]
    return model / low if model < low else model / high if model > high else 1


# Name in the table, and what the chart calls it.
SUMMARY = [
    ("1 Gt impact: 4 psi reaches, km", "Air blast of a crater-forming impact, distance"),
    ("Chicxulub: energy of the waves after 4 hours, J", "Energy of the Chicxulub tsunami"),
    ("Tohoku 2011, tide gauges: height over that measured", "Tsunami height on the shore"),
    ("Bravo: fireball then, radius in ft", "Fireball of Castle Bravo"),
    ("1 Mt at 8000 ft: third-degree burns, miles", "Burns by 1 Mt in the air, distance"),
    ("1 Mt on the ground, 1 psi: reach, miles", "Broken windows, 1 Mt on the ground, distance"),
    ("Kamil: crater, m", "Kamil crater, width"),
    ("1 Mt on the ground, 5 psi: reach, miles", "Collapsed houses, 1 Mt on the ground, distance"),
    ("shaking of magnitude 6.8 at 100 km, of 12", "Felt shaking 100 km from magnitude 6.8"),
    ("Tohoku 2011, deep sea: height over that measured", "Tsunami height in the deep sea"),
    ("1 Mt on the ground: second-degree burns, miles", "Burns by 1 Mt on the ground, distance"),
    ("Chicxulub: debris at 2250 km, m", "Chicxulub debris 2250 km away, thickness"),
    ("Jangle Sugar on soil: crater, ft", "Bomb crater in soil, width"),
    ("1 Mt at 8000 ft, 5 psi: reach, miles", "Collapsed houses, 1 Mt in the air, distance"),
    ("clouds above 1 Mt: height over that seen", "Mushroom clouds above 1 Mt, height"),
    ("Tunguska: forest felled, km2, if trees fall at 35 m/s", "Forest felled at Tunguska, area"),
    ("Chicxulub at 60 degrees: crater, km", "Chicxulub crater, width"),
    ("clouds below 1 Mt: height over that seen", "Mushroom clouds below 1 Mt, height"),
    ("Chelyabinsk: glass breaks out to, km", "Broken windows around Chelyabinsk, distance"),
    ("Tunguska, 16 Mt: every so many years", "Years between impacts like Tunguska"),
    ("Chelyabinsk: pressure in the city, kPa", "Pressure in Chelyabinsk"),
    ("Mike on coral: crater, ft", "Bomb crater in wet coral, width"),
    ("140 m asteroid: every so many years", "Years between impacts of 140 m"),
]


def summary(rows):
    known = {name: ratio(ends, model) for ends, model, name in rows if ends}
    points = sorted((known[name], label) for name, label in SUMMARY)
    figure, axes = plt.subplots(figsize=(8.6, 7.2))
    axes.axvspan(0.5, 2, color="#f0f4fa", lw=0)
    axes.axvline(1, color=SOFT, lw=1)
    for y, (value, label) in enumerate(points):
        axes.plot([1, value], [y, y], color=BLUE, lw=2, solid_capstyle="round")
        axes.plot(value, y, "o", color=BLUE, ms=8, mec="white", mew=1.5)
        times = "agrees" if abs(math.log(value)) < 0.05 else f"{value:.1f}×" if value >= 1.95 else f"{100 * (value - 1):+.0f}%".replace("-", "−")
        left = value < 1 and times != "agrees"
        axes.annotate(times, (value, y), (-9 if left else 9, 0), textcoords="offset points", va="center", ha="right" if left else "left", fontsize=10, color=INK)
    axes.set_xscale("log")
    axes.set_xlim(0.17, 6.5)
    axes.set_xticks([0.2, 0.25, 0.5, 1, 2, 4], ["1/5", "1/4", "half", "same", "2×", "4×"])
    axes.xaxis.set_minor_formatter(NullFormatter())
    axes.tick_params(which="both", length=0)
    axes.set_yticks(range(len(points)), [label for _, label in points], color=INK)
    axes.set_ylim(-0.7, len(points) - 0.3)
    axes.spines["left"].set_visible(False)
    axes.set_xlabel("What the simulator says, compared with the evidence. Shaded: within a factor of two")
    axes.set_title("How far the simulator is from the evidence")
    save(figure, "summary.svg")


def clouds(rows):
    shots = []
    for ends, model, name in rows:
        found = re.fullmatch(r"cloud of (.*), ([\d.]+) kt: ft above the burst", name)
        if found:
            shots.append((float(found[2]), ends[0] * 0.0003048, model * 0.0003048, found[1]))
    shots.sort()
    figure, axes = plt.subplots(figsize=(8.6, 5))
    axes.plot([s[0] for s in shots], [s[1] for s in shots], "o", color=ORANGE, ms=8, mec="white", mew=1, label=f"Measured, {len(shots)} US tests")
    axes.plot([s[0] for s in shots], [s[2] for s in shots], color=BLUE, lw=2, label="Simulator")
    axes.set_xscale("log")
    axes.set_yscale("log")
    axes.set_ylim(1, 50)
    axes.set_xticks([0.1, 1, 10, 100, 1000, 10000], ["0.1 kt", "1 kt", "10 kt", "100 kt", "1 Mt", "10 Mt"])
    axes.set_yticks([1, 2, 5, 10, 20, 50], ["1", "2", "5", "10", "20", "50"])
    axes.yaxis.set_minor_formatter(NullFormatter())
    axes.tick_params(which="both", length=0)
    axes.grid(color=GRID, lw=0.8)
    axes.set_axisbelow(True)
    axes.set_xlabel("Yield")
    axes.set_ylabel("Top of the cloud above the burst, km")
    axes.legend(loc="upper left")
    axes.set_title("Mushroom clouds below 1 Mt rise higher than the simulator says")
    save(figure, "clouds.svg")


def glass(rows):
    line = []
    for _, model, name in rows:
        found = re.fullmatch(r"glass breaks out to, km, for a stone (\d+) m wide", name)
        if found:
            line.append((int(found[1]), model))
    line.sort()
    jumps = [(a, b) for a, b in zip(line, line[1:]) if not 0.5 < b[1] / a[1] < 2]
    figure, axes = plt.subplots(figsize=(8.6, 4.6))
    axes.plot([p[0] for p in line], [p[1] for p in line], color=BLUE, lw=2)
    for a, b in jumps:
        axes.plot(*zip(a, b), "o", color=BLUE, ms=8, mec="white", mew=1.5, ls="")
        for size, reach in (a, b):
            axes.annotate(f"{size} m: {reach:.0f} km", (size, reach), (8, 5 if reach > 200 else -10), textcoords="offset points")
    axes.set_xlim(35, 200)
    axes.set_ylim(0, 600)
    axes.grid(axis="y", color=GRID, lw=0.8)
    axes.tick_params(length=0)
    axes.set_xlabel("Diameter of a stony asteroid at 17 km/s and 45°, m")
    axes.set_ylabel("Windows break out to, km")
    axes.set_title("Two faults: small changes in size make the damage jump")
    save(figure, "glass.svg")


def waves(rows):
    figure, axes = plt.subplots(figsize=(6.8, 6.4))
    axes.fill_between([0.01, 20], [0.005, 10], [0.02, 40], color="#f0f4fa", lw=0)
    axes.plot([0.01, 20], [0.01, 20], color=SOFT, lw=1)
    for kind, colour, label in (("tide gauges", BLUE, "Tide gauges on the coast"), ("deep sea", ORANGE, "Recorders in the deep sea")):
        dots = [(ends[0], model) for ends, model, name in rows if name.startswith(f"Tohoku 2011, {kind} at ")]
        axes.plot(*zip(*dots), "o", color=colour, ms=7, mec="white", mew=0.8, label=f"{label}, {len(dots)}")
    axes.set_xscale("log")
    axes.set_yscale("log")
    axes.set_xlim(0.04, 8)
    axes.set_ylim(0.04, 8)
    for axis in (axes.xaxis, axes.yaxis):
        axis.set_major_formatter(FuncFormatter(plain))
        axis.set_minor_formatter(NullFormatter())
    axes.set_xticks([0.05, 0.1, 0.2, 0.5, 1, 2, 5])
    axes.set_yticks([0.05, 0.1, 0.2, 0.5, 1, 2, 5])
    axes.tick_params(which="both", length=0)
    axes.set_aspect("equal")
    axes.set_xlabel("Highest wave measured, m")
    axes.set_ylabel("Highest wave in the simulator, m")
    axes.legend(loc="lower right")
    axes.set_title("Tsunami of 2011: right at sea, too high on the coast")
    save(figure, "waves.svg")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    OUT.mkdir(parents=True, exist_ok=True)
    rows = run(str(pathlib.Path(sys.argv[1]).resolve()))
    summary(rows)
    clouds(rows)
    glass(rows)
    waves(rows)


main()
