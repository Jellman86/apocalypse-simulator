# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy", "tifffile"]
# ///
"""Make Content/Data/People.bin, how many people live where, used by ImpactCore's People class.

Run with: uv run Art/people.py
Fetches 426 MB the first time and keeps it in Saved/People. The source is credited in Art/Source/CREDITS.md, and
Docs/PEOPLE.md explains the method and how accurate it is.
"""

import gzip
import os
import struct
import urllib.request

import numpy as np
import tifffile

HERE = os.path.dirname(os.path.abspath(__file__))
KEEP = os.path.join(HERE, "..", "Saved", "People")
DATA = os.path.join(HERE, "..", "Content", "Data")
OUT = os.path.join(DATA, "People.bin")
# The Joint Research Centre's own public bucket.
SOURCE = (
    "https://jrc-ghsl.s3.eu-central-1.amazonaws.com/ghs-pop/r2023a/4326/30asec/2025/"
    "GHS_POP_E2025_GLOBE_R2023A_4326_30ss_V1_0.tif"
)

AROUND = 43200  # cells of 30 arc seconds round the world
TILE, BLOCK = 64, 8  # cells along the side of a tile, and of a block within it
CONTEXTS, BITS = 8, 11  # see squeeze()


def fetch():
    path = os.path.join(KEEP, os.path.basename(SOURCE))
    if not os.path.exists(path):
        with urllib.request.urlopen(SOURCE, timeout=60) as reply:
            data = reply.read()
        with open(path + ".part", "wb") as f:
            f.write(data)
        os.replace(path + ".part", path)
    return path


def place(row, column):
    """Where a cell comes in the file: tile by tile, block by block, then row by row."""
    tile = row // TILE * (AROUND // TILE) + column // TILE
    row, column = row % TILE, column % TILE
    block = row // BLOCK * (TILE // BLOCK) + column // BLOCK
    return (tile * TILE * TILE + block * BLOCK * BLOCK + row % BLOCK * BLOCK + column % BLOCK).astype(np.int64)


def cells(path):
    """Every cell with people in it, in the order of the file, and the north-west corner of the grid."""
    where, people = [], []
    with tifffile.TiffFile(path) as tiff:
        page = tiff.pages[0]
        assert abs(page.tags["ModelPixelScaleTag"].value[0] * AROUND - 360) < 1e-3
        west, north = page.tags["ModelTiepointTag"].value[3:5]
        for data, (_, _, top, left, _), _ in page.segments():
            if data is None:
                continue
            data = data.reshape(data.shape[-3:-1])
            row, column = np.nonzero(data > 0)
            people.append(data[row, column])
            # The grid is two cells wider than the world. People there live just across the 180th meridian.
            where.append(place(row + top, (column + left) % AROUND))
        rows = page.shape[0]
    where, people = np.concatenate(where), np.concatenate(people)
    order = np.argsort(where, kind="stable")
    where, people = where[order], people[order]
    first = np.flatnonzero(np.diff(where, prepend=-1))
    return where[first], np.add.reduceat(people, first), rows, west, north


def scale(most):
    """The counts a cell can have. The steps are twice the square root of the count, so that rounding matters less than
    the chance scatter of a count that size, but no finer than 5 %."""
    counts = [0, 4]
    while counts[-1] < most:
        counts.append(round(counts[-1] + max(2 * counts[-1] ** 0.5, 0.05 * counts[-1])))
    assert len(counts) <= 256
    return np.array(counts, np.int64)


def in_step(length):
    """For going through many lists at once: the lists that have a k-th entry, for each k. Longest list first."""
    order = np.argsort(-length, kind="stable")
    return order, np.searchsorted(-length[order], -np.arange(length.max()), side="left")


def rounded(where, people, counts):
    """Each cell becomes one of the two counts around its own. What that adds or takes away is made up for in the next
    cell, but by no more than half a step there, so that a city does not spill into its suburbs."""
    level = np.searchsorted(counts, people, side="right") - 1
    half = np.diff(counts, append=2 * counts[-1])[level] / 2
    middle = counts[level] + half
    start = np.flatnonzero(np.diff(where // TILE**2, prepend=-1))
    order, active = in_step(np.diff(start, append=len(where)))
    start, owed = start[order], np.zeros(len(start))
    for k, n in enumerate(active):
        i = start[:n] + k
        want = people[i] + np.clip(owed[:n], -half[i], half[i])
        level[i] += want >= middle[i]
        owed[:n] = want - counts[level[i]]
    return level


def squeeze(where, level):
    """Compress each tile on its own with a range asymmetric numeral system (Duda 2013, arXiv:1311.2540): 32 bits of
    state, 16 bits at a time. How likely each level is depends on the cells to the west and north. Blocks without
    people are left out."""
    where, level = where[level > 0], level[level > 0]
    tiles, tile = np.unique(where // TILE**2, return_inverse=True)
    inside = np.zeros((len(tiles), TILE**2), np.uint8)
    inside[tile, where % TILE**2] = level
    side = TILE // BLOCK
    blocks = inside.reshape(-1, side**2, BLOCK**2).any(axis=2)
    masks = (blocks * (np.uint64(1) << np.arange(side**2, dtype=np.uint64))).sum(axis=1, dtype=np.uint64)

    flat = inside.reshape(-1, side, side, BLOCK, BLOCK).transpose(0, 1, 3, 2, 4).reshape(-1, TILE, TILE)
    context = np.zeros(flat.shape, np.uint16)
    context[:, :, 1:] += flat[:, :, :-1]
    context[:, 1:, :] += flat[:, :-1, :]
    digits = np.array([min(i.bit_length(), CONTEXTS - 1) for i in range(511)], np.uint8)  # of the sum, in binary
    context = digits[context]
    context = context.reshape(-1, side, BLOCK, side, BLOCK).transpose(0, 1, 3, 2, 4).reshape(-1, side**2, BLOCK**2)
    context, symbol = context[blocks].ravel(), inside.reshape(-1, side**2, BLOCK**2)[blocks].ravel()

    # Shares of 2048 for the levels in each context. Every level that occurs needs at least one.
    symbols = int(level.max()) + 1
    seen = np.bincount(context.astype(np.int64) * symbols + symbol, minlength=CONTEXTS * symbols)
    seen = seen.reshape(CONTEXTS, symbols)
    share = np.zeros_like(seen)
    for c in range(CONTEXTS):
        if not seen[c].any():
            seen[c, 0] = 1
        share[c] = np.where(seen[c] > 0, np.maximum(1, np.rint(seen[c] * 2**BITS / seen[c].sum())), 0)
        while (extra := share[c].sum() - 2**BITS) != 0:  # give or take one where it costs least
            cost = seen[c] * -np.log2(np.maximum(share[c] - np.sign(extra), 0.5) / np.maximum(share[c], 0.5))
            cost[(seen[c] == 0) | ((extra > 0) & (share[c] < 2))] = np.inf
            share[c, np.argmin(cost)] -= np.sign(extra)
    below = np.cumsum(share, axis=1) - share

    # Backwards, because the reader takes everything out in the opposite order.
    length = blocks.sum(axis=1) * BLOCK**2
    start = np.cumsum(length) - length
    order, active = in_step(length)
    start = start[order]
    state = np.full(len(tiles), 1 << 16, np.uint64)
    words = np.zeros((len(tiles), TILE**2 * BITS // 16 + 3), "<u2")
    at = np.full(len(tiles), words.shape[1])
    shift, low = np.uint64(BITS), np.uint64(16)
    for k in range(len(active) - 1, -1, -1):
        n = active[k]
        i = start[:n] + k
        f, b = (a[context[i], symbol[i]].astype(np.uint64) for a in (share, below))
        x = state[:n]
        full = np.flatnonzero(x >= f << np.uint64(32 - BITS))
        at[full] -= 1
        words[full, at[full]] = x[full] & np.uint64(0xFFFF)
        x[full] >>= low
        state[:n] = (x // f << shift) + x % f + b
    for part in (state & np.uint64(0xFFFF), state >> low):
        at -= 1
        words[np.arange(len(tiles)), at] = part
    back = np.argsort(order)
    return tiles, masks, np.bincount(tile), share, at[back], words[back]


def city_errors(where, change, people, west, north):
    """By how many per cent rounding changes the number of people within 5 km of the middle of each big city."""
    with gzip.open(os.path.join(DATA, "Places.tsv.gz"), "rt", encoding="utf-8") as f:
        towns = [line.rstrip("\n").split("\t") for line in f]
    for name, latitude, longitude, size in (town[:4] for town in towns if len(town) == 5):
        if int(size) < 1_000_000:
            continue
        y, x = (north - float(latitude)) * AROUND / 360, (float(longitude) - west) * AROUND / 360
        narrow = np.cos(np.radians(float(latitude)))
        row, column = np.mgrid[int(y) - 6 : int(y) + 7, int(x) - 20 : int(x) + 21]
        near = np.hypot(row + 0.5 - y, (column + 0.5 - x) * narrow) * 40030 / AROUND < 5
        spot = place(row[near], column[near] % AROUND)
        at = np.minimum(np.searchsorted(where, spot), len(where) - 1)
        at = at[where[at] == spot]
        if people[at].sum() > 0:
            yield 100 * change[at].sum() / people[at].sum(), name


def main():
    os.makedirs(KEEP, exist_ok=True)
    where, people, rows, west, north = cells(fetch())
    counts = scale(people.max())
    level = rounded(where, people, counts)
    counts = counts[: level.max() + 1]
    tiles, masks, held, share, at, words = squeeze(where, level)

    # Header, the counts, the shares, which tiles there are, what is in each, the tiles, padding, checksum. People.cpp
    # reads it.
    down, across = -(-rows // TILE), AROUND // TILE
    present = np.zeros(down * across, np.uint8)
    present[tiles] = 1
    index = np.zeros(len(tiles), [("blocks", "<u8"), ("cells", "<u2"), ("words", "<u2")])
    index["blocks"], index["cells"], index["words"] = masks, held, words.shape[1] - at
    body = struct.pack("<4sHHHHdd", b"PPL1", down, across, len(counts), CONTEXTS, west, north)
    body += counts.astype("<u4").tobytes() + share.astype("<u2").tobytes()
    body += np.packbits(present, bitorder="little").tobytes() + index.tobytes()
    body += words[np.arange(words.shape[1]) >= at[:, None]].tobytes()
    body += bytes(-len(body) % 4)
    numbers = np.frombuffer(body, "<u4").astype(np.uint64)
    body += np.cumsum(numbers).sum(dtype=np.uint64).astype("<u8").tobytes()
    with open(OUT, "wb") as f:
        f.write(body)

    after = counts[level]
    print("%d bytes, %d cells with people of %d in the source" % (len(body), np.count_nonzero(level), len(where)))
    print("%d people, %+.4f%% from rounding" % (after.sum(), 100 * (after.sum() / people.sum() - 1)))
    errors = sorted(city_errors(where, after - people, people, west, north), key=lambda e: abs(e[0]))
    print("within 5 km of %d cities: typically %.2f%% off, at most %+.2f%% (%s)" % (
        len(errors), np.sqrt(np.mean([e[0] ** 2 for e in errors])), *errors[-1]))


if __name__ == "__main__":
    main()
