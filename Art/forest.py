# Trees, grown and drawn in Blender:
#   Blender --background --factory-startup --python Art/forest.py -- OUT [name ...]
# writes one glTF file for each tree and level of detail, and the picture of the twigs that all of them share. Art/materials.py makes them
# into assets. Nothing here is taken from anybody else's models or photographs.
#
# A crown grows as in Runions, Lane & Prusinkiewicz, "Modeling Trees with a Space Colonization Algorithm" (Eurographics Workshop on Natural
# Phenomena, 2007): points of light are scattered in it, and each draws the nearest twig towards it until one gets there. A bough is as thick
# as all that it feeds together, with the exponent 2.49 that Murray's and da Vinci's rules lie around.
#
# In the files a point has its place in metres, the normal of the crown around it, where it lies in the picture, and as a second pair how much
# of the sky it sees and a number from 0 to 1 for each twig, with 2 more for wood.
import json
import math
import random
import struct
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

OUT = Path(sys.argv[sys.argv.index("--") + 1])
ONLY = sys.argv[sys.argv.index("--") + 2 :]
OUT.mkdir(parents=True, exist_ok=True)
SIDE = 2048  # of the picture

# Where each kind of twig lies in the picture: left, bottom, width and height as shares of it. All grow upwards from the middle of the lower edge.
CELLS = {
    "broad": (0.0, 0.5, 0.5, 0.5),
    "light": (0.5, 0.5, 0.5, 0.5),
    "spruce": (0.0, 0.0, 0.5, 0.5),
    "tuft": (0.5, 0.0, 0.25, 0.5),
    "frond": (0.75, 0.0, 0.25, 0.5),
}


# ---- The picture ---------------------------------------------------------------------------------------------


class Sheet:
    """Leaves and twigs lying in a picture, seen from above."""

    def __init__(self):
        self.points, self.faces, self.colours = [], [], []

    def shape(self, points, faces, colour):
        first = len(self.points)
        self.points += points
        self.faces += [[first + i for i in f] for f in faces]
        self.colours += [colour] * len(faces)

    def leaf(self, at, way, length, wide, colour, dice, fold=0.35):
        # Two halves folded along the rib, wider near the stalk, and bent down at the tip.
        side = Vector((-way.y, way.x, 0)).normalized()
        roll = Matrix.Rotation(dice.uniform(-0.9, 0.9), 3, way.normalized())
        pitch = Matrix.Rotation(dice.uniform(-0.5, 0.5), 3, side)
        rib, left, right = [], [], []
        outline = [(0.0, 0.02), (0.12, 0.55), (0.32, 1.0), (0.55, 0.88), (0.78, 0.48), (1.0, 0.0)]
        for along, across in outline:
            drop = Vector((0, 0, -0.25 * length * along * along))
            middle = way * length * along + drop
            out = side * 0.5 * wide * across
            lift = Vector((0, 0, fold * 0.5 * wide * across))
            rib.append(at + pitch @ roll @ middle), left.append(at + pitch @ roll @ (middle + out + lift)), right.append(at + pitch @ roll @ (middle - out + lift))
        n = len(outline)
        points = rib + left + right
        faces = []
        for i in range(n - 1):
            faces += [[i, i + 1, n + i + 1, n + i], [i + 1, i, 2 * n + i, 2 * n + i + 1]]
        self.shape(points, faces, colour)

    def twig(self, a, b, thick, thin, colour):
        side = Vector((-(b - a).y, (b - a).x, 0)).normalized()
        up = Vector((0, 0, 1))
        self.shape([a - side * thick, a + up * thick, a + side * thick, b - side * thin, b + up * thin, b + side * thin], [[0, 3, 4, 1], [1, 4, 5, 2]], colour)


BARK = (0.100, 0.075, 0.055)


def green(dice, base, spread=0.22):
    k, warm = 1 + dice.uniform(-spread, spread), dice.uniform(-0.12, 0.16)
    return tuple(max(c * k * (1 + w * warm), 0.0) for c, w in zip(base, (1.6, 0.4, -0.8)))


def leafy(dice, base, size, slim, count):
    """A bough with leaves: a twig with others to either side, which bear leaves in two rows."""
    sheet = Sheet()
    root, tip = Vector((0.5, 0.0, 0)), Vector((0.5, 0.80, 0))
    sheet.twig(root, tip, 0.008, 0.003, BARK)
    ends = [(root.lerp(tip, 0.55), tip)]
    for i in range(9):
        t = 0.10 + 0.085 * i
        start = root.lerp(tip, t)
        angle = (0.95 - 0.35 * t) * (1 if i % 2 else -1) + dice.uniform(-0.15, 0.15)
        reach = (0.46 - 0.24 * t) * dice.uniform(0.85, 1.1)
        end = start + Vector((math.sin(angle), math.cos(angle), 0)) * reach + Vector((0, 0, dice.uniform(-0.08, 0.05)))
        sheet.twig(start, end, 0.004, 0.0015, BARK)
        ends.append((start, end))
    for start, end in ends:
        way = (end - start).normalized()
        n = max(4, round(count * (end - start).length))
        for i in range(n):
            t = 0.15 + 0.85 * i / (n - 1)
            at = start.lerp(end, t) + Vector((0, 0, dice.uniform(-0.03, 0.05)))
            turn = (1 if i % 2 else -1) * dice.uniform(0.55, 1.15) * (1 if i < n - 1 else 0.1)
            out = Vector((way.x * math.cos(turn) - way.y * math.sin(turn), way.x * math.sin(turn) + way.y * math.cos(turn), 0))
            length = size * dice.uniform(0.75, 1.15)
            sheet.leaf(at, out, length, length * slim, green(dice, base), dice)
    return sheet


def needles(dice, base):
    """A spray of spruce: a twig with side twigs that point forwards, all of them covered in needles."""
    sheet = Sheet()
    root, tip = Vector((0.5, 0.0, 0)), Vector((0.5, 0.97, 0))
    twigs = [(root, tip, 0.009)]
    for i in range(26):
        t = 0.03 + 0.036 * i
        start, side = root.lerp(tip, t), 1 if i % 2 else -1
        reach = 0.47 * (1 - 0.86 * t) * min(1.0, 0.55 + 3 * t) * dice.uniform(0.82, 1.08)
        angle = side * dice.uniform(0.85, 1.05)
        end = start + Vector((math.sin(angle), math.cos(angle), 0)) * reach + Vector((0, 0, dice.uniform(-0.10, 0.02)))
        twigs.append((start, end, 0.005))
        for j in range(1, 4):  # and those of the second order
            begin, length = start.lerp(end, 0.24 * j), 0.34 * reach * (1.15 - 0.24 * j)
            for s in (-1, 1):
                a = angle + s * 0.8
                twigs.append((begin, begin + Vector((math.sin(a), math.cos(a), dice.uniform(-0.2, 0.05))) * length, 0.003))
    for start, end, thick in twigs:
        sheet.twig(start, end, thick, 0.3 * thick, BARK)
        way, long = (end - start).normalized(), (end - start).length
        for i in range(int(long / 0.0028)):
            at = start + way * long * (i + dice.random()) * 0.0028 / long
            turn = (1 if i % 2 else -1) * dice.uniform(0.35, 1.15)
            out = Vector((way.x * math.cos(turn) - way.y * math.sin(turn), way.x * math.sin(turn) + way.y * math.cos(turn), dice.uniform(-0.3, 0.6)))
            length, side = dice.uniform(0.018, 0.028), Vector((-out.y, out.x, 0)).normalized() * 0.0031
            lift = Vector((0, 0, 0.004))
            sheet.shape([at - side + lift, at + side + lift, at + out * length + lift], [[0, 1, 2]], green(dice, base, 0.3))
    return sheet


def tuft(dice, base):
    """The end of a pine bough in a tall cell: long needles that stand out from it."""
    sheet = Sheet()
    root = Vector((0.5, 0.0, 0))
    stems = [(root, Vector((0.5, 1.75, 0)))]
    for i in range(12):
        t, side = 0.10 + 0.07 * i, 1 if i % 2 else -1
        start = stems[0][0].lerp(stems[0][1], t)
        stems.append((start, start + Vector((side * dice.uniform(0.18, 0.34) * (1.1 - 0.5 * t), dice.uniform(0.22, 0.34), dice.uniform(-0.05, 0.1)))))
    for start, end in stems:
        sheet.twig(start, end, 0.011, 0.005, BARK)
        way, long = (end - start).normalized(), (end - start).length
        for i in range(int(long / 0.0015)):
            at = start + way * long * dice.random()
            turn = dice.uniform(-1.25, 1.25)
            out = Vector((way.x * math.cos(turn) - way.y * math.sin(turn), way.x * math.sin(turn) + way.y * math.cos(turn), dice.uniform(-0.3, 0.7)))
            length, side = dice.uniform(0.09, 0.15), Vector((-out.y, out.x, 0)).normalized() * 0.0043
            sheet.shape([at - side, at + side, at + out * length], [[0, 1, 2]], green(dice, base, 0.3))
    return sheet


def frond(dice, base):
    """The leaf of a palm in a tall cell: a rib with narrow leaves along both sides."""
    sheet = Sheet()
    sheet.twig(Vector((0.5, 0, 0)), Vector((0.5, 1.9, 0)), 0.022, 0.006, (0.16, 0.17, 0.07))
    for i in range(86):
        t = 0.10 + 0.88 * i / 86
        for side in (-1, 1):
            at = Vector((0.5, 1.9 * t + dice.uniform(-0.01, 0.01), 0.01))
            reach = 0.50 * math.sin(math.pi * min(1.0, 0.18 + 0.86 * t)) ** 0.6 * dice.uniform(0.88, 1.0)
            angle = side * (1.15 - 0.65 * t + dice.uniform(-0.08, 0.08))
            out = Vector((math.sin(angle), math.cos(angle), dice.uniform(-0.35, 0.1)))
            across = Vector((-out.y, out.x, 0)).normalized() * 0.011
            middle = at + out * reach * 0.5
            c = green(dice, base, 0.2)
            sheet.shape([at - across * 0.6, at + across * 0.6, middle + across, middle - across, at + out * reach], [[0, 1, 2, 3], [3, 2, 4]], c)
    return sheet


def paint():
    """Lays all sheets out in one picture and takes it twice: the colours, and which way each leaf faces."""
    dice = random.Random(4)
    sheets = {
        "broad": leafy(dice, (0.052, 0.092, 0.026), 0.105, 0.62, 46),
        "light": leafy(dice, (0.070, 0.112, 0.034), 0.078, 0.70, 54),
        "spruce": needles(dice, (0.026, 0.050, 0.026)),
        "tuft": tuft(dice, (0.040, 0.062, 0.032)),
        "frond": frond(dice, (0.055, 0.088, 0.026)),
    }
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    points, faces, colours = [], [], []
    for name, sheet in sheets.items():
        left, low, wide, _ = CELLS[name]
        first = len(points)
        inset = 0.985  # so that nothing of one gets into another when it is seen from far away
        points += [((left + wide * (0.5 + inset * (p.x - 0.5))) * 2 - 1, (low + wide * inset * p.y) * 2 - 1, p.z * wide) for p in sheet.points]
        faces += [[first + i for i in f] for f in sheet.faces]
        colours += sheet.colours
    mesh = bpy.data.meshes.new("Sheet")
    mesh.from_pydata(points, [], faces)
    tint = mesh.attributes.new("Tint", "FLOAT_COLOR", "FACE")
    for i, c in enumerate(colours):
        tint.data[i].color = (*c, 1)
    scene.collection.objects.link(bpy.data.objects.new("Sheet", mesh))
    eye = bpy.data.objects.new("Eye", bpy.data.cameras.new("Eye"))
    eye.data.type, eye.data.ortho_scale, eye.location = "ORTHO", 2, (0, 0, 5)
    scene.collection.objects.link(eye)
    scene.camera = eye
    scene.render.engine = "CYCLES"
    scene.cycles.device, scene.cycles.samples, scene.cycles.use_denoising = "CPU", 24, False
    scene.cycles.max_bounces = 0
    scene.render.threads_mode, scene.render.threads = "FIXED", 6
    scene.render.resolution_x = scene.render.resolution_y = SIDE
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    for what in ("Leaves", "Facing"):
        stuff = bpy.data.materials.new(what)
        stuff.use_nodes = True
        tree = stuff.node_tree
        tree.nodes.clear()
        glow, end = tree.nodes.new("ShaderNodeEmission"), tree.nodes.new("ShaderNodeOutputMaterial")
        tree.links.new(glow.outputs[0], end.inputs[0])
        if what == "Leaves":
            source = tree.nodes.new("ShaderNodeAttribute")
            source.attribute_name = "Tint"
            tree.links.new(source.outputs["Color"], glow.inputs["Color"])
        else:
            # Towards the eye on both sides, with y down as Unreal has it.
            shape, half, more = tree.nodes.new("ShaderNodeNewGeometry"), tree.nodes.new("ShaderNodeVectorMath"), tree.nodes.new("ShaderNodeVectorMath")
            half.operation, half.inputs[1].default_value = "MULTIPLY", (0.5, -0.5, 0.5)
            more.operation, more.inputs[1].default_value = "ADD", (0.5, 0.5, 0.5)
            tree.links.new(shape.outputs["Normal"], half.inputs[0]), tree.links.new(half.outputs[0], more.inputs[0]), tree.links.new(more.outputs[0], glow.inputs["Color"])
        mesh.materials.clear()
        mesh.materials.append(stuff)
        scene.view_settings.view_transform = "Standard" if what == "Leaves" else "Raw"
        scene.render.filepath = str(OUT / f"{what}.png")
        bpy.ops.render.render(write_still=True)
        fill(OUT / f"{what}.png", None if what == "Leaves" else (0.5, 0.5, 1.0))


def fill(path, colour):
    """Between the leaves, where nothing is seen, the picture gets the mean colour of each cell. From far away black would come through."""
    picture = bpy.data.images.load(str(path))
    picture.colorspace_settings.name = "Non-Color"
    pixels = np.empty(SIDE * SIDE * 4, dtype=np.float32)
    picture.pixels.foreach_get(pixels)
    pixels = pixels.reshape(SIDE, SIDE, 4)
    for left, low, wide, high in CELLS.values():
        cell = pixels[round(low * SIDE) : round((low + high) * SIDE), round(left * SIDE) : round((left + wide) * SIDE)]
        there = cell[..., 3] > 0.5
        cell[..., :3][~there] = colour or cell[..., :3][there].mean(axis=0)
    if colour:
        pixels[..., 3] = 1
    picture.pixels.foreach_set(pixels.ravel())
    picture.filepath_raw, picture.file_format = str(path), "PNG"
    picture.save()


# ---- The trees -----------------------------------------------------------------------------------------------


class Tree:
    def __init__(self, seed):
        self.dice = random.Random(seed)
        self.at, self.parent = [], []  # the points of the boughs
        self.cards = []  # where a twig starts, which way it goes, which way it faces, its length and the cell of the picture

    def add(self, at, parent):
        self.at.append(Vector(at)), self.parent.append(parent)
        return len(self.at) - 1

    def grow(self, light, step, near, far):
        light = [Vector(p) for p in light]
        for _ in range(400):
            if not light:
                break
            tree = KDTree(len(self.at))
            for i, p in enumerate(self.at):
                tree.insert(p, i)
            tree.balance()
            pull, left = {}, []
            for p in light:
                _, i, d = tree.find(p)
                if d < near:
                    continue
                left.append(p)
                if d < far:
                    pull.setdefault(i, Vector()).__iadd__((p - self.at[i]).normalized())
            light, before = left, len(self.at)
            for i, way in pull.items():
                way = (way.normalized() + Vector((self.dice.gauss(0, 0.12), self.dice.gauss(0, 0.12), 0.10 + self.dice.gauss(0, 0.12)))).normalized()
                self.add(self.at[i] + way * step, i)
            if len(self.at) == before:
                break

    def finish(self, thinnest, exponent=2.49):
        n = len(self.at)
        self.children = [0] * n
        for p in self.parent:
            if p >= 0:
                self.children[p] += 1
        fed = [0.0] * n
        for i in range(n - 1, -1, -1):
            fed[i] = fed[i] or thinnest**exponent
            if self.parent[i] >= 0:
                fed[self.parent[i]] += fed[i]
        self.thick = [f ** (1 / exponent) for f in fed]


def crown(dice, count, middle, half, seed, ragged=0.24):
    """Points of light in a crown that is no perfect egg, more of them towards the outside."""
    out = []
    while len(out) < count:
        way = Vector((dice.gauss(0, 1), dice.gauss(0, 1), dice.gauss(0, 1))).normalized()
        edge = 1 + ragged * 1.6 * noise.noise(way * 1.7 + Vector((seed * 7.1, 0, 0))) + 0.10 * noise.noise(way * 4.3 + Vector((0, seed * 3.7, 0)))
        r = dice.random() ** 0.30 * edge
        out.append(middle + Vector((way.x * half.x, way.y * half.y, way.z * half.z)) * r)
    return out


def broadleaf(seed, tall, wide, foot, cell, size, light=900):
    tree = Tree(seed)
    dice = tree.dice
    middle, half = Vector((0, 0, tall * (foot + (1 - foot) * 0.52))), Vector((wide * tall, wide * tall, tall * (1 - foot) * 0.48))
    last, lean = tree.add((0, 0, 0), -1), Vector((dice.gauss(0, 0.05), dice.gauss(0, 0.05), 0))
    step = 0.030 * tall
    while tree.at[last].z < foot * tall:
        last = tree.add(tree.at[last] + (Vector((0, 0, 1)) + lean).normalized() * step, last)
    tree.grow(crown(dice, light, middle, half, seed), step, 1.7 * step, 9 * step)
    tree.finish(0.0011 * tall)
    for i in range(len(tree.at)):
        if tree.thick[i] > 0.0032 * tall or tree.at[i].z < foot * tall:
            continue
        way = (tree.at[i] - tree.at[tree.parent[i]]).normalized()
        out = (tree.at[i] - middle).normalized()
        for _ in range(3 if tree.children[i] == 0 else 1):
            aim = (way + 0.5 * out + 0.75 * Vector((dice.gauss(0, 1), dice.gauss(0, 1), dice.gauss(0, 1))).normalized()).normalized()
            face = (out + Vector((0, 0, 0.6)) + 0.9 * Vector((dice.gauss(0, 1), dice.gauss(0, 1), dice.gauss(0, 1))).normalized()).normalized()
            tree.cards.append((tree.at[i] - aim * 0.10 * size, aim, face, size * dice.uniform(0.8, 1.2), cell))
    tree.middle, tree.half = middle, half
    return tree


def pine(seed, tall):
    tree = broadleaf(seed, tall, 0.21, 0.50, "tuft", 1.7, 760)
    # They grow in flat clouds, with the tufts upwards.
    for k, (at, way, face, size, cell) in enumerate(tree.cards):
        way = (way + Vector((0, 0, 0.55))).normalized()
        tree.cards[k] = (at, way, face, size, cell)
    return tree


def spruce(seed, tall, wide=0.17):
    tree = Tree(seed)
    dice = tree.dice
    stem, steps = [tree.add((0, 0, 0), -1)], 44
    for i in range(1, steps + 1):
        stem.append(tree.add((0.02 * dice.gauss(0, 1), 0.02 * dice.gauss(0, 1), tall * i / steps), stem[-1]))
    whorls = 40
    for w in range(whorls):
        up = 0.06 + 0.92 * (w / whorls) ** 0.94
        reach = wide * tall * (1.04 - up) ** 0.82
        for b in range(6 if up < 0.8 else 5):
            angle = w * 2.4 + b * 2 * math.pi / 6 + dice.uniform(-0.3, 0.3)
            long = reach * dice.uniform(0.72, 1.14)
            out = Vector((math.cos(angle), math.sin(angle), 0))
            # Down, and up again at the tip. Those near the top stand up.
            droop = 0.42 * (1 - up) - 0.42 * up * up
            start = tree.at[stem[min(round(up * steps), steps)]].copy()
            start.z = up * tall + dice.uniform(-0.2, 0.2)
            before, points = stem[min(round(up * steps), steps)], []
            for s in range(1, 4):
                t = s / 3
                p = start + out * long * t - Vector((0, 0, long * (droop * t - 0.22 * t * t)))
                before = tree.add(p, before)
                points.append(p)
            side = Vector((-out.y, out.x, 0))
            pieces = max(1, round(long / 0.95))
            for s in range(pieces):
                a = start.lerp(points[-1], s / pieces) + Vector((0, 0, -0.5 * droop * long * math.sin(math.pi * s / pieces) * 0.4))
                aim = (points[-1] - start).normalized()
                size = max(1.05, long / pieces * 1.55) * dice.uniform(0.9, 1.15) * (1.0 if up < 0.75 else 0.75)
                for turn in ((-0.5, 0.5) if s < pieces - 1 or pieces == 1 else (0.0,)):
                    way = (aim + side * turn * 1.1 - Vector((0, 0, 0.12))).normalized()
                    face = (Vector((0, 0, 1)) + 0.45 * out + side * dice.uniform(-0.45, 0.45)).normalized()
                    tree.cards.append((a, way, face, size, "spruce"))
                # Side twigs hang down from the boughs like curtains, which is what one sees of a spruce from the side.
                for turn in (-0.8, 0.8):
                    way = (0.55 * aim + side * turn * 0.5 - Vector((0, 0, 0.75 - 0.5 * up))).normalized()
                    face = (side * turn + 0.8 * out * dice.uniform(-0.4, 1.0) + Vector((0, 0, 0.35))).normalized()
                    tree.cards.append((a + aim * 0.3 * size, way, face, 0.92 * size, "spruce"))
    for turn in range(3):
        tree.cards.append((Vector((0, 0, tall * 0.965)), Vector((0.05, 0, 1)).normalized(), Vector((math.cos(turn * 2.1), math.sin(turn * 2.1), 0)), 0.9, "spruce"))
    tree.finish(0.0011 * tall)
    for i, s in enumerate(stem):
        tree.thick[s] = 0.0105 * tall * (1.03 - i / steps)
    tree.middle, tree.half = Vector((0, 0, 0.42 * tall)), Vector((wide * tall, wide * tall, 0.6 * tall))
    return tree


def palm(seed, tall):
    tree = Tree(seed)
    dice = tree.dice
    last, steps = tree.add((0, 0, 0), -1), 14
    for i in range(1, steps + 1):
        t = i / steps
        last = tree.add((0.10 * tall * t * t, 0.02 * tall * math.sin(3 * t), 0.80 * tall * t), last)
    top = tree.at[last]
    tree.finish(0.016 * tall)
    tree.thick = [0.0155 * tall * (1.35 - 0.5 * min(1.0, 6 * i / steps) + 0.1 * (i == steps)) for i in range(steps + 1)]
    tree.fronds = []
    for i in range(26):
        angle, rise = i * 2.39996, 1.15 - 1.75 * (i / 26) + dice.uniform(-0.12, 0.12)
        tree.fronds.append((top, Vector((math.cos(angle), math.sin(angle), 0)), rise, 0.34 * tall * dice.uniform(0.88, 1.1)))
    tree.middle, tree.half = top + Vector((0, 0, -0.02 * tall)), Vector((0.32 * tall, 0.32 * tall, 0.24 * tall))
    return tree


# ---- The files -----------------------------------------------------------------------------------------------


class Mesh:
    def __init__(self):
        self.points, self.normals, self.places, self.colours, self.faces = [], [], [], [], []

    def put(self, at, normal, place, colour):
        self.points.append(at), self.normals.append(normal), self.places.append(place), self.colours.append(colour)
        return len(self.points) - 1


def wood(tree, mesh, least, sides, skip):
    """The boughs that are at least so thick, each as a tube from fork to fork."""
    follow = {}
    for i, p in enumerate(tree.parent):
        if p >= 0 and (p not in follow or tree.thick[i] > tree.thick[follow[p]]):
            follow[p] = i
    starts = [i for i, p in enumerate(tree.parent) if p < 0 or follow[p] != i]
    for first in starts:
        line = [first] if tree.parent[first] < 0 else [tree.parent[first], first]
        while line[-1] in follow:
            line.append(follow[line[-1]])
        while len(line) > 1 and tree.thick[line[-1]] < least:
            line.pop()
        if len(line) < 2:
            continue
        line = [i for k, i in enumerate(line) if k % skip == 0 or k == len(line) - 1]
        around = sides if tree.thick[line[1]] > 0.35 * max(tree.thick) else max(3, sides - 3)
        ring, along, last = [], 0.0, None
        for k, i in enumerate(line):
            p = tree.at[i]
            way = (tree.at[line[min(k + 1, len(line) - 1)]] - tree.at[line[max(k - 1, 0)]]).normalized()
            side = way.cross(Vector((0.3, 1, 0.1))).normalized()
            over = way.cross(side)
            r = tree.thick[i] if k or tree.parent[first] < 0 else min(tree.thick[i], 1.15 * tree.thick[line[1]])
            if tree.parent[i] < 0:
                r *= 1.55  # where it stands in the ground
            along += (p - last).length if last else 0
            last = p
            now = []
            for s in range(around + 1):
                a = 2 * math.pi * s / around
                out = side * math.cos(a) + over * math.sin(a)
                at = p + out * r
                now.append(mesh.put(Vector((at.x, at.y, max(at.z, -0.3))) - (Vector((0, 0, 0.5)) if tree.parent[i] < 0 else Vector()), out, (s / around, along), (0.7 if tree.at[i].z < tree.middle.z else 0.5, 0.5, 1)))
            if ring:
                for s in range(around):
                    mesh.faces.append((ring[s], ring[s + 1], now[s + 1], now[s]))
            ring = now


def leaves(tree, mesh, share, larger, sky, flat, back=0.0):
    """The twigs, each a piece of the picture folded along the middle. Further away there are fewer and larger ones, which start further back,
    so that the crown does not grow with them."""
    dice = random.Random(9)
    for k, (at, way, face, size, cell) in enumerate(tree.cards):
        if dice.random() > share:
            continue
        left, low, wide, high = CELLS[cell]
        size *= larger
        at = at - way * back * size
        side = way.cross(face).normalized()
        up = side.cross(way).normalized()
        across = 0.5 * size * wide / high
        # The light falls on the crown as a whole, and only a little on each twig by itself.
        own, light = dice.random(), sky[k]
        fold = 0.10 * size
        if flat:
            n = lambda p: ((p - tree.middle).normalized() + Vector((0, 0, 0.25))).normalized()
            corners = [(at + side * (2 * u - 1) * across + way * v * size, (left + wide * u, low + high * v)) for u, v in ((0, 0), (1, 0), (1, 1), (0, 1))]
            mesh.faces.append([mesh.put(p, n(p), place, (light, own, 0)) for p, place in corners])
            continue
        ids = []
        for u, v in ((0, 0), (0.5, 0), (1, 0), (0, 1), (0.5, 1), (1, 1)):
            p = at + side * (2 * u - 1) * across + way * v * size + up * (fold if u == 0.5 else 0.0) - Vector((0, 0, 0.14 * size * v * v))
            whole = Vector((p.x - tree.middle.x, p.y - tree.middle.y, p.z - tree.middle.z))
            whole = Vector((whole.x / tree.half.x, whole.y / tree.half.y, whole.z / tree.half.z)).normalized()
            n = (whole + 0.45 * up * (1 if up.dot(whole) > 0 else -1) + Vector((0, 0, 0.25))).normalized()
            ids.append(mesh.put(p, n, (left + wide * u, low + high * v), (light, own, 0)))
        mesh.faces += [(ids[0], ids[1], ids[4], ids[3]), (ids[1], ids[2], ids[5], ids[4])]


def fronds(tree, mesh, share, pieces):
    left, low, wide, high = CELLS["frond"]
    for k, (top, out, rise, long) in enumerate(tree.fronds):
        if k % round(1 / share):
            continue
        side, before = Vector((-out.y, out.x, 0)), None
        at, angle = top.copy(), rise
        for s in range(pieces + 1):
            t = s / pieces
            way = out * math.cos(angle) + Vector((0, 0, math.sin(angle)))
            normal = (out * -math.sin(angle) + Vector((0, 0, math.cos(angle)))).normalized()
            now = [mesh.put(at + side * u * 0.25 * long - normal * abs(u) * 0.09 * long, (normal + 0.5 * side * u).normalized(), (left + wide * (0.5 + 0.5 * u), low + high * t), (0.65 + 0.35 * t, (k * 0.618) % 1, 0)) for u in (-1, 0, 1)]
            if before:
                mesh.faces += [(before[0], before[1], now[1], now[0]), (before[1], before[2], now[2], now[1])]
            before = now
            at, angle = at + way * long / pieces, angle - (0.35 + 1.5 * t) * 1.5 / pieces


def seen(tree):
    """How much of the sky each twig sees between the others, from 0 to 1."""
    if not tree.cards:
        return []
    points, faces = [], []
    for at, way, face, size, _ in tree.cards:
        side, first = way.cross(face).normalized(), len(points)
        points += [at - side * 0.36 * size, at + side * 0.36 * size, at + way * 0.85 * size + side * 0.36 * size, at + way * 0.85 * size - side * 0.36 * size]
        faces.append((first, first + 1, first + 2, first + 3))
    bvh, dice, out = BVHTree.FromPolygons(points, faces), random.Random(2), []
    for at, way, _, size, _ in tree.cards:
        total, rays = 0.0, 20
        for _ in range(rays):
            to = Vector((dice.gauss(0, 1), dice.gauss(0, 1), abs(dice.gauss(0, 1)))).normalized()
            start, light = at + way * 0.45 * size + to * 0.3 * size, 1.0
            for _ in range(6):
                hit = bvh.ray_cast(start, to)
                if hit[0] is None:
                    break
                light *= 0.62  # what one twig lets through
                start = hit[0] + to * 0.05
            total += light
        out.append(total / rays)
    most = sorted(out)[int(0.95 * len(out))]
    return [min(1.0, o / most) for o in out]


def write(name, level, mesh):
    """A binary glTF file. Unreal swaps its last two axes and makes centimetres of the metres."""
    corners = [c for f in mesh.faces for i in range(1, len(f) - 1) for c in (f[0], f[i], f[i + 1])]
    given = {
        "POSITION": ("VEC3", [(p.x, p.z, p.y) for p in mesh.points]),
        "NORMAL": ("VEC3", [(n.x, n.z, n.y) for n in (n.normalized() for n in mesh.normals)]),
        "TEXCOORD_0": ("VEC2", [(u, 1 - v) for u, v in mesh.places]),
        "TEXCOORD_1": ("VEC2", [(sky, own + 2 * wooden) for sky, own, wooden in mesh.colours]),
    }
    data, views, accessors = b"", [], []
    for kind, rows in given.values():
        raw = struct.pack(f"<{len(rows) * len(rows[0])}f", *(x for row in rows for x in row))
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(raw), "target": 34962})
        accessors.append({"bufferView": len(views) - 1, "componentType": 5126, "count": len(rows), "type": kind})
        data += raw
    accessors[0] |= {"min": [min(c) for c in zip(*given["POSITION"][1])], "max": [max(c) for c in zip(*given["POSITION"][1])]}
    raw = struct.pack(f"<{len(corners)}I", *corners)
    views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(raw), "target": 34963})
    accessors.append({"bufferView": len(views) - 1, "componentType": 5125, "count": len(corners), "type": "SCALAR"})
    data += raw
    name = f"{name}_{level}"
    told = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": [{"attributes": {k: i for i, k in enumerate(given)}, "indices": len(given)}]}],
        "buffers": [{"byteLength": len(data)}],
        "bufferViews": views,
        "accessors": accessors,
    }
    text = json.dumps(told).encode()
    text += b" " * (-len(text) % 4)
    (OUT / f"{name}.glb").write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(data)) + struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(data), 0x004E4942) + data)


# For each level: the thinnest bough against the height of the tree, how many sides it has, how many of its points are kept, the share of twigs
# and how much larger they are. The last two have a few flat ones, whatever the tree: FLAT says how many, first for a spruce.
LEVELS = ((0.0024, 8, 1, 1.0, 1.0), (0.0055, 5, 2, 0.45, 1.45), (0.012, 4, 3, 0.17, 2.2), (0.02, 3, 7, 0.0, 3.0), (0.03, 3, 40, 0.0, 4.6))
FLAT = {3: (60, 34), 4: (20, 11)}
TREES = {
    "Round": lambda: broadleaf(3, 12, 0.36, 0.20, "broad", 1.35),
    "Tall": lambda: broadleaf(8, 15, 0.23, 0.18, "light", 1.45),
    "Spreading": lambda: broadleaf(21, 12, 0.46, 0.24, "broad", 1.45, 1000),
    "Spruce": lambda: spruce(5, 18),
    "Pine": lambda: pine(13, 16),
    "Palm": lambda: palm(2, 10),
}

if not ONLY or "Picture" in ONLY:
    paint()
for name, make in TREES.items():
    if ONLY and name not in ONLY:
        continue
    tree = make()
    sky = seen(tree)
    counts = []
    for level, (least, sides, skip, share, larger) in enumerate(LEVELS):
        mesh = Mesh()
        wood(tree, mesh, least * max(p.z for p in tree.at), sides, skip)
        if name == "Palm":
            fronds(tree, mesh, (1, 1, 0.5, 0.5, 0.34)[level], (6, 4, 3, 2, 1)[level])
        else:
            few = FLAT.get(level)
            leaves(tree, mesh, few[name != "Spruce"] / len(tree.cards) if few else share, larger, sky, bool(few), 0.3 if level == 4 else 0.0)
        write(name, level, mesh)
        counts.append(sum(len(f) - 2 for f in mesh.faces))
    print(f"TREE {name}: {len(tree.cards)} twigs, triangles {counts}")
