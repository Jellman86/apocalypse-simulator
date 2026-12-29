#!/usr/bin/env python3
"""The blast of giant bombs, as a table for Source/ImpactCore/Private/Nuclear.cpp.

    python3 Tools/giant_blast.py [RUNS_AT_ONCE]    # simulates what is missing in out/giant/, some hours in all, then writes GiantBlast.inc

Each explosion is simulated twice by Tools/giant_blast.cpp (build it first, see there): through the standard atmosphere, and through air that is as thick
everywhere as at sea level. The table holds one over the other. So whatever the grid does to both of them cancels out, and near the explosion, where
there is no difference, the published formulas stay as they are. Far out, a shock is thinner than a cell. The grid wears it down there, but hardly the
long wave that comes back from above in the real air. So from where the two still agree, the formulas take the place of the simulation in even air.
"""
import math, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNS = os.path.join(ROOT, 'out', 'giant')
AGREE = 10.0, 15.0  # km at 1 Mt: up to the first the simulation in even air is the measure, from the second on the formulas are
CELLS = 24  # to the length over which the energy fills the air around it

LOG_KT = [4, 4.5, 5, 5.5, 6, 6.5, 7]
LOW, HIGH = [0, 3, 6, 9, 12], [0, 3, 6, 9, 12, 16, 20, 25, 30, 37, 45]  # km up. Only those above 100 Mt may go higher than 12
FAR, FIRST, LAST = 40, 3.0, 2000.0  # distances, km
STEP = (LAST / FIRST) ** (1 / (FAR - 1))

# How much of the yield goes into the blast: half, and less high up, by the middle of Table 3.68 of Glasstone and Dolan (1977). Height in km, share of that half.
EFFICIENCY = [(12.192, 1), (18.288, .9), (27.432, .75), (36.576, .55), (45.72, .30)]


def megatons(log_kt):
    return float('%.6g' % 10 ** (log_kt - 3))


def heights(log_kt):
    return HIGH if log_kt >= 5 else LOW


def share(km):
    if km <= EFFICIENCY[0][0]:
        return .5
    for (a, x), (b, y) in zip(EFFICIENCY, EFFICIENCY[1:]):
        if km <= b:
            return .5 * (x + (y - x) * (km - a) / (b - a))
    return .5 * EFFICIENCY[-1][1]


def reach(mt):  # km, about to where 0.3 psi are left
    return round(300 * (mt / 100) ** .36)


def path(mt, km, even):
    return os.path.join(RUNS, '%s_%g_%g.txt' % ('e' if even else 'r', mt, km))


def simulate(job):
    mt, km, even = job
    name = path(*job)
    if os.path.exists(name):
        return
    root = mt ** (1 / 3)  # in even air every yield is one megaton at another scale
    how = [1, '%.6g' % (km / root), 1, CELLS, .5, '%.6g' % (reach(mt) / root)] if even else ['%g' % mt, '%g' % km, 0, CELLS, '%.5g' % share(km), reach(mt)]
    with open(name + '.tmp', 'w') as out:
        subprocess.run(['nice', os.path.join(ROOT, 'out', 'giant_blast'), *map(str, how)], stdout=out, stderr=subprocess.DEVNULL, check=True)
    os.rename(name + '.tmp', name)
    print(os.path.basename(name), flush=True)


def load(name):  # km, Pa at the front, Pa in the cells, s of the front, s until it is over, wind, gauge
    with open(name) as f:
        return [list(map(float, line.split())) for line in f if line[0] != '#']


def formulas(mt, km):  # km, Pa
    said = subprocess.run([os.path.join(ROOT, 'out', 'giant_blast'), '%g' % mt, '%g' % km], capture_output=True, text=True, check=True).stdout
    return [list(map(float, line.split())) for line in said.splitlines()]


def never_rises(values):
    """The nearest line that never rises: neighbours that do are averaged. Far out the simulated wave gets stronger again here and there, where what went up
    comes down. The app has one radius for one pressure, and so it needs a line that falls."""
    out = []
    for v in values:
        out.append([v, 1])
        while len(out) > 1 and out[-2][0] < out[-1][0]:
            b, m = out.pop()
            a, n = out.pop()
            out.append([(a * n + b * m) / (n + m), n + m])
    return [v for v, n in out for _ in range(n)]


def smooth(points, x, half):  # a mean of logarithms over a stretch of the logarithm of distance
    total = weight = 0
    for at, value in points:
        w = max(0, 1 - abs(at - x) / half)
        total, weight = total + w * math.log(value), weight + w
    if weight:
        return total / weight
    (a, y), (b, z) = min(zip(points, points[1:]), key=lambda two: abs(two[0][0] + two[1][0] - 2 * x))
    t = min(max((x - a) / (b - a), 0), 1)
    return math.log(y) + t * (math.log(z) - math.log(y))


def row(mt, km):
    real, even, root = load(path(mt, km, 0)), load(path(mt, km, 1)), mt ** (1 / 3)
    grid = .02
    fine = [math.log(1.5) + i * grid for i in range(int((math.log(.93 * reach(mt)) - math.log(1.5)) / grid) + 1)]

    def line(rows, column, scale, half):
        points = [(math.log(r[0] * scale), r[column]) for r in rows if r[column] > 0]
        return [smooth(points, x, half) for x in fine]

    push, push_even = never_rises(line(real, 1, 1, .05)), line(even, 1, root, .05)
    said = line(formulas(mt, km), 1, 1, .03)
    for i, x in enumerate(fine):
        there = min(max((x - math.log(AGREE[0] * root)) / math.log(AGREE[1] / AGREE[0]), 0), 1)
        push_even[i] += there * (said[i] - push_even[i])
    lasts, lasts_even = [-v for v in never_rises([-v for v in line(real, 4, 1, .15)])], line(even, 4, root, .15)
    pushes, longer = [], []
    for j in range(FAR):
        x = math.log(FIRST * STEP ** j)
        at = min(max((x - fine[0]) / grid, 0), len(fine) - 1)
        i = min(int(at), len(fine) - 2)
        read = lambda values: values[i] + (at - i) * (values[i + 1] - values[i])
        # Beyond the simulation a wave that is bound to the ground fades as distance^-0.684, as that of Hunga Tonga did (Diaz and Rigby 2022), and in even
        # air as 1 / distance.
        pushes.append(read(push) - read(push_even) + max(x - fine[-1], 0) * (1 - .684))
        longer.append(read(lasts) - read(lasts_even))
    return pushes, longer


def table():
    tables = {'kGiantPush': [], 'kGiantLonger': []}
    for w in LOG_KT:
        rows = [row(megatons(w), km) for km in heights(w)]
        rows += [rows[-1]] * (len(HIGH) - len(rows))
        tables['kGiantPush'].append([r[0] for r in rows])
        tables['kGiantLonger'].append([r[1] for r in rows])
    with open(os.path.join(ROOT, 'Source/ImpactCore/Private/GiantBlast.inc'), 'w') as o:
        o.write('// Made by Tools/giant_blast.py from the runs of Tools/giant_blast.cpp. For each yield, each height and each distance: 100 times the natural\n'
                '// logarithm of what the real air makes of the peak pressure and of how long it lasts, over the same in even air.\n')
        o.write('constexpr double kGiantLogKt[] = {%s};\n' % ', '.join('%g' % v for v in LOG_KT))
        o.write('constexpr double kGiantKm[] = {%s}; // height of the explosion\n' % ', '.join('%g' % v for v in HIGH))
        o.write('constexpr int kGiantFar = %d;\n' % FAR)
        o.write('constexpr double kGiantFirstKm = %g, kGiantStep = %.10g, kGiantLastM = %ge3; // distances\n' % (FIRST, STEP, LAST))
        for name, values in tables.items():
            o.write('constexpr short %s[%d][%d][kGiantFar] = {\n' % (name, len(LOG_KT), len(HIGH)))
            for w, one in zip(LOG_KT, values):
                o.write('    { // %g Mt\n' % round(megatons(w), 1))
                o.writelines('     {%s},\n' % ', '.join('%d' % round(100 * v) for v in r) for r in one)
                o.write('    },\n')
            o.write('};\n')


if __name__ == '__main__':
    os.makedirs(RUNS, exist_ok=True)
    jobs = [(megatons(w), km, even) for w in LOG_KT for km in heights(w) for even in (0, 1)]
    with ThreadPoolExecutor(int(sys.argv[1]) if len(sys.argv) > 1 else 4) as at_once:
        list(at_once.map(simulate, jobs))
    table()
