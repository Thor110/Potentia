// The whole Earth, from now to the far future: how much of the digging goes to the Mirror and how much to OLAP, and
// what stands when. No page and no drawing. Years are counted from 2026.
(function (root) {
  "use strict";
  const M = root.MIRROR, S = root.LINK.spec(), K = M.K, NOW = 2026, KMY = K.c * K.year / 1000;                 // km of path in a light-year
  const START = 100 * 15 * 365.25 / 1000;                                  // km of tube a year to begin with: 100 machines, 15 m a day each
  const BORE = S.rock / 20 / 1e9;                                          // km^3 dug for each km of tunnel
  const LAYER = M.layer(50) * K.c / 1000, CRUST = 2930 * KMY, WHOLE = M.holds(5.972e24) * K.c / 1000;          // km of path
  const RING = 2 * Math.PI * K.R / 1000, CITY = 9 * RING + K.olapRock / BORE;                                // OLAP's nine rings, then room for everyone
  const STATIONS = []; for (const x of [-1, 0, 1]) for (const y of [-1, 0, 1]) for (const z of [-1, 0, 1]) if (x || y || z) { const l = Math.hypot(x, y, z); STATIONS.push([x / l, y / l, z / l]); }
  const RINGS = [[1, 0, 0], [0, 1, 0], [0, 0, 1], [1, 1, 0], [1, -1, 0], [1, 0, 1], [1, 0, -1], [0, 1, 1], [0, 1, -1]];
  // `mirror` is the Mirror's share of the digging and of the ground, 0 to 1; `twice` is years for the digging to double.
  function plan({ mirror = 1, twice = 20 } = {}) {
    const s = mirror, o = 1 - s, k = Math.LN2 / twice, dug = t => START / k * (Math.exp(k * t) - 1), when = km => Math.log(1 + km * k / START) / k;
    const housed = o > 0 ? when(CITY / o) : Infinity, surface = s > 0 ? when(LAYER) : Infinity, stay = housed <= surface;   // both fill their own share of the ground
    const cap = s > 0 ? (stay ? CRUST * s : WHOLE) : 0, end = s > 0 ? when(cap / s) : Math.max(housed * 1.3, 50);
    const rate = s > 0 ? Math.log(KMY / s / START) / k : Infinity, wins = rate < end;                              // the year it grows by a light-year a year
    const tube = t => Math.min(cap, s * dug(t)), kept = wins ? rate - tube(rate) / KMY : Infinity;
    const P = { mirror: s, twice, housed, surface, stay, cap, end, rate, wins, kept, tube, last: s > 0 ? Math.max(end + 1, cap / KMY + (wins ? kept : end)) : 1e4 };
    P.light = t => tube(t) / KMY;                                          // years of light it could hold
    P.oldest = t => s > 0 ? Math.max(0, wins && t > rate ? Math.max(kept, t - cap / KMY) : t - tube(t) / KMY) : null;     // the oldest moment still inside it
    P.layers = t => s > 0 ? tube(t) / (LAYER * s) : 0;
    P.homes = t => Math.min(1, Math.max(0, o * dug(t) - 9 * RING) / (CITY - 9 * RING)); P.rings = t => Math.min(9, o * dug(t) / RING);
    P.drawn = t => { const f = P.layers(t); return f <= 1 ? Math.pow(f, .3) : 1 + 2 * Math.log(f) / Math.log(Math.max(1.01, cap / (LAYER * s))); };   // early loops drawn larger than life, later layers squeezed into three
    P.lift = t => { const a = stay ? housed : surface; return Math.max(0, Math.min(1, (t - a) / 60)); };                  // space elevators, 60 years to raise
    P.signal = t => { const a = stay ? housed : surface; return Math.max(0, t - a - 60); };
    // The slider: three quarters of it is the building, the last quarter the far future.
    P.at = u => u <= .75 ? u / .75 * end : end * Math.pow(P.last / end, (u - .75) / .25); P.where = t => t <= end ? t / end * .75 : .75 + .25 * Math.log(t / end) / Math.log(P.last / end);
    return P;
  }
  // Ground kept for OLAP's cities: the cells nearest its 26 stations, as many as its share.
  function ground(B, mirror) {
    const n = Math.round((1 - mirror) * B.N), d = Array.from({ length: B.N }, (_, i) => [i, Math.max(...STATIONS.map(q => { const c = B.middle(i); return q[0] * c[0] + q[1] * c[1] + q[2] * c[2]; }))]);
    return new Set(d.sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, n).map(x => x[0]));
  }
  // One whole number for every map: planet, share, doubling and moment, in that order of size. Every number from 0 up
  // to the last is a map, and every map has one. A later version with more settings gets a new name, so old numbers keep.
  const NAME = "mirror-map-v1", SHARES = 1001n, TWICE = 91n, MOMENTS = 10001n, PLANETS = 1n << 32n, COUNT = PLANETS * SHARES * TWICE * MOMENTS;
  const number = ({ planet = 0, share = 1000, twice = 20, moment = 0 }) => ((BigInt(planet) * SHARES + BigInt(1000 - share)) * TWICE + BigInt(twice >= 20 ? twice - 20 : twice + 71)) * MOMENTS + BigInt(moment);
  const read = v => { let n = BigInt(v); if (n < 0n || n >= COUNT) return null; const moment = Number(n % MOMENTS); n /= MOMENTS; const w = Number(n % TWICE); n /= TWICE; return { planet: Number(n / SHARES), share: 1000 - Number(n % SHARES), twice: w <= 80 ? w + 20 : w - 71, moment }; };
  // The map as a personal dimension for Potentia Sieve (its world file, version 2, as Sieve itself writes it). The six
  // faces of the planet are laid flat, three by two. High ground is what the loops enclose, so to walk the edge of the
  // high ground is to walk the Mirror. OLAP's city ground is left low, with a bookcase at each city's heart.
  function world(B, steps, { skip = null, homes = 0, number: id = 0n, high = 9 } = {}) {
    const n = Math.round(Math.sqrt(B.N / 6)), up = new Set(), X = c => { const f = Math.floor(c / (n * n)), k = c % (n * n); return [((f % 3) * n + Math.floor(k / n)) * 3 - 31, (Math.floor(f / 3) * n + k % n) * 3 - 21]; };
    const put = (x, z) => up.add(x + " " + z), near = (a, b) => { const [x, z] = X(a), [u, v] = X(b), dx = u - x, dz = v - z; return Math.floor(a / (n * n)) === Math.floor(b / (n * n)) && Math.abs(dx) + Math.abs(dz) === 3 ? [dx / 3, dz / 3, x, z] : null; };
    for (const s of B.steps.slice(0, Math.min(steps, B.steps.filter(q => q.L === 0).length))) {
      if (s.kind === "loop") { const [x, z] = X(s.cells[0]); for (const i of [0, 1]) for (const j of [0, 1]) put(x + i, z + j); }
      else { const e = near(...s.cells); if (e) { const [dx, dz, x, z] = e; for (const i of [0, 1]) dx ? put(dx > 0 ? x + 2 : x - 1, z + i) : put(x + i, dz > 0 ? z + 2 : z - 1); } }
    }
    const out = ["sieve-personal-world-v2", "seed " + (id % (1n << 64n))], c = [...up].map(k => k.split(" ").map(Number)).sort((a, b) => a[0] - b[0] || a[1] - b[1]);
    for (const [x, z] of c) out.push(`ground ${x * 10} ${z * 10} ${high}`);
    if (skip && homes > 0) for (const q of [...skip].sort((a, b) => a - b).slice(0, Math.ceil(Math.min(skip.size, 60) * homes))) { const [x, z] = X(q); out.push(`place bookcase ${x * 10 + 5} 0 ${z * 10 + 5} 0 0 0 physics`); }
    return out.join("\n") + "\n";
  }
  const sharp = (across, ly) => 1.22 * K.lambda / across * ly * K.c * K.year;                                    // metres of detail
  root.MAP = { NOW, START, LAYER, CITY, KMY, WHOLE, STATIONS, RINGS, GEO: 42164000 / K.R, plan, ground, sharp, NAME, COUNT, number, read, world };
})(typeof window !== "undefined" ? window : globalThis);
