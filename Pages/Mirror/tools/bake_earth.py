"""Bakes the real Earth for the Mirror's map, from UCBID's Earth anchor and Small Bodies' two pictures.

    pip install h3 numpy pillow
    python tools/bake_earth.py UCBID/data/earth.anchor ABID/data/earth-day.png ABID/data/earth-night.png

Writes earth.js: one value for each of 48 x 48 squares on each of a cube's six faces, blown up into a ball (the same
squares as loop.js), and the two pictures, made smaller. Each value is made from the anchor's cells (about 252 km2
each) whose centres are in the square."""
import base64, io, json, os, sys
import numpy as np, h3.api.numpy_int as h3
from PIL import Image

F = 48
data = open(sys.argv[1], "rb").read(); at = 8
def fixed(n):
    global at
    v = int.from_bytes(data[at:at + n], "little"); at += n; return v
def number():
    global at
    v = s = 0
    while True:
        c = data[at]; at += 1; v |= (c & 127) << s; s += 7
        if c < 128: return v
def text():
    global at
    n = number(); s = data[at:at + n].decode(); at += n; return s
def numbers(raw):
    a = np.frombuffer(raw, np.uint8); end = np.flatnonzero(a < 128); start = np.r_[0, end[:-1] + 1]; long = end - start + 1; v = np.zeros(len(end), np.int64)
    for k in range(long.max()): m = long > k; v[m] |= (a[start[m] + k].astype(np.int64) & 127) << (7 * k)
    return v
signed = lambda v: (v >> 1) ^ -(v & 1)
def runs(raw): v = numbers(raw); return np.repeat(v[0::2], v[1::2])

assert data[:8] == b"UCBIDEAR" and fixed(4) == 2; res = fixed(4); N = fixed(8); text()
sources = [[text() for _ in range(7)] for _ in range(number())]
for _ in range(number()): text()
for _ in range(number()): text(), text(), number()
for _ in range(number()): text(), text(), text(), number()
for _ in range(number()): text(), text()
for _ in range(number()): [number() for _ in range(5)]
col = {}
while at < len(data) - 8: name = text(); n = number(); col[name] = data[at:at + n]; at += n
height = np.cumsum(signed(numbers(col["elevation"]))); relief = numbers(col["lowest"]) + numbers(col["highest"]); edge = np.cumsum(signed(numbers(col["edge_km"]))); land = runs(col["land"]); rock = runs(col["rock"]) & 31
cells = np.concatenate([np.sort(h3.cell_to_children(c, res)) for c in np.sort(h3.get_res0_cells())]); assert len(cells) == N == len(height) == len(rock)
where = np.radians([h3.cell_to_latlng(int(c)) for c in cells]); lat, lon = where.T
assert (np.abs(signed(runs(col["latitude"])) - np.degrees(lat)) <= .5001).all()          # the order is right

v = np.stack([np.cos(lat) * np.cos(lon), np.cos(lat) * np.sin(lon), np.sin(lat)], 1); ax = np.abs(v).argmax(1); row = np.arange(N); d = np.abs(v[row, ax])
place = lambda k: np.clip(((np.arctan(v[row, (ax + k) % 3] / d) / (np.pi / 4) + 1) / 2 * F).astype(int), 0, F - 1)
square = ((ax * 2 + (v[row, ax] > 0)) * F + place(1)) * F + place(2); M = 6 * F * F; count = np.bincount(square, minlength=M); assert count.min() > 0
mean = lambda a: np.bincount(square, a, M) / count
low = np.full(M, 65535); np.minimum.at(low, square, edge); kind = np.bincount(square * 17 + rock, minlength=M * 17).reshape(M, 17).argmax(1)
b64 = lambda a: base64.b64encode(a.tobytes()).decode()
def picture(f):
    o = io.BytesIO(); Image.open(f).convert("RGB").resize((2048, 1024), Image.LANCZOS).save(o, "JPEG", quality=80, optimize=True); return "data:image/jpeg;base64," + base64.b64encode(o.getvalue()).decode()
out = {"size": F, "height": b64(np.round(mean(height)).astype("<i2")), "relief": b64(np.clip(np.round(mean(relief) / 20), 0, 255).astype("u1")), "edge": b64(np.clip(low // 10, 0, 255).astype("u1")), "land": b64(np.round(mean(land) * 255).astype("u1")), "rock": b64(kind.astype("u1")),
       "day": picture(sys.argv[2]), "night": picture(sys.argv[3]), "sources": [{"title": s[1], "version": s[2], "licence": s[5], "credit": s[6]} for s in sources]}
with open(os.path.join(os.path.dirname(__file__), "..", "earth.js"), "w", encoding="utf-8", newline="\n") as f:
    f.write("// The real Earth, written by tools/bake_earth.py from UCBID's Earth anchor; do not edit. height: metres; relief: 20 m\n// steps; edge: 10 km steps to the nearest plate boundary; land: 0 to 255; rock: GLiM's classes. Credits: sources.\n(typeof window !== \"undefined\" ? window : globalThis).EARTHDATA = " + json.dumps(out, ensure_ascii=False) + ";\n")
print("squares", M, "cells each", count.min(), "to", count.max())
