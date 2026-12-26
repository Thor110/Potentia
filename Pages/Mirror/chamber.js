// A chamber: pipes that all point at the middle, and a mirror in the middle that turns. No page and no drawing. Millimetres.
(function (root) {
  "use strict";
  const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k], unit = v => { const l = Math.hypot(...v); return v.map(x => x / l); };
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], flip = (d, n) => add(d, n, -2 * dot(d, n)), TAU = Math.PI * 2;
  const flat = n => Array.from({ length: n }, (_, i) => [Math.cos(TAU * i / n), Math.sin(TAU * i / n), 0]), grid = f => { const o = []; for (const x of [-1, 0, 1]) for (const y of [-1, 0, 1]) for (const z of [-1, 0, 1]) if (f(Math.abs(x) + Math.abs(y) + Math.abs(z))) o.push(unit([x, y, z])); return o; };
  // Where the pipes come in. Twelve is what a net of triangles has at each node when it fills space.
  const LAYOUTS = { flat4: ["4, flat", flat(4)], flat6: ["6, flat", flat(6)], cube: ["6, all round", grid(s => s === 1)], twelve: ["12, all round", grid(s => s === 2)], all: ["26, all round", grid(s => s > 0)] };
  // The thing in the middle, before it is turned: faces as [which way it faces, how far out it is].
  const GOLD = (1 + Math.sqrt(5)) / 2, DOZEN = [[0, 1, GOLD], [0, 1, -GOLD], [0, -1, GOLD], [0, -1, -GOLD]].flatMap(([a, b, c]) => [[a, b, c], [b, c, a], [c, a, b]]).map(unit);
  // Faces for a ball: 12 and 26 are even shapes, any other number is wound round it in a spiral.
  const round = many => many === 12 ? DOZEN : many === 26 ? LAYOUTS.all[1] : Array.from({ length: many }, (_, i) => { const z = 1 - (2 * i + 1) / many, r = Math.sqrt(1 - z * z), a = i * Math.PI * (3 - Math.sqrt(5)); return [r * Math.cos(a), r * Math.sin(a), z]; });
  const SHAPES = {
    plate: ["Flat, mirror both sides", () => [[[1, 0, 0], 0], [[-1, 0, 0], 0]]],
    pencil: ["Six-sided pencil", (wide, lean) => Array.from({ length: 6 }, (_, i) => { const a = TAU * i / 6, l = (i - 2.5) * lean * Math.PI / 180; return [[Math.cos(a) * Math.cos(l), Math.sin(a) * Math.cos(l), Math.sin(l)], wide / 2]; })],
    ball: ["Ball of mirrors", (wide, lean, many = 12) => round(many).map(n => [n, wide / 2])],
  };
  // Turn it round its own length, then tip it over, then swing it round.
  const turned = ([x, y, z], { turn = 0, tip = 0, swing = 0 }) => { const a = turn * Math.PI / 180, b = tip * Math.PI / 180, c = swing * Math.PI / 180; [x, y] = [x * Math.cos(a) - y * Math.sin(a), x * Math.sin(a) + y * Math.cos(a)]; [x, z] = [x * Math.cos(b) + z * Math.sin(b), z * Math.cos(b) - x * Math.sin(b)]; return [x * Math.cos(c) - y * Math.sin(c), x * Math.sin(c) + y * Math.cos(c), z]; };
  const faces = (shape, wide, lean, pose, many) => SHAPES[shape][1](wide, lean, many).map(([n, r]) => [turned(n, pose), r]);
  const EDGE = .02;                                                            // nearer edge-on than this, a flat mirror is out of the way
  // Follow the middle ray in from one pipe. Returns the points, and the pipe it leaves by, or null.
  function trace(C, from) {
    const { ports, F, R, hole, walls } = C; let p = ports[from].map(x => x * R), d = ports[from].map(x => -x), left = 1, hits = 0; const path = [p];
    for (let k = 0; k < 12; k++) {
      let best = null; const lim = 2 * R; let lo = -Infinity, hi = Infinity, by = null;
      if (F.length === 2) { const s = dot(d, F[0][0]); if (Math.abs(s) > EDGE) { const t = -dot(p, F[0][0]) / s, q = add(p, d, t); if (t > 1e-6 && Math.hypot(...q) < R * .4) best = [t, s < 0 ? F[0][0] : F[1][0]]; } }
      else { for (const [n, r] of F) { const s = dot(d, n), g = r - dot(p, n); if (Math.abs(s) < 1e-9) { if (g < 0) { lo = 1; hi = 0; } continue; } const t = g / s; if (s < 0) { if (t > lo) { lo = t; by = n; } } else hi = Math.min(hi, t); } if (lo < hi && lo > 1e-6 && lo < lim && Math.hypot(...add(p, d, lo)) < R * .9) best = [lo, by]; }
      if (best) { p = add(p, d, best[0]); d = flip(d, best[1]); left *= .9; hits++; path.push(p); continue; }
      const b = dot(p, d), t = -b + Math.sqrt(Math.max(0, b * b - dot(p, p) + R * R)); p = add(p, d, t); path.push(p);
      const u = unit(p); let to = -1; ports.forEach((v, i) => { if (Math.hypot(...add(p, v, -R)) <= hole / 2 && dot(d, v) > .996) to = i; });      // through the hole, and straight enough (5 degrees) to go down the pipe
      if (to >= 0) return { path, to, left, hits };
      if (!walls || ports.some(v => Math.hypot(...add(p, v, -R)) <= hole / 2)) return { path, to: null, left, hits };
      d = flip(d, u); left *= .9; hits++;
    }
    return { path, to: null, left, hits };
  }
  const chamber = ({ layout = "flat6", shape = "plate", wide = 7, lean = 0, pose = {}, R = 75, hole = 10, walls = false, many = 12 } = {}) => ({ ports: LAYOUTS[layout][1], F: faces(shape, wide, lean, pose, many), R, hole, walls });
  const joined = C => { const T = C.ports.map((_, i) => trace(C, i)), pairs = []; T.forEach((t, i) => { if (t.to !== null && t.to > i && T[t.to].to === i) pairs.push([i, t.to]); }); return { T, pairs }; };
  // What a set of pipes can do at all: the pairs, the ones straight across, and how many ways the mirror has to face.
  function count(ports) {
    const stops = new Map(), angles = {}; let pairs = 0, straight = 0;
    for (let i = 0; i < ports.length; i++) for (let j = i + 1; j < ports.length; j++) { pairs++; const s = add(ports[i], ports[j]), g = Math.round(Math.acos(Math.max(-1, Math.min(1, dot(ports[i], ports[j])))) * 180 / Math.PI); angles[g] = (angles[g] || 0) + 1; if (Math.hypot(...s) < 1e-9) { straight++; continue; } let n = unit(s); const f = n.find(x => Math.abs(x) > 1e-6); if (f < 0) n = n.map(x => -x); const key = n.map(x => (Math.round(x * 1e4) / 1e4 + 0).toFixed(4)).join(); stops.set(key, (stops.get(key) || 0) + 1); }
    return { pairs, straight, stops: stops.size, angles };
  }
  // How to set a flat mirror so that pipe i sees pipe j.
  function dial(ports, i, j) { const s = add(ports[i], ports[j]), D = 180 / Math.PI; if (Math.hypot(...s) < 1e-9) { const a = ports[i], n = unit(cross(a, Math.abs(a[2]) < .9 ? [0, 0, 1] : [1, 0, 0])); return { turn: 0, tip: -Math.asin(n[2]) * D, swing: Math.atan2(n[1], n[0]) * D }; } const n = unit(s); return { turn: 0, tip: -Math.asin(n[2]) * D, swing: Math.atan2(n[1], n[0]) * D }; }
  const miss = (wide, across) => wide * Math.sin(across / 2 * Math.PI / 180);   // how far a view lands from the middle of the pipe, for a face wide / 2 out and pipes `across` degrees apart
  const chain = (n, k) => ({ ways: (n - 1) ** k, left: .9 ** k });
  // The sums. Millimetres. ports: where the pipes come in. R: middle to wall. hole: width of a hole. beam: width of the light. k: chambers in a row. L: all the pipe, end to end.
  const LIGHT = 550e-6, KEEP = .9;
  function design({ ports, R = 75, hole = 10, beam = 5, k = 1, L = 1000 }) {
    const n = ports.length, turns = []; for (let i = 0; i < n; i++) for (let j = i + 1; j < n; j++) { const a = Math.acos(Math.max(-1, Math.min(1, dot(ports[i], ports[j])))); if (a < Math.PI - 1e-6) turns.push(a); }
    const near = Math.min(...turns), far = Math.max(...turns);
    return { n, pairs: n * (n - 1) / 2, straight: n / 2, near, far, ways: (n - 1) ** k, light: KEEP ** k, mirror: beam / Math.cos(far / 2), ball: hole / (2 * Math.sin(far / 2)), steady: Math.max(0, (hole - beam) / (4 * R)) * 180 / Math.PI, dots: beam * beam / (LIGHT * L), smallest: hole / (2 * Math.sin(near / 2)) };
  }
  // In a cube grid with 26 pipes at each node: the straight runs that get from here to there.
  const route = v => { const s = v.map(Math.sign), o = [0, 1, 2].sort((a, b) => Math.abs(v[b]) - Math.abs(v[a])), m = o.map(i => Math.abs(v[i])), step = c => { const d = [0, 0, 0]; o.slice(0, c).forEach(i => d[i] = s[i]); return d; }; return [[step(3), m[2]], [step(2), m[1] - m[2]], [step(1), m[0] - m[1]]].filter(r => r[1] > 0); };
  const X = { design, route, LAYOUTS, SHAPES, chamber, trace, joined, count, dial, chain, miss, turned, faces, dot, add, unit, cross }; root.CHAMBER = X; if (typeof module !== "undefined") module.exports = X;
})(typeof window !== "undefined" ? window : globalThis);
