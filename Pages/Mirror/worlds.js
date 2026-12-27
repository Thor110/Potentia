// The library: different answers to one question, how to cover the Earth in fibre. No page and no drawing.
// Every world has the same ground, the same years and the same light. Only a decision is different.
// Each gives back the same things as STREET.grow (street.js), so any of them can be drawn, walked in, and crossed with any other.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), K = root.COIL || require("./coil.js"), { N, H, START, w } = S, NEVER = 1e9, M = N / 2;   // the plans below are drawn in squares of 2 m, M each way
  const random = seed => { let a = seed >>> 0; return () => { a = a + 0x6d2b79f5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  const by = (a, b) => a.year - b.year, m = v => (v % M + M) % M;
  // Everything a page or a pair of feet needs, worked out from the list of parts, so that what you see is what you bump into.
  function finish(G, parts, lines, lamps, more = {}) {
    const born = new Float32Array(N * N * H).fill(NEVER), gone = new Float32Array(born.length).fill(NEVER); for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) for (let y = 0, h = G.land(x, z); y < h; y++) born[x + N * (z + N * y)] = 0;
    parts.sort(by); lines.sort(by); lamps.sort(by); for (const p of parts) if (p.kind !== 4) for (let y = p.y; y < Math.min(H, p.y + p.b); y++) for (let k = 0; k < p.c; k++) for (let i = 0; i < p.a; i++) { const j = w(p.x + i) + N * (w(p.z + k) + N * y); if (p.year < born[j]) { born[j] = p.year; gone[j] = p.gone; } }
    const solid = (x, y, z, year) => { if (y < 0) return true; if (y >= H) return false; const i = w(Math.floor(x)) + N * (w(Math.floor(z)) + N * Math.floor(y)); return born[i] <= year && gone[i] > year; };
    const room = year => { let v = 0; for (const p of parts) if ((p.kind === 5 || p.kind === 6) && p.year <= year && p.gone > year) v += p.a * p.b * p.c; return v; };
    return { seed: G.seed, parts, lines, lamps, cables: [], boxes: [], born, gone, solid, room, land: G.land, wet: G.wet, built: () => false, tidy: () => true, tell: year => { const v = room(year), h = K.seconds(v) / 3600; return v ? `The loops on this ground hold ${h.toFixed(h < 10 ? 1 : 0)} hours of light, with ${(v * K.thread / K.HOP / 1e6).toFixed(1)} million boosts on the way.` : "Nothing is laid here in this year."; }, ...more };
  }
  // Turns a plan into blocks. `key(x, z)` says which piece a square belongs to, or -1 for open ground; squares of one piece are joined into as few blocks as will do.
  function blocks(G, key) {
    const k = new Int32Array(M * M), used = new Uint8Array(M * M), out = []; for (let z = 0; z < M; z++) for (let x = 0; x < M; x++) k[x + M * z] = key(x, z);
    for (let z = 0; z < M; z++) for (let x = 0; x < M; x++) { const i = x + M * z, v = k[i]; if (v < 0 || used[i]) continue; let a = 1, c = 1; const same = (p, q) => p < M && q < M && k[p + M * q] === v && !used[p + M * q]; while (a < 3 && same(x + a, z)) a++; for (; c < 3; c++) { let ok = true; for (let p = 0; p < a; p++) ok = ok && same(x + p, z + c); if (!ok) break; } for (let q = 0; q < c; q++) for (let p = 0; p < a; p++) used[x + p + M * (z + q)] = 1;
      let low = H; for (let q = 0; q < 2 * c; q++) for (let p = 0; p < 2 * a; p++) low = Math.min(low, G.land(2 * x + p, 2 * z + q)); out.push({ x: 2 * x, z: 2 * z, a: 2 * a, c: 2 * c, key: v, low }); }
    return { k, out };
  }
  const RULES = { tall: 44, years: 440, back: 190, fall: NEVER, drop: 0 };                                                                    // metres high at the end, years to get there, years to come away again
  const back = (R, u) => R.fall < NEVER ? R.fall + (1 - u) * R.back : NEVER, ground = (seed, R) => { const G = S.grow(seed, { drop: R.drop, most: 0 }); return { ...G, seed, base: G.parts.filter(p => p.kind === 4).map(p => ({ ...p, gone: NEVER })) }; };

  // One line wound round one middle. The wall is a spiral, so the way between is a spiral too: in to the middle, or out.
  function spiral(seed = 0, rules = {}) {
    const R = { ...RULES, ...rules }, G = ground(seed, R), parts = G.base, lamps = [], turn = random(seed + 5)() * 2 * Math.PI, STEP = 9, WALL = 5.6, EDGE = 62, SEG = 6, count = new Map();
    const at = (x, z) => { const dx = 2 * x + 1 - N / 2, dz = 2 * z + 1 - N / 2, r = Math.hypot(dx, dz), u = ((Math.atan2(dz, dx) + turn) / 2 / Math.PI + 2) % 1, s = r - u * STEP, lap = Math.floor(s / STEP); return { r, along: lap + u, f: s - lap * STEP }; };
    const { out } = blocks(G, (x, z) => { const q = at(x, z); if (q.r > EDGE || q.r < 8 || q.f > WALL) return -1; const l = Math.PI * STEP * q.along * q.along, i = Math.floor(l / SEG); count.set(i, l); return i; }); const far = Math.max(...count.values());
    for (let j = 0; j < R.tall / 2; j++) for (const b of out) { const u = (j + count.get(b.key) / far) / (R.tall / 2 + 1), year = START + 1 + u * R.years; if (year >= R.fall) continue; const gone = back(R, u); parts.push({ kind: 5, x: b.x, y: b.low + 2 * j, z: b.z, a: b.a, b: 2, c: b.c, year, gone, tint: (j % 12 + .5) / 12 }); if (j % 4 === 1 && b.key % 5 === 0) lamps.push(...near(G, b, b.low + 2 * j, year, gone)); }
    return finish(G, parts, [], lamps);
  }
  const near = (G, b, y, year, gone, warm = 1.5) => [{ x: w(b.x + b.a), y, z: b.z, year, gone, warm }, { x: w(b.x - 1), y, z: b.z, year, gone, warm }];

  // Many towns, each with a line of its own, its own colours and its own idea of which way to lay it. Nobody builds on the ground where two meet.
  function meet(seed = 0, rules = {}) {
    const R = { ...RULES, ...rules }, G = ground(seed, R), rnd = random(seed + 9), parts = G.base, lamps = [], lines = [], many = 5 + Math.floor(rnd() * 3), T = Array.from({ length: many }, (_, i) => ({ x: rnd() * M, z: rnd() * M, turned: rnd() < .5, shift: Math.floor(rnd() * 4), tint: Math.floor(rnd() * 12), tall: 2 * Math.round(R.tall * (.55 + .45 * rnd()) / 2), wait: i ? rnd() * .35 : 0 }));
    const off = (a, b) => { const d = Math.abs(a - b); return Math.min(d, M - d); }, whose = (x, z) => { let a = 1e9, b = 1e9, i = 0; T.forEach((t, k) => { const d = Math.hypot(off(x, t.x), off(z, t.z)); if (d < a) { b = a; a = d; i = k; } else if (d < b) b = d; }); return { i, edge: b - a }; };
    const own = new Int8Array(M * M).fill(-1), { out } = blocks(G, (x, z) => { const { i, edge } = whose(x, z), t = T[i], [p, q] = t.turned ? [z, x] : [x, z]; if (edge < 3 || (p + t.shift) % 4 === 3) return -1; own[x + M * z] = i; return i * 10000 + Math.floor(q / 3) * 100 + ((p + t.shift) >> 2); });
    for (const b of out) { const t = T[Math.floor(b.key / 10000)], n = t.tall / 2, o = (b.key % 10000) / 10000; for (let j = 0; j < n; j++) { const u = t.wait + (1 - t.wait) * (j + o) / (n + 1), year = START + 1 + u * R.years; if (year >= R.fall) continue; const gone = back(R, u); parts.push({ kind: 5, x: b.x, y: b.low + 2 * j, z: b.z, a: b.a, b: 2, c: b.c, year, gone, tint: ((t.tint + (j % 5 === 4 ? 5 : 0)) % 12 + .5) / 12 }); if (j % 4 === 1 && b.key % 7 === 0) lamps.push(...near(G, b, b.low + 2 * j, year, gone)); } }
    // Where they face each other, some of them join.
    for (let k = 0; k < 9000 && lines.length < 2400; k++) { const x = Math.floor(rnd() * M), z = Math.floor(rnd() * M), i = own[x + M * z]; if (i < 0) continue; const [dx, dz] = [[1, 0], [-1, 0], [0, 1], [0, -1]][Math.floor(rnd() * 4)]; let d = 1; while (d < 9 && own[m(x + dx * d) + M * m(z + dz * d)] < 0) d++; const j = own[m(x + dx * d) + M * m(z + dz * d)]; if (d < 2 || d > 8 || j < 0 || j === i) continue;
      const u = .1 + .85 * rnd(), up = t => t.tall * Math.max(0, (u - t.wait) / (1 - t.wait)) - 2, g0 = G.land(2 * x, 2 * z), g1 = G.land(2 * m(x + dx * d), 2 * m(z + dz * d)), y0 = g0 + up(T[i]) * (.3 + .7 * rnd()), y1 = g1 + up(T[j]) * (.3 + .7 * rnd()); if (Math.min(y0 - g0, y1 - g1) < 5) continue; const a = [2 * x + 1 + dx, y0, 2 * z + 1 + dz], e = [a[0] + dx * (2 * d - 2), y1, a[2] + dz * (2 * d - 2)], year = START + 1 + u * R.years, gone = back(R, u), thick = .03 + .07 * rnd(), p = v => [a[0] + (e[0] - a[0]) * v, y0 + (y1 - y0) * v - 1.6 * v * (1 - v), a[2] + (e[2] - a[2]) * v]; if (year < R.fall) for (let v = 0; v < 4; v++) lines.push({ a: p(v / 4), b: p((v + 1) / 4), year: year + v * .3, gone, thick }); }
    return finish(G, parts, lines, lamps, { towns: T });
  }

  // Little boxes, each with a loop of its own inside, put wherever there is a place for one. Any one of them can be taken away.
  function boxes(seed = 0, rules = {}) {
    const R = { ...RULES, ...rules }, G = ground(seed, R), rnd = random(seed + 17), parts = G.base, lamps = [], n = N / 8, tops = new Uint8Array(n * n), most = Math.floor(R.tall / 3), low = tops.map((_, i) => { let l = H; for (let q = 0; q < 6; q++) for (let p = 0; p < 6; p++) l = Math.min(l, G.land(i % n * 8 + p, (i / n | 0) * 8 + q)); return l; }), limit = tops.map(() => rnd() < .1 ? 0 : Math.ceil(most * (.35 + .65 * Math.sqrt(rnd())))), total = limit.reduce((a, b) => a + b, 0);
    for (let k = 0; k < total; k++) { let best = -1; for (let t = 0; t < 400 && (best < 0 || t < 3); t++) { const i = Math.floor(rnd() * n * n); if (tops[i] < limit[i] && (best < 0 || tops[i] < tops[best])) best = i; } if (best < 0) best = tops.findIndex((v, i) => v < limit[i]); const j = tops[best]++, x = best % n * 8, z = (best / n | 0) * 8, u = k / total, year = START + 1 + u * R.years; if (year >= R.fall) continue; const gone = R.fall < NEVER ? R.fall + (.8 * (1 - j / most) + .2 * rnd()) * R.back : NEVER, y = low[best] + 3 * j; parts.push({ kind: 5, x, y, z, a: 6, b: 3, c: 6, year, gone, tint: (Math.floor(rnd() * 12) + .5) / 12 }); if (rnd() < .22 || j % 3 === 0) for (const [p, q] of [[6, 3], [3, 6]]) lamps.push({ x: w(x + p), y: y + 1, z: w(z + q), year, gone, warm: 2 }); }
    return finish(G, parts, [], lamps);
  }

  // Two worlds on one piece of ground. A wandering edge runs between them, and along it nobody builds, though a cable may hang over it.
  // `salt` gives another edge, and `share` is how much of the ground the second one gets, so that more than two can share it (mix.js).
  function cross(one, two, salt = 23, share = .5) {
    return (seed = 0, rules = {}) => {
      const A = one(seed, rules), B = two(seed, rules), rnd = random(seed + salt), waves = [[1, 0, 1], [0, 1, 1], [1, 1, .6], [2, -1, .4], [1, 2, .3]].map(([a, b, h]) => [a, b, h * (.4 + .6 * rnd()), rnd() * 2 * Math.PI]), f = new Float32Array(N * N), side = new Int8Array(N * N);
      for (let i = 0; i < N * N; i++) f[i] = waves.reduce((s, [a, b, h, p]) => s + h * Math.sin(2 * Math.PI * (a * (i % N) + b * (i / N | 0)) / N + p), 0); const half = [...f].sort((a, b) => a - b)[Math.floor(N * N * share)]; for (let i = 0; i < N * N; i++) side[i] = f[i] > half ? 1 : -1;
      const edge = side.slice(); for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) for (let k = -1; k < 2; k++) for (let j = -1; j < 2; j++) if (side[w(x + j) + N * w(z + k)] !== side[x + N * z]) edge[x + N * z] = 0;
      const in1 = (s, x, z) => edge[w(Math.floor(x)) + N * w(Math.floor(z))] === s, all = (s, p) => { for (let k = 0; k < p.c; k++) for (let i = 0; i < p.a; i++) if (!in1(s, p.x + i, p.z + k)) return false; return true; }, parts = A.parts.filter(p => p.kind === 4 || all(1, p)).concat(B.parts.filter(p => p.kind !== 4 && all(-1, p))), lines = [], lamps = [];
      for (const [T, s] of [[A, 1], [B, -1]]) { lamps.push(...T.lamps.filter(l => in1(s, l.x, l.z))); const kept = new Set(T.cables.filter(c => { const p = c.points, q = p[p.length - 1]; return side[w(Math.floor(p[0][0])) + N * w(Math.floor(p[0][2]))] === s && side[w(Math.floor(q[0])) + N * w(Math.floor(q[2]))] === s; }).flatMap(c => c.points)); for (const l of T.lines) if (T.cables.length ? kept.has(l.a) : in1(s, l.a[0], l.a[2]) && in1(s, l.b[0], l.b[2])) lines.push(l); }
      const pick = (x, z) => side[w(Math.floor(x)) + N * w(Math.floor(z))] > 0 ? A : B, tidy = (T, x, z) => T.tidy ? T.tidy(x, z) : !!T.path; const o = finish(A, parts, lines, lamps, { built: (x, z) => pick(x, z).built(x, z), tidy: (x, z) => tidy(pick(x, z), x, z), side: (x, z) => { const s = side[w(Math.floor(x)) + N * w(Math.floor(z))]; return s > 0 && A.side ? A.side(x, z) : s < 0 && A.side ? -salt : s; } }); return o;
    };
  }
  // Daylight: down the gaps where the world is tidy, and through the holes where it is not.
  function light(T, year, out) { out = K.light(T, year, out); if (!T.side) return out; const L = S.light(T, year), { NC, C, HC } = S; for (let z = 0; z < NC; z++) for (let x = 0; x < NC; x++) if (!T.tidy(x * C, z * C)) for (let y = 0; y < HC; y++) { const i = 2 * (x + NC * (z + NC * y)); out[i] = L[i]; } return out; }

  const WORLDS = {
    mess: { name: "As it comes", grow: S.grow, light: S.light, who: "Nobody decides.", say: "Inside: old streets, with cable over them. Boxes, boards and rooms go wherever there is room.", life: "There is a way round everything, so people know many others, and the families mix." },
    coil: { name: "The longest line", grow: K.grow, light: K.light, who: "One plan: waste no room.", say: "Inside: one line on open ground, back and forth, in walls 6 m thick with a 2 m gap. Fourteen times the light of the messy way.", life: "A short walk gets you almost nowhere, so everybody knows few others." },
    spiral: { name: "One great coil", grow: spiral, light, who: "One plan: everything has a middle.", say: "Inside: one line wound round one middle. The way in winds too, and you never see far ahead.", life: "How far in you live says who you are. Nobody wrote that rule: it happens by itself." },
    meet: { name: "Many lines meeting", grow: meet, light, who: "Every town decides for itself.", say: "Inside: each town lays its own line, its own way, in its own colour. Nobody builds where two of them meet.", life: "The streets between the towns are the busiest, so whatever the walls say, the families mix." },
    boxes: { name: "Little boxes", grow: boxes, light, who: "Everybody decides about one box.", say: "Inside: loops in boxes, about ten seconds of light in each, stacked wherever there is a place for one. If one breaks, only one breaks.", life: "There is a street on every side, so people know many others, and the families mix." }
  };
  // A world, or two crossed: "spiral" or "spiral+mess".
  const made = {}, find = name => { const [a, b] = String(name).split("+"); if (!WORLDS[a]) return null; if (!b || !WORLDS[b] || a === b) return { key: a, ...WORLDS[a] }; const key = a + "+" + b, A = WORLDS[a], B = WORLDS[b]; return made[key] = made[key] || { key, name: A.name + ", crossed with " + B.name.toLowerCase(), grow: cross(A.grow, B.grow), light, who: A.who + " " + B.who, say: "Two worlds on one piece of ground, with an open edge between them.", life: A.life + " Over the edge: " + B.life[0].toLowerCase() + B.life.slice(1) }; };
  root.WORLDS = { finish, light, all: WORLDS, find, cross, spiral, meet, boxes }; if (typeof module !== "undefined") module.exports = root.WORLDS;
})(typeof window !== "undefined" ? window : globalThis);
