// A piece of town, and the cable that grows over it. No page and no drawing.
// Nothing here knows what a square, a hall or a valley is. There are only small rules about lines, boxes, boards and rooms,
// and whatever spaces are left over are left over. The same number always grows the same town.
// Years here count from START, when the cable arrives. When that is on the calendar depends on where on the Earth you are (ball.js).
// The ground is as rough as the place is on the real Earth: see `drops`.
// The piece is N metres each way and joins on to itself at the edges, so it never stops. One cell is one metre.
(function (root) {
  "use strict";
  const N = 128, H = 76, START = 2026, END = 2526, NEVER = 1e9, C = 2, NC = N / C, HC = H / C;
  const RULES = { double: 21, boards: 1000, reach: 16, carry: 3, better: .1, most: 9000, sag: .003, clear: 3, fall: NEVER, drop: 0 };   // assumed: years to double, metres a line can cross alone, and more for each line already there, the year it starts to come down, and how many metres there are from the lowest ground to the highest
  const random = seed => { let a = seed >>> 0; return () => { a = a + 0x6d2b79f5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  const w = v => (v % N + N) % N, id = (x, y, z) => w(x) + N * (w(z) + N * y), cid = (x, y, z) => x + NC * (z + NC * y);
  const SIDES = [[1, 0], [0, 1], [-1, 0], [0, -1]];

  function grow(seed = 0, rules = {}) {
    const R = { ...RULES, ...rules }, rnd = random(seed), int = (a, b) => a + Math.floor(rnd() * (b - a + 1));
    const born = new Float32Array(N * N * H).fill(NEVER), gone = new Float32Array(born.length).fill(NEVER), lines = new Uint16Array(N * N * H);        // the year each metre was filled, and how many lines pass through it
    const parts = [], cables = [], boxes = [], web = [], edge = [], lamps = [];
    const full = (x, y, z) => y < 0 || y < H && born[id(x, y, z)] < NEVER;
    const fill = (x, y, z, a, b, c, year) => { for (let j = y; j < y + b; j++) for (let k = z; k < z + c; k++) for (let i = x; i < x + a; i++) if (j < H) born[id(i, j, k)] = Math.min(born[id(i, j, k)], year); };
    // The ground. A few long waves, so it meets itself at the edges. Low ground is wet when there is enough of a hill to drain into it.
    const g = new Uint8Array(N * N), built = new Uint8Array(N * N), wet = new Uint8Array(N * N); if (R.drop > .5) {
      const more = random(seed ^ 0x5bd1e995), waves = [[1, 0, 1], [0, 1, 1], [1, 1, .8], [1, -1, .8], [2, 1, .35], [1, 2, .35], [2, -1, .3], [3, 1, .12], [1, -3, .12]].map(([a, b, h]) => [a, b, h * (.3 + .7 * more()), more() * 2 * Math.PI]), f = new Float64Array(N * N); let lo = 1e9, hi = -1e9;
      for (let i = 0; i < N * N; i++) { let v = 0; for (const [a, b, h, p] of waves) v += h * Math.sin(2 * Math.PI * (a * (i % N) + b * (i / N | 0)) / N + p); f[i] = v; lo = Math.min(lo, v); hi = Math.max(hi, v); }
      for (let i = 0; i < N * N; i++) { const u = (f[i] - lo) / (hi - lo) * R.drop; g[i] = Math.round(u); if (R.drop > 7 && u < R.drop * .035) { g[i] = 0; wet[i] = 1; } }
      for (let z = 0; z < N; z++) for (let x = 0; x < N;) { let a = 1; const i = x + N * z; while (x + a < N && g[i + a] === g[i] && wet[i + a] === wet[i]) a++; const deep = Math.min(4, g[i]); parts.push({ kind: 4, x, y: g[i] - deep - 1, z, a, b: deep + 1, c: 1, year: 0, tint: wet[i] ? 1 : .2 }); fill(x, 0, z, a, g[i], 1, 0); x += a; }
    } else parts.push({ kind: 4, x: 0, y: -1, z: 0, a: N, b: 1, c: N, year: 0, tint: .2 });
    const land = (x, z) => g[w(x) + N * w(z)];
    // The town as it was. Roads of any width, plots of any size, and some left empty.
    const cut = () => { const o = []; let at = 0; while (at < N) { let road = int(5, rnd() < .25 ? 19 : 9), block = int(16, 30); if (N - at - road - block < 21) block = N - at - road; o.push([at + road, block]); at += road + block; } return o; };
    for (const [bx, bw] of cut()) for (const [bz, bd] of cut()) for (let x = bx; x < bx + bw;) {
      const a = bx + bw - x < 14 ? bx + bw - x : int(6, 11);
      for (let z = bz; z < bz + bd;) { const c = bz + bd - z < 14 ? bz + bd - z : int(6, 11); if (rnd() > .14) { const b = int(2, 6) * 3; let l = 99, h = 0, damp = 0; for (let k = 0; k < c; k++) for (let i = 0; i < a; i++) { const v = land(x + i, z + k); l = Math.min(l, v); h = Math.max(h, v); damp += wet[w(x + i) + N * w(z + k)]; }
        if (h - l < 4 && !damp) { parts.push({ kind: 0, x, y: l, z, a, b: b + h - l, c, year: 0, tint: rnd() }); fill(x, l, z, a, b + h - l, c, 0); for (let k = 0; k < c; k++) for (let i = 0; i < a; i++) built[w(x + i) + N * w(z + k)] = 1; } } z += c; } x += a;
    }
    // People keep a way through: something may be put down only if everyone who could walk round it still can.
    const walk = (x, y, z) => !full(x, y, z) && !full(x, y + 1, z) && full(x, y - 1, z);
    const ways = (x, y, z, a, c) => {
      const ring = []; for (let i = -1; i <= a; i++) ring.push([x + i, z - 1]); for (let k = 0; k <= c; k++) ring.push([x + a, z + k]); for (let i = a - 1; i >= -1; i--) ring.push([x + i, z + c]); for (let k = c - 1; k >= 0; k--) ring.push([x - 1, z + k]);
      const f = ring.map(q => walk(q[0], y, q[1]) || walk(q[0], y - 1, q[1]) || walk(q[0], y + 1, q[1])); let runs = 0; for (let i = 0; i < f.length; i++) if (f[i] && !f[(i + 1) % f.length]) runs++; return runs === 1 || f.every(v => v) || !f.some(v => v);
    };
    const lamp = (x, y, z, year, warm) => lamps.push({ x: w(x), y, z: w(z), year, warm });
    const box = (x, y, z, year) => {
      if (y >= H - 2 || full(x, y, z) || full(x, y - 1, z) && !ways(x, y, z, 1, 1) || !full(x, y - 1, z) && full(x, y - 2, z) && !ways(x, y - 1, z, 1, 1) || y - land(x, z) === 2 && !ways(x, y - 2, z, 1, 1)) return null;
      const b = { x: w(x), y, z: w(z), year }; boxes.push(b); parts.push({ kind: 1, x: b.x, y, z: b.z, a: 1, b: 1, c: 1, year, tint: rnd() }); fill(x, y, z, 1, 1, 1, year); lamp(x, y, z, year, .25); return b;
    };
    // A line goes straight out from a box until it meets something, and a new box goes on there.
    // People get better at making long lines, very slowly.
    const better = R.better; function line(from, year) {
      const a = rnd() * 2 * Math.PI, up = (rnd() - .45) * .7, dx = Math.cos(a), dz = Math.sin(a), px = from.x + .5, py = from.y + .5, pz = from.z + .5; let d = 1.2, x = 0, y = 0, z = 0, ly = 0, lx = 0, lz = 0, held = 0, ok = false;
      for (; d < 70; d += .5) { x = Math.floor(px + dx * d); y = Math.floor(py + up * d); z = Math.floor(pz + dz * d); if (y < 1 || y >= H - 2) return; if (full(x, y, z)) { ok = d > 2; break; } held = Math.max(held, lines[id(x, y, z)]); if (d > R.reach + better * (year - START) + R.carry * held) return; lx = x; ly = y; lz = z; }
      if (!ok) return; const sag = R.sag * d * d, at0 = u => py + up * d * u - 4 * sag * u * (1 - u); if (d > 4) for (let q = 2; q < d - 1.5; q += 1) if (at0(q / d) - land(Math.floor(px + dx * q), Math.floor(pz + dz * q)) < R.clear) return;
      if (!full(lx, ly, lz) && boxes.length < R.most && !box(lx, ly, lz, year + d / 12)) return;
      const n = Math.max(2, Math.ceil(d / 3)), at = u => [px + dx * d * u, py + up * d * u - 4 * sag * u * (1 - u), pz + dz * d * u]; cables.push({ year, n, thick: .02 + .012 * Math.min(6, held) * rnd() + .02 * rnd(), points: Array.from({ length: n + 1 }, (_, i) => at(i / n)) });
      let last = -1; for (let s = 0; s <= d; s += .4) { const q = at(s / d), i = id(Math.floor(q[0]), Math.floor(q[1]), Math.floor(q[2])); if (i !== last) { last = i; if (++lines[i] === 1) web.push(i); } }
    }
    // Where lines cross, somebody lays a board. It must touch something, and leave room to stand underneath.
    function board(year) {
      if (!web.length) return; const E = edge.length && rnd() < .8 ? edge : web, k = Math.floor(rnd() * E.length), i = E[k]; if (E === edge) { edge[k] = edge[edge.length - 1]; edge.pop(); } const y = Math.floor(i / N / N), z = Math.floor(i / N) % N, x = i % N; if (y - land(x, z) < R.clear || y > H - 3 || full(x, y, z) || full(x, y - 1, z) || full(x, y - 2, z)) return;
      const held = lines[i] + (y ? lines[i - N * N] : 0) + lines[i + N * N]; if (!SIDES.some(s => full(x + s[0], y, z + s[1])) && held < 6 || !held) return;
      for (const [dx, dz] of [[0, 0], ...SIDES]) { const X = x + dx, Z = z + dz; if ((dx || dz) && (!lines[id(X, y, Z)] || rnd() < .4) || full(X, y, Z) || full(X, y - 1, Z) || full(X, y - 2, Z) || y - land(X, Z) < R.clear) continue; parts.push({ kind: 2, x: w(X), y, z: w(Z), a: 1, b: 1, c: 1, year, tint: rnd() }); fill(X, y, Z, 1, 1, 1, year); for (const q of SIDES) if (!full(X + q[0], y, Z + q[1])) edge.push(id(X + q[0], y, Z + q[1])); if (rnd() < .05) lamp(X, y - 1, Z, year, .8); }
    }
    // Rooms go up beside the boxes, for the warmth, on anything flat enough.
    function room(year) {
      const o = boxes[Math.floor(rnd() * boxes.length)], a = int(2, 5), c = int(2, 5), b = 3, x = o.x + int(-6, 4), z = o.z + int(-6, 4); let y = o.y + int(-2, 3); while (y > 0 && !full(x, y - 1, z)) y--; if (y > H - 6) return;
      let under = 0; for (let i = 0; i < a; i++) for (let k = 0; k < c; k++) { if (full(x + i, y - 1, z + k)) under++; for (let j = 0; j < b; j++) if (full(x + i, y + j, z + k)) return; } if (under < a * c * .7 || !ways(x, y, z, a, c)) return;
      parts.push({ kind: 3, x: w(x), y, z: w(z), a, b, c, year, tint: rnd() }); fill(x, y, z, a, b, c, year); lamp(x + a, y + 1, z + (c >> 1), year, 1); lamp(x - 1, y + 1, z + (c >> 1), year, 1);
    }
    // One box, on some wall.
    for (let k = 0; !boxes.length && k < 99999; k++) { const x = int(0, N - 1), z = int(0, N - 1); const y = land(x, z) + 2; if (!full(x, y, z) && SIDES.some(s => built[w(x + s[0]) + N * w(z + s[1])] && full(x + s[0], y, z + s[1]))) box(x, y, z, START + .5); }
    let owed = 0; for (let year = START + 1; year < END; year++) {
      owed += Math.min(boxes.length, R.most * .5) * (2 ** (1 / R.double) - 1); const n = Math.ceil(owed); owed -= n; const t = () => year + rnd();
      for (let i = 0; i < n; i++) { const had = boxes.length; for (let k = 0; k < 60 && (k < 6 || boxes.length === had && had < R.most); k++) line(boxes[Math.floor(rnd() * boxes.length)], t()); }
      for (let i = 0, m = Math.min(R.boards, web.length / 25); i < m; i++) board(t());
      for (let i = 0, m = Math.min(30, boxes.length / 12); i < m; i++) room(t());
    }
    // One day it comes down, the top first, over about two hundred years. The town that was there before stays.
    const drop = (y, u) => R.fall + (1 - Math.min(1, y / H)) * 120 + u * 70; for (const p of parts) { const made = p.kind && p.kind < 4; p.gone = made ? drop(p.y, rnd()) : NEVER; if (made) for (let j = p.y; j < Math.min(H, p.y + p.b); j++) for (let k = 0; k < p.c; k++) for (let i = 0; i < p.a; i++) gone[id(p.x + i, j, p.z + k)] = p.gone; }
    for (const l of lamps) l.gone = drop(l.y, .1);
    const by = (a, b) => a.year - b.year; parts.sort(by); lamps.sort(by); const lines2 = []; for (const c of cables) { c.gone = drop(c.points[0][1], rnd()); for (let i = 0; i < c.n; i++) lines2.push({ gone: c.gone, year: c.year + i * .35, a: c.points[i], b: c.points[i + 1], thick: c.thick }); } lines2.sort(by);
    const solid = (x, y, z, year) => { if (y < 0) return true; if (y >= H) return false; const i = id(Math.floor(x), Math.floor(y), Math.floor(z)); return born[i] <= year && gone[i] > year; };
    return { seed, parts, lines: lines2, cables, boxes, lamps, born, gone, solid, land: (x, z) => land(Math.floor(x), Math.floor(z)), built: (x, z) => built[w(Math.floor(x)) + N * w(Math.floor(z))] === 1, wet: (x, z) => wet[w(Math.floor(x)) + N * w(Math.floor(z))] === 1 };
  }

  const upto = (a, year) => { let l = 0, h = a.length; while (l < h) { const m = l + h >> 1; a[m].year <= year ? l = m + 1 : h = m; } return l; };
  // Daylight, falling a layer at a time through whatever is open, and lamplight spreading round corners. 0 to 255 each, one pair for each 2 m.
  function light(T, year, out = new Uint8Array(NC * NC * HC * 2)) {
    const open = new Float32Array(NC * NC * HC), sky = new Float32Array(open.length), n = upto(T.lines, year);
    for (let y = 0; y < HC; y++) for (let z = 0; z < NC; z++) for (let x = 0; x < NC; x++) { let o = 0; for (let q = 0; q < 4; q++) { const i = x * 2 + (q & 1) + N * (z * 2 + (q >> 1) + N * y * 2); const j = i + N * N; if ((T.born[i] > year || T.gone[i] <= year) && (T.born[j] > year || T.gone[j] <= year)) o++; } open[cid(x, y, z)] = o / 4; }
    for (let i = 0; i < n; i++) { const l = T.lines[i]; if (l.gone <= year) continue; const y = Math.floor((l.a[1] + l.b[1]) / 4); if (y >= 0 && y < HC) open[cid(w((l.a[0] + l.b[0]) / 2) / C | 0, y, w((l.a[2] + l.b[2]) / 2) / C | 0)] *= 1 - Math.min(.5, l.thick * 1.5); }
    const m = NC - 1, wc = v => v < 0 ? v + NC : v > m ? v - NC : v;
    for (let y = HC - 1; y >= 0; y--) for (let z = 0; z < NC; z++) for (let x = 0; x < NC; x++) { const i = cid(x, y, z); if (!open[i]) continue; if (y === HC - 1) { sky[i] = open[i]; continue; } let s = 0; for (let k = -1; k < 2; k++) for (let j = -1; j < 2; j++) s += sky[cid(wc(x + j), y + 1, wc(z + k))] * (j || k ? 1 : 2); sky[i] = s / 10 * open[i]; }
    let a = new Float32Array(open.length); for (let i = 0, k = upto(T.lamps, year); i < k; i++) { const l = T.lamps[i]; if (l.y >= 0 && l.gone > year) a[cid(l.x >> 1, l.y >> 1, l.z >> 1)] += l.warm; }
    const first = a; for (let r = 0; r < 3; r++) { const b = new Float32Array(a.length); for (let y = 0; y < HC; y++) for (let z = 0; z < NC; z++) for (let x = 0; x < NC; x++) { const i = cid(x, y, z); if (!open[i]) continue; b[i] = Math.max(first[i], (a[i] * 2 + a[cid(wc(x + 1), y, z)] + a[cid(wc(x - 1), y, z)] + a[cid(x, y, wc(z + 1))] + a[cid(x, y, wc(z - 1))] + (y ? a[i - NC * NC] : 0) + (y < HC - 1 ? a[i + NC * NC] : 0)) / 6 * open[i]); } a = b; }
    for (let i = 0; i < sky.length; i++) { out[2 * i] = Math.min(255, sky[i] * 255); out[2 * i + 1] = Math.min(255, a[i] * 170); } return out;
  }

  // Somebody walking about in it. `y` is where their feet are. Holding on climbs whatever is in front.
  const TALL = 1.7, WIDE = .28, EYE = 1.6;
  const fits = (T, x, y, z, year) => { for (const h of [.02, .9, TALL]) for (const i of [-WIDE, WIDE]) for (const k of [-WIDE, WIDE]) if (T.solid(x + i, y + h, z + k, year)) return false; return true; };
  function move(T, me, vx, vz, dt, climb, year) {
    if (!fits(T, me.x, me.y, me.z, year)) {                                                           // something has been put where you are: out to the nearest room
      let best = null; for (let r = 1; r < 14 && !best; r++) for (let j = -r; j <= r && !best; j++) for (let k = -r; k <= r && !best; k++) for (let i = -r; i <= r; i++) { if (Math.max(Math.abs(i), Math.abs(j), Math.abs(k)) !== r) continue; const x = Math.floor(me.x) + i + .5, y = Math.floor(me.y + .01) + j, z = Math.floor(me.z) + k + .5; if (y >= 0 && fits(T, x, y, z, year) && T.solid(x, y - 1, z, year)) { best = { x, y, z }; break; } }
      if (best) { Object.assign(me, best); me.fall = 0; me.moved = true; return me; }
    }
    let hit = false; const steps = Math.max(1, Math.ceil(Math.hypot(vx, vz) * dt / .2)), land = () => T.solid(me.x - WIDE, me.y - .05, me.z - WIDE, year) || T.solid(me.x + WIDE, me.y - .05, me.z - WIDE, year) || T.solid(me.x - WIDE, me.y - .05, me.z + WIDE, year) || T.solid(me.x + WIDE, me.y - .05, me.z + WIDE, year);
    for (let s = 0; s < steps; s++) for (const [dx, dz] of [[vx * dt / steps, 0], [0, vz * dt / steps]]) { if (!dx && !dz) continue; if (fits(T, me.x + dx, me.y, me.z + dz, year)) { me.x += dx; me.z += dz; } else { hit = true; const up = Math.floor(me.y + .01) + 1; if (land() && fits(T, me.x, up, me.z, year) && fits(T, me.x + dx, up, me.z + dz, year)) { me.y = up; me.x += dx; me.z += dz; } } }
    const near = [[.5, 0], [-.5, 0], [0, .5], [0, -.5]].some(q => T.solid(me.x + q[0], me.y + .5, me.z + q[1], year) || T.solid(me.x + q[0], me.y + .05, me.z + q[1], year));
    if (climb && (near || hit)) { me.fall = 0; const y = me.y + 2.2 * dt; if (y < H + 1 && fits(T, me.x, y, me.z, year)) me.y = y; }
    else if (!land() && me.y > 0) { me.fall = Math.min(14, (me.fall || 0) + 9.8 * dt); let left = me.fall * dt; while (left > 0) { const q = Math.min(.2, left); if (fits(T, me.x, me.y - q, me.z, year) && me.y - q >= 0) { me.y -= q; left -= q; } else { me.y = Math.max(0, Math.floor(me.y + .021)); me.fall = 0; break; } } }
    else { me.fall = 0; const f = Math.round(me.y); if (Math.abs(me.y - f) < .08) me.y = Math.max(0, f); }
    me.x = w(me.x); me.z = w(me.z); return me;
  }
  // Somewhere in a street to begin: not chosen for what can be seen from it.
  const begin = T => { const r = random(T.seed + 1); for (let k = 0; ; k++) { const x = Math.floor(r() * N) + .5, z = Math.floor(r() * N) + .5, y = T.land(x, z); if (T.wet(x, z) || !(k > 5000 || [-2, 0, 2].every(i => [-2, 0, 2].every(j => !T.built(x + i, z + j)))) || !fits(T, x, y, z, START)) continue; let yaw = 0, far = 0; for (let a = 0; a < 16; a++) { let d = 0; const t = a * Math.PI / 8; while (d < 60 && !T.solid(x + Math.sin(t) * d, y + 1, z + Math.cos(t) * d, START)) d++; if (d > far) { far = d; yaw = t; } } return { x, y, z, yaw, pitch: .08, fall: 0 }; } };
  // Metres from the lowest ground to the highest, for a place whose real ground is this rough (ground.js, `relief`).
  const drops = relief => 30 * (1 - Math.exp(-Math.max(0, relief - 30) / 250));
  root.STREET = { drops, N, H, C, NC, HC, START, END, RULES, grow, light, upto, move, begin, fits, EYE, w }; if (typeof module !== "undefined") module.exports = root.STREET;
})(typeof window !== "undefined" ? window : globalThis);
