// What the real ground is like, cell by cell, and how hard it is to build a Mirror on it. Data: earth.js.
(function (root) {
  "use strict";
  const E = root.EARTHDATA, bytes = s => { const b = atob(s), a = new Uint8Array(b.length); for (let i = 0; i < b.length; i++) a[i] = b.charCodeAt(i); return a; };
  const F = E.size, height = new Int16Array(bytes(E.height).buffer), relief = bytes(E.relief), edge = bytes(E.edge), land = bytes(E.land), rock = bytes(E.rock), LL = root.LONGLOOP;
  const ROCKS = ["sea floor", "loose sediment", "basalt", "sandstone and shale", "gabbro", "mixed sediments", "limestone", "rhyolite", "metamorphic rock", "granite", "andesite", "water", "volcanic ash", "diorite", "salt", "unknown rock", "ice"];
  // A plain on old, quiet rock is 1. These weights are a judgement, not a measurement.
  const hard = (h, r, e, l, k) => 1 + r / 400 + (l < .5 ? 1.5 + Math.max(0, -h) / 1500 : 0) + Math.max(0, h - 2500) / 1000 + (e < 150 ? 4 * (1 - e / 150) : 0) + (k === 16 ? 3 : k === 1 ? .4 : 0);
  const make = i => { const g = { height: height[i], relief: relief[i] * 20, edge: edge[i] * 10, land: land[i] / 255, rock: rock[i] }; g.hard = hard(g.height, g.relief, g.edge, g.land, g.rock); return g; };
  const fine = Array.from({ length: height.length }, (_, i) => make(i)), at = v => fine[LL.cellAt(F, v)];
  // The same, for bigger cells: the mean, except the nearest plate edge, which is the nearest.
  function cells(n) {
    const G = LL.ball(F), out = Array.from({ length: 6 * n * n }, () => ({ n: 0, height: 0, relief: 0, edge: 1e9, land: 0, hard: 0, kinds: {} }));
    fine.forEach((g, i) => { const o = out[LL.cellAt(n, G.middle(i))]; o.n++; for (const k of ["height", "relief", "land", "hard"]) o[k] += g[k]; o.edge = Math.min(o.edge, g.edge); o.kinds[g.rock] = (o.kinds[g.rock] || 0) + 1; });
    return out.map(o => { for (const k of ["height", "relief", "land", "hard"]) o[k] /= o.n; o.rock = +Object.entries(o.kinds).sort((a, b) => b[1] - a[1])[0][0]; return o; });
  }
  root.GROUND = { cells, at, ROCKS, F };
})(typeof window !== "undefined" ? window : globalThis);
