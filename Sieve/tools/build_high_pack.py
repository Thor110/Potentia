#!/usr/bin/env python3
"""Writes the high detail pack, data/packs/high (IDEAS 19.312): models and textures drawn in place of
those in data/meshes when Detail is `high` and Wireframe is off.

    python3 tools/build_high_pack.py [FOLDER | --zip FILE.zip]

(--zip: the pack as a download of its own too, to unpack into a folder of Sieve's.)

Everything in it is worked out here from numbers: no picture or model is taken from anywhere. Each model
keeps the measurements of the one it replaces (tools/build_mesh_templates.py, client/world.hpp), so the
shelves, the doors, the items' pictures and what your dimension knocks against stay as they are.

The corridor's light is painted into its textures: two lamps to a tile, how squarely each point faces
them and how far off they are, and the dimness of corners. The programs then only darken what is seen at a
slant and fade what is far, as they do for every model.

Another pack is a folder like this one: pack.ini, and meshes/ with any of the files data/meshes may
hold, their .mtl files naming textures (map_Kd) beside them. What a pack lacks is drawn as before.
"""
import math
import os
import struct
import sys
import zipfile
import zlib

OUT = sys.argv[1] if len(sys.argv) == 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "packs", "high")

# client/world.hpp
W, H, TILE = 2.0, 3.0, 8.0
CASE_FRONT, SHELF_END = 1.65, 6.0
DOOR0, DOOR1, DOOR_TOP = 6.4, 7.6, 2.2
ROWS, ROW_TOP, ROW_HEIGHT = 4, 2.65, 0.55
CASE_TOP = ROW_TOP + 0.2


# ---- textures

def hash2(x, y, s):
    h = (x * 374761393 + y * 668265263 + s * 2147483647) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def noise(x, y, wx, wy, s):
    """Smooth noise in 0..1 that repeats every wx, wy."""
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    x0, x1, y0, y1 = ix % wx, (ix + 1) % wx, iy % wy, (iy + 1) % wy
    a, b = hash2(x0, y0, s), hash2(x1, y0, s)
    c, d = hash2(x0, y1, s), hash2(x1, y1, s)
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy


def write_png(name, w, h, at):
    """`at(x, y)` gives the red, green and blue (0..1) of the pixel x across, y down."""
    rows, last = [], bytes(3 * w)
    for y in range(h):
        row = bytearray()
        for x in range(w):
            for c in at(x, y):
                row.append(max(0, min(255, int(c * 255 + 0.5))))
        rows.append(b"\x02" + bytes((a - b) & 255 for a, b in zip(row, last)))
        last = row
    chunk = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
    for folder in sorted(NEEDED[name]):
        with open(os.path.join(OUT, "meshes", folder, name), "wb") as f:
            f.write(data)


def lit(p, n):
    """The light at a point of the corridor, its surface facing n: red, green, blue."""
    lamp = 0.0
    for k in range(-2, 4):
        d = (0 - p[0], 2.92 - p[1], 2.0 + 4.0 * k - p[2])
        r2 = d[0] ** 2 + d[1] ** 2 + d[2] ** 2 + 0.02
        r = math.sqrt(r2)
        face = max(0.0, (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / r)
        lamp += 2.6 * face * (0.25 + 0.75 * max(0.0, d[1] / r)) / (1 + 0.8 * r2)
    dim = 1.0
    for gap in ((W - abs(p[0])) if n[0] == 0 else 9, p[1] if n[1] == 0 else 9, (H - p[1]) if n[1] == 0 else 9):
        dim *= 1 - 0.45 * math.exp(-max(gap, 0) / 0.16)
    return tuple(dim * (0.30 * a + lamp * b) for a, b in ((0.86, 1.0), (0.93, 0.90), (1.0, 0.74)))


def times(c, l):
    return tuple(a * b for a, b in zip(c, l))


def grain(u, v, s, wu=8, wv=64):
    """Wood, its grain along u, repeating every 1 of u and v: about 0.75 to 1.1."""
    warp = noise(u * wu, v * wv / 4, wu, wv // 4, s) * 2.2
    line = noise(u * wu, v * wv + warp, wu, wv, s + 1)
    fine = noise(u * wu * 2, v * wv * 4, wu * 2, wv * 4, s + 2)
    return 0.78 + 0.22 * line + 0.10 * fine


OAK, WALNUT = (0.56, 0.38, 0.22), (0.42, 0.27, 0.16)


def floor_pixel(x, y):
    px = 128.0
    u, z = (x + 0.5) / px, TILE - (y + 0.5) / px
    board = int(u / 0.16)
    off = hash2(board, 7, 3) * 2.0
    k = int((z + off) / 2.0) % 4
    along = ((z + off) / 2.0) % 1.0
    across = (u / 0.16) % 1.0
    tone = 0.80 + 0.32 * hash2(board, k, 5)
    c = tone * grain(along, across * 0.12 + hash2(board, k, 9), 11 + board * 4 + k, 4, 64)
    if across < 0.03 or across > 0.97 or along < 0.004:
        c *= 0.45
    base = tuple(a * c for a in OAK)
    # A runner down the middle, with a border.
    d = abs(u - W)
    if d < 0.62:
        weave = 0.88 + 0.12 * ((x + y) % 2) - 0.10 * noise(u * 9, z * 9, 36, 72, 77)
        base = (0.33 * weave, 0.07 * weave, 0.09 * weave)
        if 0.52 < d < 0.55 or 0.575 < d < 0.585:
            base = (0.62 * weave, 0.47 * weave, 0.22 * weave)
        if d < 0.42:
            q = (abs(((z * 2) % 1.0) - 0.5) + abs(((u * 2) % 1.0) - 0.5))
            if abs(q - 0.34) < 0.03:
                base = (0.46 * weave, 0.16 * weave, 0.13 * weave)
    elif d < 0.65:
        base = tuple(a * 0.6 for a in base)
    return times(base, lit((u - W, 0.0, z), (0, 1, 0)))


def ceiling_pixel(x, y):
    u, z = (x + 0.5) / 64 - W, TILE - (y + 0.5) / 64
    c = 0.62 + 0.05 * noise(u * 16, z * 16, 64, 128, 40)
    # (a lamp gives its own ceiling no light directly: what comes back from the floor and walls)
    near = min(abs((z - 2) % 4), 4 - abs((z - 2) % 4))
    back = 0.42 + 0.25 * math.exp(-(u * u + near * near) / 1.2)
    back *= 1 - 0.4 * math.exp(-(W - abs(u)) / 0.16)
    return (c * back, c * back * 0.95, c * back * 0.86)


def wall_pixel(x, y):
    z, h = (x + 0.5) / 128, H - (y + 0.5) / 128
    if h < 0.95:
        # Panels, their edges lit from above: a moulding round each.
        c = 0.92 * grain(z / 8 * 4 % 1.0, h * 0.8, 60)
        a, b = (z % 0.8) / 0.8 - 0.5, (h - 0.12) / 0.74 - 0.5
        d = max(abs(a) - 0.38, abs(b) - 0.40)
        if abs(d) < 0.018:
            c *= 1.25 if (b < 0) == (d < 0) else 0.62
        base = tuple(v * c for v in WALNUT)
    elif h < 1.0:
        c = (1.1 if h > 0.985 else 0.95 if h > 0.965 else 0.65) * grain(z % 1.0, h, 61)
        base = tuple(v * c for v in WALNUT)
    else:
        c = 0.93 + 0.07 * noise(z * 16, h * 16, 128, 48, 62) - 0.05 * noise(z * 3, h * 3, 24, 9, 63)
        stripe = 0.94 if int(z / 0.1) % 2 else 1.0
        base = (0.50 * c * stripe, 0.53 * c * stripe, 0.47 * c * stripe)
    return times(base, lit((-W, h, z), (1, 0, 0)))


def wood_pixel(tint, seed, n):
    def at(x, y):
        c = grain((x + 0.5) / n, (y + 0.5) / n, seed)
        return tuple(a * c for a in tint)
    return at


def back_pixel(x, y):
    """The case's back: each row's space darker towards its corners and under the board above it."""
    z, h = (x + 0.5) / 512 * SHELF_END, CASE_TOP * (1 - (y + 0.5) / 256)
    r = (ROW_TOP - h) % ROW_HEIGHT
    c = 0.75 * grain((h * 0.9) % 1.0, z / 6, 90) * (0.45 + 0.55 * min(1.0, r / 0.35)) * (1 - 0.4 * math.exp(-min(z, SHELF_END - z) / 0.1))
    if z % 0.75 < 0.015:
        c *= 0.5
    return tuple(a * c for a in WALNUT)


def leather_pixel(tint, seed):
    def at(x, y):
        a = noise(x / 3, y / 3, 43, 43, seed) - noise((x + 1.5) / 3, (y - 1.5) / 3, 43, 43, seed)
        c = 0.92 + 0.28 * a + 0.08 * noise(x / 16, y / 16, 8, 8, seed + 1)
        return tuple(t * c for t in tint)
    return at


def leaves_pixel(x, y):
    """The edges of a block of paper, the leaves lying across the picture."""
    c = 0.80 + 0.20 * hash2(x, 0, 120) - 0.06 * noise(x / 4, y / 16, 16, 4, 121)
    return (0.93 * c, 0.90 * c, 0.80 * c)


def disc_pixel(x, y):
    a, b = (x + 0.5) / 128 - 1, (y + 0.5) / 128 - 1
    r = math.hypot(a, b)
    if r < 0.035:
        return (0.02, 0.02, 0.02)
    if r < 0.36:
        c = 0.9 if abs(r - 0.32) > 0.012 else 0.5
        return (0.72 * c, 0.30 * c, 0.14 * c)
    shine = abs(math.sin(2 * math.atan2(b, a) + 0.6)) ** 6
    groove = 0.75 + 0.25 * hash2(int(r * 128), 0, 130)
    c = 0.06 * groove + 0.20 * shine * groove
    return (c, c, c * 1.06)


def crate_pixel(x, y):
    u, v = (x + 0.5) / 256, (y + 0.5) / 256
    plank = int(v * 5)
    c = (0.8 + 0.25 * hash2(plank, 1, 140)) * grain(u, (v * 0.3 + plank * 0.37) % 1.0, 141 + plank, 4, 64)
    if (v * 5) % 1.0 < 0.05:
        c *= 0.35
    edge = min(u, 1 - u)
    if edge < 0.12:  # the battens at either end, and their nails
        c = 1.08 * grain(v, edge * 2, 150, 4, 64)
        if edge > 0.112:
            c *= 0.5
        if math.hypot((edge - 0.06) * 256, (((v * 5) % 1.0) - 0.5) * 51) < 3:
            return (0.32, 0.32, 0.34)
    return tuple(a * c for a in (0.62, 0.46, 0.28))


def tape_pixel(x, y):
    c = 0.11 + 0.03 * hash2(x, y, 160) + (0.05 if y % 32 < 2 else 0)
    return (c, c, c * 1.1)


TEXTURES = {
    "floor.png": (512, 1024, floor_pixel), "ceiling.png": (256, 512, ceiling_pixel), "wall.png": (1024, 384, wall_pixel),
    "walnut.png": (256, 256, wood_pixel(WALNUT, 70, 256)), "oak.png": (256, 256, wood_pixel((0.70, 0.55, 0.36), 80, 256)),
    "case-back.png": (512, 256, back_pixel),
    "leather-red.png": (128, 128, leather_pixel((0.46, 0.10, 0.10), 100)), "leather-dark.png": (128, 128, leather_pixel((0.20, 0.17, 0.16), 104)),
    "leaves.png": (64, 64, leaves_pixel), "disc.png": (256, 256, disc_pixel), "crate.png": (256, 256, crate_pixel), "tape.png": (128, 128, tape_pixel),
}
NEEDED = {}  # each texture's folders: beside every .mtl that names it, so any 3D program finds it too


# ---- models

class Model:
    def __init__(self, name):
        self.name, self.v, self.vt, self.parts, self.used = name, [], [], [], []

    def part(self, material):
        self.parts.append((material, []))
        if material not in self.used:
            self.used.append(material)

    def face(self, points, uvs):
        """A face, counter-clockwise from outside."""
        ids = []
        for p, t in zip(points, uvs):
            self.v.append(p), self.vt.append(t)
            ids.append(f"{len(self.v)}/{len(self.vt)}")
        self.parts[-1][1].append("f " + " ".join(ids))

    def quad(self, a, b, c, d, metres=1.0, at=None):
        """a to b is u, a to d is v, a texture to `metres`; or `at`: each corner's own place on it."""
        if at is None:
            u, w = math.dist(a, b) / metres, math.dist(a, d) / metres
            # (each face from its own part of the texture)
            o = hash2(len(self.v), 3, 200), hash2(len(self.v), 5, 201)
            at = [(o[0], o[1]), (o[0] + u, o[1]), (o[0] + u, o[1] + w), (o[0], o[1] + w)]
        self.face((a, b, c, d), at)

    def box(self, x0, x1, y0, y1, z0, z1, metres=1.0, skip=(), whole=False):
        whole_at = [(0, 0), (1, 0), (1, 1), (0, 1)] if whole else None
        sides = {
            "-x": ((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)), "+x": ((x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)),
            "-y": ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)), "+y": ((x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)),
            "-z": ((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)), "+z": ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)),
        }
        for k, q in sides.items():
            if k in skip:
                continue
            if whole or k in ("-y", "+y") or abs(q[1][0] - q[0][0]) + abs(q[1][2] - q[0][2]) >= abs(q[3][1] - q[0][1]):
                self.quad(*q, metres, whole_at)
            else:  # (the grain along the longer way)
                self.quad(q[1], q[2], q[3], q[0], metres)

    def run(self, profile, z0, z1, metres=1.0):
        """A moulding: a line of (x, y) points, its outside to the left as it goes, from z0 to z1."""
        for (xa, ya), (xb, yb) in zip(profile, profile[1:]):
            self.quad((xa, ya, z0), (xb, yb, z0), (xb, yb, z1), (xa, ya, z1), metres, [(0, 0), (0, 0.05), (z1 - z0, 0.05), (z1 - z0, 0)])

    def write(self, about):
        num = lambda x: (f"{x:.5f}".rstrip("0").rstrip(".") or "0").replace("-0", "0") if abs(x) < 1e-6 else f"{x:.5f}".rstrip("0").rstrip(".")
        base = os.path.join(OUT, "meshes", self.name)
        os.makedirs(os.path.dirname(base), exist_ok=True)
        stem = os.path.basename(self.name)
        with open(base + ".obj", "w", newline="\n") as f:
            f.write(f"# Sieve's high detail pack: {about}. Built by tools/build_high_pack.py.\nmtllib {stem}.mtl\n")
            for p in self.v:
                f.write("v " + " ".join(map(num, p)) + "\n")
            for t in self.vt:
                f.write("vt " + " ".join(map(num, t)) + "\n")
            for material, faces in self.parts:
                f.write(f"usemtl {material}\n" + "".join(x + "\n" for x in faces))
        with open(base + ".mtl", "w", newline="\n") as f:
            for m in self.used:
                if m + ".png" in TEXTURES:
                    NEEDED.setdefault(m + ".png", set()).add(os.path.dirname(self.name))
                    f.write(f"newmtl {m}\nKd 0.5 0.5 0.5\nmap_Kd {m}.png\n")
                else:
                    f.write(f"newmtl {m}\nKd {' '.join(map(str, FLAT[m]))}\n")


FLAT = {"door": (0, 0, 0), "lamp": (1.0, 0.96, 0.86), "brass": (0.72, 0.56, 0.28), "band": (0.80, 0.74, 0.55), "paper": (0.93, 0.92, 0.88), "marker_light": (0.92, 0.92, 0.90),
        "marker_dark": (0.05, 0.05, 0.05), "steel": (0.55, 0.57, 0.60)}


def flip(points):
    return tuple(reversed(points))


def wall(m, sx):
    """One wall with its doorway, frame, skirting and cornice. sx: -1 the left, 1 the right."""
    x = sx * W

    def q(z0, z1, y0, y1, xx):
        a = ((xx, y0, z1), (xx, y0, z0), (xx, y1, z0), (xx, y1, z1))
        t = [(z1 / TILE, y0 / H), (z0 / TILE, y0 / H), (z0 / TILE, y1 / H), (z1 / TILE, y1 / H)]
        if sx > 0:
            a, t = flip(a), t[::-1]
        m.face(a, t)

    m.part("wall")
    for z0, z1, y0, y1 in ((0, DOOR0, 0, H), (DOOR1, TILE, 0, H), (DOOR0, DOOR1, DOOR_TOP, H)):
        q(z0, z1, y0, y1, x)
    xd = x + sx * 0.06
    m.part("door")
    q(DOOR0, DOOR1, 0, DOOR_TOP, xd)
    m.part("walnut")
    lo, hi = min(x, xd), max(x, xd)
    m.box(lo, hi, 0, DOOR_TOP, DOOR0 - 0.001, DOOR0, skip=("-x", "+x", "-y", "+y", "-z"))
    m.box(lo, hi, 0, DOOR_TOP, DOOR1, DOOR1 + 0.001, skip=("-x", "+x", "-y", "+y", "+z"))
    m.box(lo, hi, DOOR_TOP, DOOR_TOP + 0.001, DOOR0, DOOR1, skip=("-x", "+x", "-z", "+z", "+y"))
    m.box(lo, hi, -0.001, 0, DOOR0, DOOR1, skip=("-x", "+x", "-z", "+z", "-y"))
    against = ("+x",) if sx > 0 else ("-x",)
    # The frame in two steps, a cap over it.
    for out, a, b in ((0.03, 0.0, 0.10), (0.05, 0.02, 0.07)):
        x0, x1 = sorted((x, x - sx * out))
        m.box(x0, x1, 0, DOOR_TOP + b, DOOR0 - b, DOOR0 - a, skip=against + ("-y",))
        m.box(x0, x1, 0, DOOR_TOP + b, DOOR1 + a, DOOR1 + b, skip=against + ("-y",))
        m.box(x0, x1, DOOR_TOP + a, DOOR_TOP + b, DOOR0 - a, DOOR1 + a, skip=against)
    x0, x1 = sorted((x, x - sx * 0.09))
    m.box(x0, x1, DOOR_TOP + 0.10, DOOR_TOP + 0.13, DOOR0 - 0.14, DOOR1 + 0.14, skip=against)
    # Skirting along what the case leaves, and a cornice all the way.
    s = lambda d, y: (x - sx * d, y)
    skirting = [s(0.022, 0.0), s(0.022, 0.09), s(0.016, 0.105), s(0.010, 0.115), s(0.0, 0.12)]
    steps = [s(0.0, H - 0.14), s(0.015, H - 0.13), s(0.02, H - 0.10), s(0.045, H - 0.06), s(0.085, H - 0.035), s(0.10, H - 0.03), s(0.10, H)]
    for line, spans in ((skirting, ((SHELF_END, DOOR0 - 0.10), (DOOR1 + 0.10, TILE))), (steps, ((0, TILE),))):
        for z0, z1 in spans:
            m.run(line if sx > 0 else line, z0, z1) if sx < 0 else m.run(line[::-1], z0, z1)


def floor_ceiling_lamps(m):
    m.part("floor")
    m.face(((-W, 0, TILE), (W, 0, TILE), (W, 0, 0), (-W, 0, 0)), ((0, 1), (1, 1), (1, 0), (0, 0)))
    m.part("ceiling")
    m.face(((-W, H, 0), (W, H, 0), (W, H, TILE), (-W, H, TILE)), ((0, 0), (1, 0), (1, 1), (0, 1)))
    # Two round lamps, a brass ring about each.
    for z in (2.0, 6.0):
        n = 20
        ring = [(math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n)) for k in range(n)]
        for material, r0, y0, r1, y1 in (("brass", 0.26, H, 0.26, H - 0.05), ("brass", 0.26, H - 0.05, 0.22, H - 0.06), ("lamp", 0.22, H - 0.055, 0.14, H - 0.085), ("lamp", 0.14, H - 0.085, 0.0, H - 0.095)):
            m.part(material)
            for (ca, sa), (cb, sb) in zip(ring, ring[1:] + ring[:1]):
                p = [(r0 * ca, y0, z + r0 * sa), (r0 * cb, y0, z + r0 * sb), (r1 * cb, y1, z + r1 * sb), (r1 * ca, y1, z + r1 * sa)]
                if r1 == 0:
                    p = p[:3]
                m.face(p, [(0, 0)] * len(p))


def hallway():
    m = Model("templates/hallway")
    floor_ceiling_lamps(m)
    wall(m, -1), wall(m, 1)
    m.write("one 8 m tile of corridor")


def edge():
    m = Model("templates/edge")
    floor_ceiling_lamps(m)
    wall(m, -1)
    m.part("walnut")
    m.box(W - 0.10, W - 0.02, 0, 0.90, 0, TILE, skip=("-y",))
    m.box(W - 0.12, W, 0.90, 0.95, 0, TILE)
    m.write("the binary line's tile, its right side open")


def bookshelf():
    m = Model("templates/bookshelf")
    f, b, side = -CASE_FRONT, -W, 0.04
    m.part("case-back")
    m.face(((b + 0.001, 0, SHELF_END), (b + 0.001, 0, 0), (b + 0.001, CASE_TOP, 0), (b + 0.001, CASE_TOP, SHELF_END)), ((1, 0), (0, 0), (0, 1), (1, 1)))
    m.part("walnut")
    # (the side against the wall, for where the case stands free, as in your own dimension)
    m.quad((b, 0, 0), (b, 0, SHELF_END), (b, CASE_TOP, SHELF_END), (b, CASE_TOP, 0))
    for z0, z1 in ((0, side), (SHELF_END - side, SHELF_END)):
        m.box(b, f, 0, CASE_TOP, z0, z1, skip=("-x",))
        # (a fluted post on the front of each side)
        for k in range(3):
            c = z0 + 0.008 + 0.012 * k
            m.box(f, f + 0.006, 0.36, ROW_TOP, c - 0.004, c + 0.004, skip=("-x",))
    for r in range(ROWS + 1):
        y = ROW_TOP - r * ROW_HEIGHT
        top = y + 0.019
        m.quad((b, top, SHELF_END - side), (f - 0.006, top, SHELF_END - side), (f - 0.006, top, side), (b, top, side), at=[(0, 0), (0, 0.35), (5.92, 0.35), (5.92, 0)])
        m.quad((b, y - 0.03, side), (f, y - 0.03, side), (f, y - 0.03, SHELF_END - side), (b, y - 0.03, SHELF_END - side), at=[(0, 0.4), (0, 0.75), (5.92, 0.75), (5.92, 0.4)])
        # (its front edge, rounded)
        m.run([(f, y - 0.03), (f + 0.005, y - 0.024), (f + 0.007, y - 0.012), (f + 0.005, y + 0.006), (f, y + 0.014), (f - 0.006, top)][::-1], side, SHELF_END - side)
    base = ROW_TOP - ROWS * ROW_HEIGHT - 0.03
    m.box(b, f + 0.02, 0, base - 0.08, 0, SHELF_END, skip=("-x", "-y"))
    m.run([(f + 0.02, base - 0.08), (f + 0.014, base - 0.06), (f + 0.004, base - 0.05), (f, base - 0.03), (f, base)][::-1], 0, SHELF_END)
    for k in range(8):  # raised panels along the plinth
        z = 0.10 + k * 0.735
        m.box(f + 0.02, f + 0.027, 0.05, base - 0.13, z, z + 0.655, skip=("-x",))
    m.run([(f, ROW_TOP + 0.02), (f + 0.01, ROW_TOP + 0.05), (f + 0.014, ROW_TOP + 0.10), (f + 0.035, ROW_TOP + 0.145), (f + 0.06, ROW_TOP + 0.165), (f + 0.06, CASE_TOP), (b, CASE_TOP)][::-1], 0, SHELF_END)
    for z, order in ((0, 1), (SHELF_END, -1)):
        p = [(f, ROW_TOP + 0.02, z), (f + 0.014, ROW_TOP + 0.10, z), (f + 0.06, ROW_TOP + 0.165, z), (f + 0.06, CASE_TOP, z), (f, CASE_TOP, z)]
        m.face(p[::order], [(0.1 * k, 0) for k in range(5)][::order])
    m.write("the bookcase on the left wall")


def bevelled(m, material, depth, y0, y1, c=0.004, front=None):
    """An item's body: its flat front at x = 0 (0.28 m wide), its edges there cut back by c, `depth` deep."""
    z = 0.14
    m.part(front or material)
    m.quad((0, y0 + c, z - c), (0, y0 + c, c - z), (0, y1 - c, c - z), (0, y1 - c, z - c), at=[(0, 0), (1, 0), (1, 1), (0, 1)])
    m.part(material)
    f = [(0, y0 + c, z - c), (0, y0 + c, c - z), (0, y1 - c, c - z), (0, y1 - c, z - c)]
    k = [(-c, y0, z), (-c, y0, -z), (-c, y1, -z), (-c, y1, z)]
    for i in range(4):
        j = (i + 1) % 4
        m.quad(k[i], k[j], f[j], f[i], 0.3)
    whole = material == "crate"
    m.box(-depth, -c, y0, y1, -z, z, 0.3, skip=("+x",), whole=whole)


def items():
    # A hardback: boards standing proud of the leaves, a rounded back edge, bands across its spine.
    m = Model("templates/book")
    hw, h, d = 0.14, 0.40, 0.30
    m.part("leather-red")
    m.quad((0, 0.003, hw - 0.004), (0, 0.003, 0.004 - hw), (0, h - 0.003, 0.004 - hw), (0, h - 0.003, hw - 0.004), 0.2)
    for s in (1, -1):
        p = [(0, hw - 0.004), (-0.002, hw - 0.001), (-0.006, hw), (-0.012, hw - 0.002), (-0.018, hw), (-d, hw), (-d, hw - 0.010), (-0.018, hw - 0.010)]
        for (xa, za), (xb, zb) in zip(p, p[1:]):
            a = ((xa, 0, s * za), (xb, 0, s * zb), (xb, h, s * zb), (xa, h, s * za))
            m.quad(*(a if s < 0 else (a[1], a[0], a[3], a[2])), 0.2)
        for y, turn in ((0, -1), (h, 1)):
            cap = [(-0.004, y, s * (hw - 0.001)), (-d, y, s * hw), (-d, y, s * (hw - 0.010)), (-0.004, y, s * (hw - 0.010))]
            t = [(0, 0), (1, 0), (1, 0.05), (0, 0.05)]
            m.face(cap if s * turn > 0 else cap[::-1], t if s * turn > 0 else t[::-1])
    m.part("leaves")
    e, w, x0, x1 = 0.006, hw - 0.010, -d + 0.008, -0.006
    m.quad((x0, h - e, w), (x1, h - e, w), (x1, h - e, -w), (x0, h - e, -w), at=[(0, 0), (0, 1), (4, 1), (4, 0)])
    m.quad((x0, e, -w), (x1, e, -w), (x1, e, w), (x0, e, w), at=[(0, 0), (0, 1), (4, 1), (4, 0)])
    m.quad((x0, e, -w), (x0, e, w), (x0, h - e, w), (x0, h - e, -w), at=[(0, 0), (4, 0), (4, 1), (0, 1)])
    m.part("band")
    m.box(-0.012, -0.002, h - 0.006, h - 0.002, -w, w, skip=("-x", "-y", "+x"))
    m.write("a book")

    # A record in its sleeve, the disc drawn up a little out of it.
    for name in ("audio", "tracks"):
        m = Model("book-" + name)
        m.part("paper")
        y0, y1, t = 0.006, 0.286, 0.0127
        m.box(-0.0035, 0, y0, y1, -0.14, 0.14, skip=())
        m.box(-t, -t + 0.0035, y0, y1, -0.14, 0.14)
        m.box(-t + 0.0035, -0.0035, y0, y1, -0.14, -0.137, skip=("-x", "+x"))
        m.box(-t + 0.0035, -0.0035, y0, y1, 0.137, 0.14, skip=("-x", "+x"))
        m.part("disc")
        r, cy, n = 0.134, 0.176, 32
        for x, sg in ((-0.005, 1), (-0.0075, -1)):
            rim = [(math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n)) for k in range(n)]
            for (ca, sa), (cb, sb) in zip(rim, rim[1:] + rim[:1]):
                p = [(x, cy, 0), (x, cy + r * sa, sg * -r * ca), (x, cy + r * sb, sg * -r * cb)]
                m.face(p, [(0.5, 0.5), (0.5 + 0.5 * ca, 0.5 + 0.5 * sa), (0.5 + 0.5 * cb, 0.5 + 0.5 * sb)])
                if sg > 0 and cy + r * sa > y1 - 0.02:
                    m.face([(x, cy + r * sa, -r * ca), (x - 0.0025, cy + r * sa, -r * ca), (x - 0.0025, cy + r * sb, -r * cb), (x, cy + r * sb, -r * cb)], [(0, 0.5)] * 4)
        m.write("a record in its sleeve")

    # A tape in its box: ribs down its sides, the tape's end in the open back.
    for name in ("video", "movies"):
        m = Model("book-" + name)
        bevelled(m, "tape", 0.30, 0, 0.40, 0.006)
        m.part("tape")
        for k in range(6):
            x = -0.04 - 0.045 * k
            for z0, z1 in ((0.14, 0.1425), (-0.1425, -0.14)):
                m.box(x - 0.012, x, 0.02, 0.38, z0, z1, 0.3, skip=("-z",) if z0 > 0 else ("+z",))
        m.part("steel")
        for y in (0.10, 0.30):
            m.box(-0.302, -0.30, y - 0.03, y + 0.03, -0.09, 0.09, skip=("+x",))
        m.write("a tape in its box")

    # A picture on its stretcher: canvas over a frame, two bars and a wire across the back.
    m = Model("book-image")
    bevelled(m, "oak", 0.05, 0, 0.40, 0.004, "paper")
    m.part("oak")
    for z0, z1 in ((-0.12, -0.09), (0.09, 0.12)):
        m.box(-0.058, -0.05, 0.01, 0.39, z0, z1, skip=("+x",))
    m.part("steel")
    m.box(-0.055, -0.053, 0.30, 0.302, -0.09, 0.09)
    m.write("a picture on its frame")

    # Pages: a sheaf, its leaves not quite in line, held by a clip.
    m = Model("book-pages")
    for k in range(5):
        a, b, off = -0.004 * k, -0.004 * k - 0.0036, 0 if k == 0 else (hash2(k, 1, 300) - 0.5) * 0.008
        m.part("paper" if k == 0 else "leaves")
        m.box(a + b - a, a, 0, 0.40 - (0 if k == 0 else 0.002 + 0.004 * hash2(k, 2, 300)), -0.14 + max(0, off), 0.14 + min(0, off), 0.1)
    m.part("steel")
    m.box(-0.026, 0.002, 0.385, 0.412, -0.03, 0.03)
    m.write("a sheaf of pages")

    # A crate: planks, battens and corner irons.
    for name in ("models", "worlds", "binary", "ai"):
        m = Model("book-" + name)
        bevelled(m, "crate", 0.30, 0, 0.40, 0.004)
        m.part("steel")
        for x0, x1 in ((-0.045, -0.005), (-0.30, -0.26)):
            for y0, y1 in ((0, 0.04), (0.36, 0.40)):
                for z0, z1 in ((0.14, 0.142), (-0.142, -0.14)):
                    m.box(x0, x1, y0, y1, z0, z1, skip=("-z",) if z0 > 0 else ("+z",))
        m.part("oak")
        for z in (-0.085, 0.085):
            m.box(-0.29, -0.01, 0.40, 0.408, z - 0.02, z + 0.02, skip=("-y",))
        m.write("a crate")


def marker():
    m = Model("templates/marker")
    sq = 0.25
    for row in range(2):
        for i in range(16):
            m.part("marker_light" if (i + row) % 2 == 0 else "marker_dark")
            x0, z0 = -W + i * sq, -sq + row * sq
            m.quad((x0, 0.001, z0 + sq), (x0 + sq, 0.001, z0 + sq), (x0 + sq, 0.001, z0), (x0, 0.001, z0))
    m.write("the start's strip")


if __name__ == "__main__":
    os.makedirs(os.path.join(OUT, "meshes", "templates"), exist_ok=True)
    hallway(), edge(), bookshelf(), items(), marker()
    for name, (w, h, at) in TEXTURES.items():
        if name in NEEDED:
            write_png(name, w, h, at)
    with open(os.path.join(OUT, "pack.ini"), "w", newline="\n") as f:
        f.write("; A detail pack (IDEAS 19.312): Potentia Settings > Graphics > Detail, or [graphics] detail = high.\n"
                "; Made by tools/build_high_pack.py from numbers alone; the same licence as the rest of Sieve.\n"
                "[pack]\nname = High\nversion = 1\nabout = Textured, lit models for the corridor, its cases and its items.\n")
    if len(sys.argv) == 3 and sys.argv[1] == "--zip":
        # The pack as a download of its own: unpacked into Sieve's folder, it is packs/high. (One date for
        # every file, so the same pack is the same zip.)
        with zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED) as z:
            for d, folders, fs in os.walk(OUT):
                folders.sort()
                for x in sorted(fs):
                    path = os.path.join(d, x)
                    info = zipfile.ZipInfo("packs/high/" + os.path.relpath(path, OUT).replace(os.sep, "/"), (2026, 12, 27, 0, 0, 0))
                    info.external_attr, info.compress_type = 0o644 << 16, zipfile.ZIP_DEFLATED
                    with open(path, "rb") as f:
                        z.writestr(info, f.read())
        print("wrote", sys.argv[2] + ",", round(os.path.getsize(sys.argv[2]) / 1048576, 2), "MiB")
    size = sum(os.path.getsize(os.path.join(d, x)) for d, _, fs in os.walk(OUT) for x in fs)
    print("wrote", os.path.normpath(OUT) + ",", round(size / 1048576, 2), "MiB")
