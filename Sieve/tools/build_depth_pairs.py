#!/usr/bin/env python3
"""Makes the training pairs of the depth model (data/training/depth-2x32): pictures of simple solids,
each with its depth, a line each (sieve depth; SPECIFICATIONS 12.0u, IDEAS 19.310).

A solid is turned at random, seen straight on (no perspective), and lit from the upper left, in
front. The picture is 10 x 10 of grey16: 0 the background, 4 (facing away from the light) to 15
(facing it). The depth is 10 x 10 of grey16: 0 nothing, 1 farthest to 15 nearest, 1 to 15 spanning
the unit ball the solid sits in. Whole numbers only, drawn from splitmix64, so a seed gives the
same file on every machine.

  python tools/build_depth_pairs.py FILE [--count 4000] [--seed 1] [--kinds shown|kept-back|all]
      [--light fixed|any] [--ground black|any] [--side front|back]

--light any lights each solid from a side of its own, in front, and gives it a darkest and a lightest
shade of its own; --ground any stands it before a plain shade, a run of shades, a wall and a floor, or
speckle; --side back gives the depth of its far side, as seen through it from the front (the same
picture, the same scale), which with the near side closes the solid (IDEAS 19.311). Without them the
file is what it always was. The same seed gives the same pictures for either side.

`shown` (the default) are the kinds the shipped model is trained on; `kept-back` are kinds it is
never shown, to judge it on.
"""
import argparse
import sys
from math import isqrt

SIDE = 10
ONE = 1 << 12                  # the unit ball's radius
LIGHT = (-1, 1, 2)             # towards the light: left, up, in front
MASK = (1 << 64) - 1
# 1000 (cos, sin) of the 12 twelfths of a turn, for round sides.
TWELVE = [(1000, 0), (866, 500), (500, 866), (0, 1000), (-500, 866), (-866, 500),
          (-1000, 0), (-866, -500), (-500, -866), (0, -1000), (500, -866), (866, -500)]


class SplitMix:
    def __init__(self, seed):
        self.s = seed & MASK

    def next(self):
        self.s = (self.s + 0x9E3779B97F4A7C15) & MASK
        z = self.s
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK
        return z ^ (z >> 31)

    def between(self, lo, hi):
        return lo + self.next() % (hi - lo + 1)


def size(n):
    return isqrt(sum(c * c for c in n))


# A solid's part is a list of planes (nx, ny, nz, d), the points p with n.p <= d for all of them, or
# ("ball", x, y, z, r). Sizes are in 1/ONE and every part stays inside the unit ball.
def slab(axis, lo, hi):
    n = [0, 0, 0]
    n[axis] = 1
    return [(*n, hi), (*[-c for c in n], -lo)]


def box(g):
    a, b, c = (g.between(ONE * 3 // 10, ONE * 57 // 100) for _ in range(3))
    return [slab(0, -a, a) + slab(1, -b, b) + slab(2, -c, c)]


def ball(g):
    return [("ball", 0, 0, 0, g.between(ONE * 5 // 10, ONE * 95 // 100))]


def cylinder(g):
    r, h = g.between(ONE * 3 // 10, ONE * 65 // 100), g.between(ONE * 3 // 10, ONE * 7 // 10)
    return [[(c, s, 0, size((c, s, 0)) * r) for c, s in TWELVE] + slab(2, -h, h)]


def pointed(sides):
    def make(g):
        r, h = g.between(ONE * 45 // 100, ONE * 6 // 10), g.between(ONE * 4 // 10, ONE * 7 // 10)
        # From a base of inner radius r at z = -h to a point at z = h: n = (2h c, 2h s, r).
        out = [(0, 0, -1, h)]
        for c, s in sides:
            k = size((c, s, 0))
            out.append((2 * h * c, 2 * h * s, r * k, h * r * k))
        return [out]
    return make


def wedge(g):
    b = box(g)[0]
    x, y = b[0][3], b[2][3]
    return [b + [(y, x, 0, 0)]]    # a box cut corner to corner


def bend(g):                      # an L: two boxes
    a, t, c = g.between(ONE * 45 // 100, ONE * 57 // 100), g.between(ONE * 15 // 100, ONE * 3 // 10), g.between(ONE * 2 // 10, ONE * 5 // 10)
    return [slab(0, -a, a) + slab(1, -a, -a + 2 * t) + slab(2, -c, c), slab(0, -a, -a + 2 * t) + slab(1, -a, a) + slab(2, -c, c)]


def octahedron(g):
    d = g.between(ONE * 7 // 10, ONE * 95 // 100)
    return [[(i, j, k, d) for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)]]


def dumb_bell(g):                 # two balls on a bar
    r, x = g.between(ONE * 25 // 100, ONE * 4 // 10), g.between(ONE * 4 // 10, ONE * 55 // 100)
    t = r // 2
    return [("ball", x, 0, 0, r), ("ball", -x, 0, 0, r), slab(0, -x, x) + slab(1, -t, t) + slab(2, -t, t)]


SHOWN = [box, ball, cylinder, pointed(TWELVE), pointed(TWELVE[::3]), wedge, bend]
KEPT_BACK = [octahedron, dumb_bell]


def turn(g):
    """A whole-number matrix M with M Mt = s^2 I (a turn, scaled by s), from a random quaternion."""
    while True:
        a, b, c, d = (g.between(-15, 15) for _ in range(4))
        s = a * a + b * b + c * c + d * d
        if 25 <= s <= 225:         # inside a ball, so no way round is favoured
            break
    return s, [(a * a + b * b - c * c - d * d, 2 * (b * c - a * d), 2 * (b * d + a * c)),
               (2 * (b * c + a * d), a * a - b * b + c * c - d * d, 2 * (c * d - a * b)),
               (2 * (b * d - a * c), 2 * (c * d + a * b), a * a - b * b - c * c + d * d)]


def times(m, v):
    return tuple(sum(r * x for r, x in zip(row, v)) for row in m)


def hit(part, x, y):
    """The nearest point of a turned part over (x, y): its z (floor, in 1/ONE) and its normal, then the
    farthest point's z; or None."""
    if part[0] == "ball":
        _, cx, cy, cz, r = part
        h = r * r - (x - cx) ** 2 - (y - cy) ** 2
        if h < 0:
            return None
        z = cz + isqrt(h)
        return z, (x - cx, y - cy, z - cz), cz - isqrt(h)
    front = back = normal = None    # fractions (num, den > 0)
    for nx, ny, nz, d in part:
        e = d - nx * x - ny * y
        if nz == 0:
            if e < 0:
                return None
        elif nz > 0:
            if front is None or e * front[1] < front[0] * nz:
                front, normal = (e, nz), (nx, ny, nz)
        elif back is None or -e * back[1] > back[0] * -nz:
            back = (-e, -nz)
    if front[0] * back[1] < back[0] * front[1]:
        return None
    return front[0] // front[1], normal, back[0] // back[1]


def ground(g):
    """What stands behind: a shade for each cell."""
    kind, a, b, at = g.next() % 4, g.between(0, 15), g.between(0, 15), g.between(4, 8)
    if kind == 0:                  # one shade
        return [a] * (SIDE * SIDE)
    if kind == 1:                  # from one to another, down
        return [(a * (SIDE - 1 - r) + b * r) // (SIDE - 1) for r in range(SIDE) for _ in range(SIDE)]
    if kind == 2:                  # a wall and a floor
        return [a if r < at else b for r in range(SIDE) for _ in range(SIDE)]
    return [min(15, a + g.next() % 3) for _ in range(SIDE * SIDE)]   # speckle


def draw(g, kinds, any_light=False, any_ground=False, far=False):
    parts = kinds[g.next() % len(kinds)](g)
    s, m = turn(g)
    turned = []
    for p in parts:
        if p[0] == "ball":
            turned.append(("ball", *(c // s for c in times(m, p[1:4])), p[4]))
        else:
            turned.append([(*times(m, q[:3]), q[3] * s) for q in p])
    light, low, high = LIGHT, 4, 15
    if any_light:
        light = (g.between(-3, 3), g.between(-3, 3), g.between(1, 3))
        low, high = g.between(1, 5), g.between(9, 15)
    behind = ground(g) if any_ground else [0] * (SIDE * SIDE)
    picture, depth = [], []
    for row in range(SIDE):
        for col in range(SIDE):
            x, y = (2 * col + 1 - SIDE) * ONE // SIDE, (SIDE - 2 * row - 1) * ONE // SIDE
            hits = [h for h in (hit(p, x, y) for p in turned) if h]
            if not hits:
                picture.append(behind[row * SIDE + col])
                depth.append(0)
                continue
            z, n, _ = max(hits, key=lambda h: h[0])
            if far:
                z = min(h[2] for h in hits)
            lit = max(0, sum(a * b for a, b in zip(n, light)))
            # lit / (|n| |light|), the angle's cosine, over 0 .. high - low (nearest).
            nn = sum(c * c for c in n) * sum(c * c for c in light)
            up = high - low
            picture.append(low + min(up, (isqrt(4 * up * up * lit * lit // nn) + 1) // 2) if nn else low)
            depth.append(1 + max(0, min(14, (z + ONE) * 15 // (2 * ONE))))
    return picture, depth


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("file")
    ap.add_argument("--count", type=int, default=4000)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--kinds", choices=("shown", "kept-back", "all"), default="shown")
    ap.add_argument("--light", choices=("fixed", "any"), default="fixed")
    ap.add_argument("--ground", choices=("black", "any"), default="black")
    ap.add_argument("--side", choices=("front", "back"), default="front")
    a = ap.parse_args()
    kinds = {"shown": SHOWN, "kept-back": KEPT_BACK, "all": SHOWN + KEPT_BACK}[a.kinds]
    g = SplitMix(a.seed)
    digits = "0123456789abcdef"
    lines = []
    while len(lines) < a.count:
        p, d = draw(g, kinds, a.light == "any", a.ground == "any", a.side == "back")
        lines.append("".join(digits[c] for c in p) + " " + "".join(digits[c] for c in d))
    data = ("\n".join(lines) + "\n").encode("ascii")
    if a.file == "-":
        sys.stdout.buffer.write(data)
    else:
        with open(a.file, "wb") as f:
            f.write(data)


if __name__ == "__main__":
    main()
