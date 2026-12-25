// The Long Loop: many small loops, spliced one by one into a single loop that covers the planet, then up
// into new layers. No page and no drawing; the same seed always builds the same loop.
//
// The planet is a cube blown up into a ball, n x n cells a face. Every cell starts as a loop of 4 tubes.
// Splicing two neighbours takes out the tube each has along their shared edge and adds two across it,
// so two loops become one. Do it along any tree that joins every cell, and one loop is left.
(function (root) {
  "use strict";
  // The planet's cells, n x n on each face of the cube, and the edges they share.
  function ball(n) {
    const corners = new Map(), dirs = [], cells = [], edges = new Map();
    const corner = p => { const k = p.join(); if (!corners.has(k)) { corners.set(k, dirs.length); const v = p.map(x => Math.tan((x / n - 1) * Math.PI / 4)), l = Math.hypot(...v); dirs.push(v.map(x => x / l)); } return corners.get(k); };
    for (let ax = 0; ax < 3; ax++) for (const side of [0, 2 * n]) for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) {
      const at = (a, b) => { const p = [0, 0, 0]; p[ax] = side; p[(ax + 1) % 3] = 2 * a; p[(ax + 2) % 3] = 2 * b; return corner(p); };
      const c = [at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)], id = cells.length; cells.push(c);
      c.forEach((u, k) => { const v = c[(k + 1) % 4], key = Math.min(u, v) + "_" + Math.max(u, v); if (!edges.has(key)) edges.set(key, []); edges.get(key).push([id, u, v]); });
    }
    const middle = i => { const v = [0, 1, 2].map(k => cells[i].reduce((a, u) => a + dirs[u][k], 0)), l = Math.hypot(...v); return v.map(x => x / l); };
    return { N: cells.length, dirs, cells, edges, middle };
  }
  const random = seed => { let s = seed >>> 0; return () => { s = (s + 0x6D2B79F5) >>> 0; let t = s; t = Math.imul(t ^ t >>> 15, t | 1); t ^= t + Math.imul(t ^ t >>> 7, t | 61); return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  // Which cell a direction from the centre is in.
  const cellAt = (n, v) => { const a = v.map(Math.abs), ax = a[0] >= a[1] && a[0] >= a[2] ? 0 : a[1] >= a[2] ? 1 : 2, f = k => Math.max(0, Math.min(n - 1, Math.floor((Math.atan(v[(ax + k) % 3] / a[ax]) / (Math.PI / 4) + 1) / 2 * n))); return ((ax * 2 + (v[ax] > 0 ? 1 : 0)) * n + f(1)) * n + f(2); };
  // Eyes: cells spread as evenly as they will go, the start first, so nowhere is far from one.
  function eyes(G, count, start, skip) {
    if (skip?.has(start)) return { list: [], furthest: Math.PI };                                 // no ground at all for the Mirror
    const mid = Array.from({ length: G.N }, (_, i) => G.middle(i)), far = new Float64Array(G.N).fill(9), out = []; let c = start;
    while (out.length < count) { out.push(c); const m = mid[c]; let b = -1; for (let i = 0; i < G.N; i++) { const d = (mid[i][0] - m[0]) ** 2 + (mid[i][1] - m[1]) ** 2 + (mid[i][2] - m[2]) ** 2; if (d < far[i]) far[i] = d; if (!skip?.has(i) && (b < 0 || far[i] > far[b])) b = i; } c = b; }
    return { list: out, furthest: 2 * Math.asin(Math.sqrt(Math.max(...far)) / 2) };                // in radians
  }
  // One loop, grown from one cell. Each step takes in one neighbour: open the loop beside it, go round it, and close
  // again. So it is a single whole loop at every step. It takes the easiest ground it can reach first (`cost`), and in
  // the layers above it leaves the eyes open: nothing is ever built over one.
  function grow({ n = 16, layers = 6, start = 0, seed = 0, cost = () => 1, skip = null, open = new Set() } = {}) {
    const G = ball(n), { N, cells, edges } = G, rnd = random(seed ^ 0x4D495252), next = Array.from({ length: N }, () => []), steps = [], key = (a, b) => a < b ? a + "_" + b : b + "_" + a, node = (L, c, u) => (L * N + c) * 4 + cells[c].indexOf(u);
    for (const e of edges.values()) { const [[a, u, v], [b]] = e; next[a].push([b, u, v]); next[b].push([a, u, v]); }
    const name = (u, v) => Math.min(u, v) + "_" + Math.max(u, v), hard = Array.from({ length: N }, (_, i) => cost(i));
    let below = null, order = null;
    for (let L = 0; L < layers; L++) {
      const gone = new Set(), depth = new Map(), heap = [], ways = hard.map(h => h * (.6 + .8 * rnd())), shut = c => skip?.has(c) || (L > 0 && open.has(c)), mine = [];
      const push = x => { heap.push(x); let i = heap.length - 1; while (i) { const p = (i - 1) >> 1; if (heap[p][0] <= heap[i][0]) break; [heap[p], heap[i]] = [heap[i], heap[p]]; i = p; } };
      const pop = () => { const r = heap[0], x = heap.pop(); if (heap.length) { heap[0] = x; for (let i = 0; ;) { let k = 2 * i + 1; if (k >= heap.length) break; if (k + 1 < heap.length && heap[k + 1][0] < heap[k][0]) k++; if (heap[i][0] <= heap[k][0]) break; [heap[k], heap[i]] = [heap[i], heap[k]]; i = k; } } return r; };
      const take = (c, d) => { depth.set(c, d); mine.push(c); for (const [b, u, v] of next[c]) if (!depth.has(b) && !shut(b)) push([ways[b], c, b, u, v]); };
      const ring = (c, but) => [0, 1, 2, 3].map(k => [cells[c][k], cells[c][(k + 1) % 4]]).filter(([u, v]) => name(u, v) !== but).map(([u, v]) => key(node(L, c, u), node(L, c, v)));
      const join = (La, a, c, u, v, d) => { const e = name(u, v); gone.add(c + ":" + e); steps.push({ kind: "grow", L, cells: [La * N + a, L * N + c], cut: [key(node(La, a, u), node(La, a, v))], add: [key(node(La, a, u), node(L, c, u)), key(node(La, a, v), node(L, c, v)), ...ring(c, e)], far: d }); };
      if (!L) { if (shut(start)) break; steps.push({ kind: "grow", L, cells: [start], add: ring(start), far: 0 }); take(start, 0); }
      else { // up from the layer below, at the first place near the start with a free tube
        let seat = null; for (const c of order) { if (shut(c)) continue; const e = next[c].find(([, u, v]) => !below.has(c + ":" + name(u, v))); if (e) { seat = [c, e[1], e[2]]; break; } } if (!seat) break;
        const [c, u, v] = seat; join(L - 1, c, c, u, v, 0); take(c, 0);
      }
      while (heap.length) { const [, a, b, u, v] = pop(); const e = name(u, v); if (depth.has(b) || gone.has(a + ":" + e)) continue; gone.add(a + ":" + e); join(L, a, b, u, v, depth.get(a) + 1); take(b, depth.get(b) ?? depth.get(a) + 1); }
      below = gone; order = mine;
    }
    const place = id => { const c = (id >> 2) % N, m = G.middle(c), d = G.dirs[cells[c][id & 3]], v = d.map((x, k) => x * .52 + m[k] * .48), l = Math.hypot(...v); return { v: v.map(x => x / l), L: Math.floor((id >> 2) / N) }; };
    return { N, n, layers, steps, place, middle: G.middle, cell: i => cells[i].map(u => G.dirs[u]), nodes: N * layers * 4, first: Array.from({ length: layers }, (_, L) => steps.filter(s => s.L <= L).length) };
  }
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
    // The one grown loop, kept in order, so it can be run forwards and backwards a step at a time. next[a] is the corner
  // after a, or -1 where nothing is built.
  function thread(B) {
    const next = new Int32Array(B.nodes).fill(-1), prev = new Int32Array(B.nodes).fill(-1), link = (a, b) => { next[a] = b; prev[b] = a; };
    const plan = B.steps.map(s => {
      const L = s.L, id = (s.cells.at(-1)) * 4, two = k => k.split("_").map(Number); if (!s.cut) return [id, id + 1, id + 2, id + 3];
      const [p, q] = two(s.cut[0]), ends = [two(s.add[0]), two(s.add[1])], mate = a => { const e = ends.find(e => e.includes(a)); return e[0] === a ? e[1] : e[0]; }, u = mate(p) - id, w = mate(q) - id, d = (u - w + 4) % 4 === 1 ? 1 : 3;
      return [p, q, id + u, id + (u + d) % 4, id + (u + 2 * d) % 4, id + w];
    });
    const T = { next, prev, k: 0, to(k) {
      for (; T.k < k; T.k++) { const s = plan[T.k]; if (s.length === 4) { for (let i = 0; i < 4; i++) link(s[i], s[(i + 1) % 4]); continue; } const [p, q, a, b, c, d] = s; if (next[p] === q) { link(p, a); link(a, b); link(b, c); link(c, d); link(d, q); } else { link(q, d); link(d, c); link(c, b); link(b, a); link(a, p); } }
      while (T.k > k) { const s = plan[--T.k]; if (s.length > 4) next[s[0]] === s[2] ? link(s[0], s[1]) : link(s[1], s[0]); for (const x of s.length > 4 ? s.slice(2) : s) next[x] = prev[x] = -1; }
      return T;
    } };
    return T;
  }
  root.LONGLOOP = { build, loops, ball, grow, eyes, cellAt, thread };
})(typeof window !== "undefined" ? window : globalThis);
