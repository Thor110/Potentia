// The Long Loop: many small loops, spliced one by one into a single loop that covers the planet, then up
// into new layers. No page and no drawing; the same seed always builds the same loop.
//
// The planet is a cube blown up into a ball, n x n cells a face. Every cell starts as a loop of 4 tubes.
// Splicing two neighbours takes out the tube each has along their shared edge and adds two across it,
// so two loops become one. Do it along any tree that joins every cell, and one loop is left.
(function (root) {
  "use strict";
  function build({ n = 7, layers = 3, seed = 1, skip = null } = {}) {   // skip: a set of cells to leave alone
    let s = seed >>> 0;
    const rnd = () => { s = (s + 0x6D2B79F5) >>> 0; let t = s; t = Math.imul(t ^ t >>> 15, t | 1); t ^= t + Math.imul(t ^ t >>> 7, t | 61); return ((t ^ t >>> 14) >>> 0) / 4294967296; };
    const corners = new Map(), dirs = [], cells = [], edges = new Map();
    const corner = p => { const k = p.join(); if (!corners.has(k)) { corners.set(k, dirs.length); const v = p.map(x => Math.tan((x / n - 1) * Math.PI / 4)), l = Math.hypot(...v); dirs.push(v.map(x => x / l)); } return corners.get(k); };
    for (let ax = 0; ax < 3; ax++) for (const side of [0, 2 * n]) for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) {
      const at = (a, b) => { const p = [0, 0, 0]; p[ax] = side; p[(ax + 1) % 3] = 2 * a; p[(ax + 2) % 3] = 2 * b; return corner(p); };
      const c = [at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)], id = cells.length;
      cells.push(c);
      c.forEach((u, k) => { const v = c[(k + 1) % 4], key = Math.min(u, v) + "_" + Math.max(u, v); if (!edges.has(key)) edges.set(key, []); edges.get(key).push([id, u, v]); });
    }
    const N = cells.length, node = (L, cell, u) => (L * N + cell) * 4 + cells[cell].indexOf(u);
    // A tube end sits a quarter of the way in from its corner.
    const place = id => { const cell = (id >> 2) % N, L = Math.floor((id >> 2) / N), c = cells[cell], mid = [0, 1, 2].map(k => c.reduce((a, u) => a + dirs[u][k], 0) / 4), d = dirs[c[id & 3]], v = d.map((x, k) => x * .52 + mid[k] * .48), l = Math.hypot(...v); return { v: v.map(x => x / l), L }; };
    const list = [...edges.values()], steps = [];
    const key = (a, b) => a < b ? a + "_" + b : b + "_" + a;
    const parent = Array.from({ length: N * layers }, (_, i) => i), find = i => { while (parent[i] !== i) i = parent[i] = parent[parent[i]]; return i; };
    for (let L = 0; L < layers; L++) {
      const order = N > 1 ? [...Array(N).keys()] : [0];
      for (let i = N - 1; i > 0; i--) { const j = Math.floor(rnd() * (i + 1)); [order[i], order[j]] = [order[j], order[i]]; }
      for (const c of order) if (!skip?.has(c)) steps.push({ kind: "loop", L, add: [0, 1, 2, 3].map(k => key((L * N + c) * 4 + k, (L * N + c) * 4 + (k + 1) % 4)), cells: [L * N + c] });
      const used = new Set(), shuffled = list.slice();
      for (let i = shuffled.length - 1; i > 0; i--) { const j = Math.floor(rnd() * (i + 1)); [shuffled[i], shuffled[j]] = [shuffled[j], shuffled[i]]; }
      const splice = (a, b, u, v, La, Lb) => ({ kind: "splice", L: Math.max(La, Lb), cut: [key(node(La, a, u), node(La, a, v)), key(node(Lb, b, u), node(Lb, b, v))], add: [key(node(La, a, u), node(Lb, b, u)), key(node(La, a, v), node(Lb, b, v))], cells: [La * N + a, Lb * N + b] });
      for (const e of shuffled) { const [[a, u, v], [b]] = e; if (skip?.has(a) || skip?.has(b)) continue; const x = find(L * N + a), y = find(L * N + b); if (x === y) continue; parent[x] = y; used.add(e); steps.push(splice(a, b, u, v, L, L)); }
      if (L) { // join this layer to the one below, along a tube both still have
        const down = steps.gone, tied = new Set();                      // once for each separate piece; with nothing skipped there is one
        for (const e of list) { if (used.has(e) || down.has(e)) continue; const [a, u, v] = e.find(q => !skip?.has(q[0])) || []; if (a === undefined) continue; const f = find(L * N + a); if (tied.has(f)) continue; const g = find((L - 1) * N + a); parent[f] = g; tied.add(g); steps.push(splice(a, a, u, v, L - 1, L)); used.add(e); }
      }
      steps.gone = used;
    }
    delete steps.gone;
    const middle = i => { const v = [0, 1, 2].map(k => cells[i].reduce((a, u) => a + dirs[u][k], 0)), l = Math.hypot(...v); return v.map(x => x / l); };
    return { N, layers, steps, place, middle, cell: i => cells[i].map(u => dirs[u]), nodes: N * layers * 4 };
  }
  // Follow the tubes after `count` steps: every loop, as a list of its ends.
  function loops(B, count = B.steps.length) {
    const tubes = new Set();
    for (let i = 0; i < count; i++) { const s = B.steps[i]; (s.cut || []).forEach(k => { if (!tubes.delete(k)) throw new Error("cut a tube that is not there: " + k); }); s.add.forEach(k => tubes.add(k)); }
    const to = new Map(); for (const k of tubes) { const [a, b] = k.split("_").map(Number); (to.get(a) || to.set(a, []).get(a)).push(b); (to.get(b) || to.set(b, []).get(b)).push(a); }
    const seen = new Set(), out = [];
    for (const a of to.keys()) { if (seen.has(a)) continue; const l = []; let p = -1, q = a; do { l.push(q); seen.add(q); const [x, y] = to.get(q), nx = x === p ? y : x; p = q; q = nx; } while (q !== a); out.push(l); }
    return out;
  }
  root.LONGLOOP = { build, loops };
})(typeof window !== "undefined" ? window : globalThis);
