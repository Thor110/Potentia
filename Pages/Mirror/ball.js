// The whole Earth, and the cable that grows over it from one place. No page and no drawing. Three ways it could go:
//   trunks: everyone joins the nearest route there is, so routes are shared, like the veins of a leaf
//   tangle: nobody is in charge, and everyone lays their own, like a ball of rubber bands
//   wound:  one plan from the first day, one line laid neatly beside itself, like a ball of string
// The tangle is the same rule as the street (street.js), at another size: a line goes out from where there is line already, and where many
// lines cross, the next one can go further. Each line here stands for a very great many. Heights are drawn far too tall, so they can be seen.
(function (root) {
  "use strict";
  const START = 2026, NONE = 1e9, D = Math.PI / 180, B = 48, CELLS = B * 2 * B;
  const RULES = { double: 27, reach: 4, carry: 2.5, most: 9000, sea: 1.5, end: 3000, fall: 3000, falls: 300, full: 2412, wind: 34 };       // assumed: years to double, degrees a line can cross alone, how much harder sea is, and when it stops and comes down
  const random = seed => { let a = seed >>> 0; return () => { a = a + 0x6d2b79f5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  const point = (lat, lon) => [Math.cos(lat * D) * Math.cos(lon * D), Math.cos(lat * D) * Math.sin(lon * D), Math.sin(lat * D)], place = v => [Math.asin(Math.max(-1, Math.min(1, v[2]))) / D, Math.atan2(v[1], v[0]) / D];
  const cell = v => Math.min(B - 1, Math.floor((v[2] + 1) / 2 * B)) * 2 * B + Math.min(2 * B - 1, Math.floor((Math.atan2(v[1], v[0]) / Math.PI + 1) * B));             // cells of equal area
  const far = (a, b) => Math.acos(Math.max(-1, Math.min(1, a[0] * b[0] + a[1] * b[1] + a[2] * b[2]))) / D, unit = v => { const l = Math.hypot(...v); return v.map(x => x / l); }, cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  // Every place joined to the nearest route already there. Following a route that exists is far cheaper than cutting a new one.
  function trunks(G) {
    const { R, rnd, from } = G, P = [from], n = 5200; for (let i = 0; i < n; i++) { const z = 1 - 2 * (i + .5) / n, q = Math.sqrt(1 - z * z), a = i * 2.399963 + rnd() * .02; P.push(unit([q * Math.cos(a) + (rnd() - .5) * .018, q * Math.sin(a) + (rnd() - .5) * .018, z])); }
    const dry = P.map(v => G.isLand(v)), near = P.map((v, i) => { const o = []; P.forEach((w, j) => { if (i !== j && v[0] * w[0] + v[1] * w[1] + v[2] * w[2] > .9973) o.push([j, far(v, w)]); }); return o; });
    // Shortest way to each place, where the length already travelled counts for only a little: that is what makes routes shared.
    const cost = new Float64Array(P.length).fill(1e9), up = new Int32Array(P.length).fill(-1), done = new Uint8Array(P.length), order = [], open = new Set([0]); cost[0] = 0;
    while (open.size) { let i = -1; for (const j of open) if (i < 0 || cost[j] < cost[i]) i = j; open.delete(i); done[i] = 1; order.push(i); for (const [j, d] of near[i]) { if (done[j]) continue; const c = cost[i] * .985 + d * (dry[i] && dry[j] ? 1 : R.sea) * (.75 + .5 * rnd()); if (c < cost[j]) { cost[j] = c; up[j] = i; open.add(j); } } }
    const use = Float64Array.from(dry, x => x ? 1 : 0); for (let k = order.length - 1; k > 0; k--) use[up[order[k]]] += use[order[k]];
    const want = order.filter(i => i && use[i]), all = want.length, year = new Float64Array(P.length), D2 = (R.full - START) / Math.log2(all); year[0] = START; want.forEach((i, k) => year[i] = Math.max(START + D2 * Math.log2(k + 1), year[up[i]] + .1));
    for (const i of want) { const a = P[up[i]], b = P[i], side = unit(cross(a, b)), many = Math.min(26, Math.ceil(Math.sqrt(use[i] / 1.6))); for (let s = 0; s < many; s++) { const off = ((s % 5) - (Math.min(5, many) - 1) / 2) * .0062, t = year[i] + (s ? (R.end - year[i]) * Math.pow(s / many, 1.6) * .9 : 0), row = Math.floor(s / 5); G.lay(t, [a, b].map(v => unit(v.map((x, q) => x + side[q] * off))), [row * 26 + 4, row * 26 + 4], .15); } }
  }
  // One line, wound outwards from the first place round and round to the far side of the Earth, then back over itself at a slant.
  function wound(G) {
    const { R, rnd, from } = G, gap = 1.25, layers = 6; let pole = from; for (let k = 0; k < layers; k++) {
      const e = unit(cross(pole, Math.abs(pole[2]) < .9 ? [0, 0, 1] : [1, 0, 0])), f = cross(pole, e), t0 = k ? R.full + (R.end - R.full) * (k - 1) / (layers - 1) : START, t1 = k ? R.full + (R.end - R.full) * k / (layers - 1) : R.full, at = r => { const s = Math.sin(r / 2 * D) ** 2; return k ? t0 + (t1 - t0) * s : Math.max(START, R.full + Math.log2(Math.max(1e-9, s)) * R.wind); }; let p = null, a = 0, r = .3;
      while (r < 180) { const c = Math.cos(r * D), s = Math.sin(r * D), v = [0, 1, 2].map(i => pole[i] * c + (e[i] * Math.cos(a) + f[i] * Math.sin(a)) * s); if (p) G.lay(at(r), [p, v], [k * 26 + 2, k * 26 + 2], .05); p = v; const step = Math.min(.7, .055 / Math.max(.05, s)); a += step; r += gap * step / (2 * Math.PI); }
      pole = unit([rnd() - .5, rnd() - .5, rnd() - .5]);
    }
  }
  function grow(isLand, { seed = 13, from = [53, -94], way = "trunks", ...rules } = {}) {
    const R = { ...RULES, ...rules }, rnd = random(seed), depth = new Uint16Array(CELLS), first = new Float32Array(CELLS).fill(NONE), land = Uint8Array.from({ length: CELLS }, (_, i) => { const z = ((i / (2 * B) | 0) + .5) / B * 2 - 1, a = ((i % (2 * B) + .5) / B - 1) * Math.PI, q = Math.sqrt(1 - z * z); return isLand([q * Math.cos(a), q * Math.sin(a), z]) ? 1 : 0; });
    const nodes = [point(...from)], bands = [], ends = [[nodes[0]]], held = new Map([[cell(nodes[0]), ends[0]]]); first[cell(nodes[0])] = START; let owed = 0;
    function band(year) {
      let a = nodes[Math.floor(rnd() * nodes.length)]; if (rnd() < .5) { const l = ends[Math.floor(rnd() * ends.length)]; a = l[Math.floor(rnd() * l.length)]; }                 // half go out from a busy place, half from any place that has line at all
      const r = [rnd() - .5, rnd() - .5, rnd() - .5], k = r[0] * a[0] + r[1] * a[1] + r[2] * a[2], t = r.map((x, i) => x - k * a[i]), l = Math.hypot(...t); if (l < 1e-6) return false;
      const go = t.map(x => x / l), here = depth[cell(a)], can = R.reach + R.carry * here, want = Math.min(360, can * (.35 + .65 * rnd())), at = d => { const c = Math.cos(d * D), s = Math.sin(d * D); return [a[0] * c + go[0] * s, a[1] * c + go[1] * s, a[2] * c + go[2] * s]; };
      let spent = 0, d = 0; const path = [a]; while (d < 360) { const step = 1.5, q = at(d + step), i = cell(q); spent += step * (land[i] || depth[i] > 3 ? 1 : R.sea); if (spent > can) break; d += step; path.push(q); if (d >= want && (land[i] || depth[i])) break; }
      const e = path[path.length - 1], ie = cell(e); if (path.length < 2 || !land[ie] && !depth[ie]) return false;
      const speed = 40 / (1 + here / 8), seen = new Set(), tall = path.map(q => depth[cell(q)]); path.forEach((q, i) => { const c = cell(q); first[c] = Math.min(first[c], year + i * 1.5 / speed * .1); if (!seen.has(c)) { seen.add(c); if (depth[c] < 65535) depth[c]++; } });
      bands.push({ year, path, tall, pace: .15 / speed, gone: 0, u: rnd() }); nodes.push(e); if (!held.has(ie)) { const l = []; held.set(ie, l); ends.push(l); } held.get(ie).push(e); return true;
    }
    const lay = (year, path, tall, pace) => { for (const c of new Set(path.map(cell))) { first[c] = Math.min(first[c], year); depth[c]++; } bands.push({ year, path, tall, pace, gone: 0, u: rnd() }); };
    if (way === "trunks") trunks({ R, rnd, from: nodes[0], isLand, lay }); else if (way === "wound") wound({ R, rnd, from: nodes[0], lay });
    else for (let y = START; y < R.end; y++) { owed += nodes.length < R.most * .6 ? nodes.length * (2 ** (1 / R.double) - 1) : (R.most - nodes.length) / 180; const n = Math.floor(owed); owed -= n; for (let i = 0; i < n; i++) for (let k = 0; k < 40 && !band(y + rnd()); k++); }
    const lift = n => .16 * (1 - Math.exp(-n / 260)), segs = [], top = lift(way === "tangle" ? Math.max(...depth) : 130), wide = { trunks: 1.05, tangle: 1, wound: 1.9 }[way];
    // It comes down from the outside in.
    for (const b of bands) { const m = b.tall.reduce((a, x) => a + x, 0) / b.tall.length; b.gone = R.fall + (1 - lift(m) / top) * R.falls * .4 + b.u * R.falls * .6; for (let i = 0; i < b.path.length - 1; i += 2) { const j = Math.min(i + 2, b.path.length - 1); segs.push({ year: b.year + j * b.pace, gone: b.gone, a: b.path[i].map(x => x * (1.002 + lift(b.tall[i]))), b: b.path[j].map(x => x * (1.002 + lift(b.tall[j]))), thick: (.0026 + .0022 * (way === "wound" ? .5 : b.u)) * wide }); } }
    segs.sort((a, b) => a.year - b.year);
    // The last short branches are not drawn: land beside a route is joined a few years after it.
    for (let k = 0; k < 8; k++) { const was = first.slice(); for (let i = 0; i < CELLS; i++) if (was[i] >= NONE) { const row = i / (2 * B) | 0, col = i % (2 * B); let m = NONE, dry = land[i]; for (let a = -1; a < 2; a++) for (let b = -1; b < 2; b++) if (row + a >= 0 && row + a < B) { const j = (row + a) * 2 * B + (col + b + 2 * B) % (2 * B); dry = dry || land[j]; m = Math.min(m, was[j]); } if (m < NONE && dry) first[i] = m + 2; } }
    // The year it first comes near a place, and how deep it lies there.
    const arrive = v => first[cell(v)], over = Array.from({ length: CELLS }, () => []); for (const b of bands) for (const c of new Set(b.path.map(cell))) over[c].push(b);
    const deep = (v, year) => over[cell(v)].reduce((n, b) => n + (b.year <= year && b.gone > year), 0);
    const share = year => { let n = 0, all = 0; for (let i = 0; i < CELLS; i++) if (land[i]) { all++; if (first[i] <= year) n++; } return n / all; };
    // Cable laid by a year, in times round the Earth.
    const laid = year => bands.reduce((n, b) => b.year > year ? n : n + b.path.reduce((m, q, i) => i ? m + far(b.path[i - 1], q) : m, 0) / 360, 0);
    return { way, bands, segs, nodes, arrive, deep, share, laid, from: point(...from), land: v => land[cell(v)] === 1, rules: R };
  }
  root.BALL = { START, RULES, grow, point, place, cell }; if (typeof module !== "undefined") module.exports = root.BALL;
})(typeof window !== "undefined" ? window : globalThis);
