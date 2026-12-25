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
  const COLOURS = 100;                                                       // the Mirror has these from the first day: glass fibres carry about as many now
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
    // With `n` colours, light that comes to the end is sent round again in the next colour, up to n times round. So the oldest is
    // found by going back a lap at a time. Once laps are short against the years, the rest is a sum with an exact answer.
    P.oldestOf = (t, n = 1) => {
      let x = P.oldest(t), i = 1; if (x === null) return null;
      for (; i < n && x > 0; i++) { if (tube(x) / KMY < .02 && x < end) { const y = Math.log1p(-Math.exp(-k * x)) - (n - i) * s * START / KMY; return Math.max(0, -Math.log(-Math.expm1(y)) / k); } x = P.oldest(x); }
      return x;
    };
    P.coloursFor = t0 => wins ? 1 + (Math.log1p(-Math.exp(-k * kept)) - Math.log1p(-Math.exp(-k * t0))) * KMY / START / s : null;   // about how many keep the year t0 for good
    P.layers = t => s > 0 ? tube(t) / (LAYER * s) : 0;
    P.homes = t => Math.min(1, Math.max(0, o * dug(t) - 9 * RING) / (CITY - 9 * RING)); P.rings = t => Math.min(9, o * dug(t) / RING);
    P.drawn = t => { const f = P.layers(t); return f <= 1 ? Math.pow(f, .3) : 1 + 2 * Math.log(f) / Math.log(Math.max(1.01, cap / (LAYER * s))); };   // early loops drawn larger than life, later layers squeezed into three
    P.lift = t => { const a = stay ? housed : surface; return Math.max(0, Math.min(1, (t - a) / 60)); };                  // space elevators, 60 years to raise
    P.signal = t => { const a = stay ? housed : surface; return Math.max(0, t - a - 60); };
    // The slider: three quarters of it is the building, the last quarter the far future.
    P.at = u => u <= .75 ? u / .75 * end : end * Math.pow(P.last / end, (u - .75) / .25); P.where = t => t <= end ? t / end * .75 : .75 + .25 * Math.log(t / end) / Math.log(P.last / end);
    return P;
  }
  // Book three: how big the Mirror stands. Tubes are 50 m apart both ways, so a metre of tube takes up 2,500 m^3 but
  // weighs a tonne: 0.4 kg a cubic metre, a third of the weight of air. So a Mirror made of the whole Earth is far
  // bigger than the Earth. `open` is the share of the ground left as eyes; the stack stands on the rest.
  const ME = 5.972e24, G = 6.674e-11, ROOM = 2500, THIN = 1000 / ROOM;
  function stack(km, share = 1, open = 0) {
    const m = km * 1e6, core = Math.cbrt(Math.max(0, 1 - m / ME)), top = Math.cbrt(core ** 3 + 3 * km * 1000 * ROOM / (4 * Math.PI * K.R ** 3 * share * (1 - open)));
    return { core, top, height: (top - 1) * K.R };                         // core and top in Earth radii, height in metres
  }
  // Energy to lift that much of the Earth into the stack, in joules (all Mirror, no eyes).
  function lifted(km) {
    const of = m => { const c = ME - m, r = K.R * Math.cbrt(c / ME), R = Math.cbrt(r ** 3 + 3 * m / THIN / 4 / Math.PI), a = 4 / 3 * Math.PI * THIN, q = c - a * r ** 3; return -(r ? .6 * G * c * c / r : 0) - 4 * Math.PI * G * THIN * (q * (R * R - r * r) / 2 + a * (R ** 5 - r ** 5) / 5); };
    return of(Math.min(ME, km * 1e6)) - of(0);
  }
  const power = (P, t) => (lifted(P.tube(t + .5)) - lifted(P.tube(Math.max(0, t - .5)))) / K.year, SUNLIGHT = 1361 * Math.PI * K.R ** 2;   // watts, and all the sunlight on the Earth
  // Energy in the rings that hold the stack up, in joules, if each ring is as heavy as what it carries. Lighter, faster
  // rings could do it for half as much, and no less.
  function rings(km) {
    const m = Math.min(ME, km * 1e6), s = stack(km), r = s.core * K.R, V = (s.top * K.R) ** 3 - r ** 3, n = 200; let e = 0;
    for (let i = 0; i < n; i++) { const f = (i + .5) / n; e += G * (ME - m + m * f) / Math.cbrt(r ** 3 + V * f) * m / n; } return e;
  }
  const holding = (P, t) => (rings(P.tube(t + .5)) - rings(P.tube(Math.max(0, t - .5)))) / K.year;                       // watts to start new rings, less what the old ones give back
  const until = (P, test) => { let a = 0, b = P.end; if (!test(b)) return Infinity; for (let i = 0; i < 60; i++) { const m = (a + b) / 2; test(m) ? b = m : a = m; } return b; };   // the first year something is true
  // OLAP's grid as UCBID lays it: 13 of the 26 stations on land (its first station at 20.2034 S, 75.0782 E, rolled 21.4339).
  const lay = v => { const D = Math.PI / 180, z = (p, a) => [p[0] * Math.cos(a) - p[1] * Math.sin(a), p[0] * Math.sin(a) + p[1] * Math.cos(a), p[2]], y = (p, a) => [p[0] * Math.cos(a) + p[2] * Math.sin(a), p[1], p[2] * Math.cos(a) - p[0] * Math.sin(a)]; return z(y(z(v, 21.4339 * D), 110.2034 * D), 75.0782 * D); };
  // Ground kept for OLAP's cities: the cells nearest its 26 stations, as many as its share.
  function ground(B, mirror, stations = STATIONS) {
    const n = Math.round((1 - mirror) * B.N), d = Array.from({ length: B.N }, (_, i) => [i, Math.max(...stations.map(q => { const c = B.middle(i); return q[0] * c[0] + q[1] * c[1] + q[2] * c[2]; }))]);
    return new Set(d.sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, n).map(x => x[0]));
  }
  // One whole number for every map: planet, share, doubling and moment, in that order of size. Every number from 0 up
  // to the last is a map, and every map has one. A later version with more settings gets a new name, so old numbers keep.
  const NAME = "mirror-map-v1", SHARES = 1001n, TWICE = 91n, MOMENTS = 10001n, PLANETS = 1n << 32n, COUNT = PLANETS * SHARES * TWICE * MOMENTS;
  const number = ({ planet = 0, share = 1000, twice = 20, moment = 0 }) => ((BigInt(planet) * SHARES + BigInt(1000 - share)) * TWICE + BigInt(twice >= 20 ? twice - 20 : twice + 71)) * MOMENTS + BigInt(moment);
  const read = v => { let n = BigInt(v); if (n < 0n || n >= COUNT) return null; const moment = Number(n % MOMENTS); n /= MOMENTS; const w = Number(n % TWICE); n /= TWICE; return { planet: Number(n / SHARES), share: 1000 - Number(n % SHARES), twice: w <= 80 ? w + 20 : w - 71, moment }; };
  // The second version: grown from one point, with eyes left open. It adds where it starts (one of 1,536 places) and how
  // much ground is left as eyes (tenths of a per cent, 0 to 100). Number 0 is the map the page opens with. Anything that
  // changes what a number shows (earth.js, or the weights in ground.js) needs a version 3.
  const NAME2 = "mirror-map-v2", STARTS = 1536n, EYES = 101n, FIRST = 1393, COUNT2 = COUNT * STARTS * EYES;
  const number2 = ({ start = FIRST, eyes = 30, planet = 0, ...m }) => ((BigInt(planet) * STARTS + BigInt((start - FIRST + 1536) % 1536)) * EYES + BigInt((eyes + 71) % 101)) * (COUNT / PLANETS) + number(m);
  const read2 = v => { let n = BigInt(v); if (n < 0n || n >= COUNT2) return null; const one = COUNT / PLANETS, m = read(n % one); n /= one; const e = Number(n % EYES); n /= EYES; return { ...m, planet: Number(n / STARTS), start: (Number(n % STARTS) + FIRST) % 1536, eyes: (e + 30) % 101 }; };
  // The map as a personal dimension for Potentia Sieve (its world file, version 2, as Sieve itself writes it). The six
  // faces of the planet are laid flat, three by two. High ground is what the loops enclose, so to walk the edge of the
  // high ground is to walk the Mirror. OLAP's city ground is left low, with a bookcase at each city's heart.
  function world(B, steps, { skip = null, homes = 0, number: id = 0n, high = 9, eyes = null } = {}) {
    const n = Math.round(Math.sqrt(B.N / 6)), up = new Set(), X = c => { const f = Math.floor(c / (n * n)), k = c % (n * n); return [((f % 3) * n + Math.floor(k / n)) * 3 - 31, (Math.floor(f / 3) * n + k % n) * 3 - 21]; };
    const put = (x, z) => up.add(x + " " + z), near = (a, b) => { const [x, z] = X(a), [u, v] = X(b), dx = u - x, dz = v - z; return Math.floor(a / (n * n)) === Math.floor(b / (n * n)) && Math.abs(dx) + Math.abs(dz) === 3 ? [dx / 3, dz / 3, x, z] : null; };
    for (const s of B.steps.slice(0, Math.min(steps, B.steps.filter(q => q.L === 0).length))) {
      if (s.kind !== "join") { const [x, z] = X(s.cells.at(-1)); for (const i of [0, 1]) for (const j of [0, 1]) put(x + i, z + j); }
      if (s.cells.length > 1) { const e = near(...s.cells); if (e) { const [dx, dz, x, z] = e; for (const i of [0, 1]) dx ? put(dx > 0 ? x + 2 : x - 1, z + i) : put(x + i, dz > 0 ? z + 2 : z - 1); } }
    }
    const out = ["sieve-personal-world-v2", "seed " + (id % (1n << 64n))], c = [...up].map(k => k.split(" ").map(Number)).sort((a, b) => a[0] - b[0] || a[1] - b[1]);
    const tall = new Set(); for (const q of eyes || []) { const [x, z] = X(q); for (const i of [0, 1]) for (const j of [0, 1]) tall.add((x + i) + " " + (z + j)); }    // an eye is a tower
    for (const [x, z] of c) out.push(`ground ${x * 10} ${z * 10} ${tall.has(x + " " + z) ? high * 2 : high}`);
    if (skip && homes > 0) for (const q of [...skip].sort((a, b) => a - b).slice(0, Math.ceil(Math.min(skip.size, 60) * homes))) { const [x, z] = X(q); out.push(`place bookcase ${x * 10 + 5} 0 ${z * 10 + 5} 0 0 0 physics`); }
    return out.join("\n") + "\n";
  }
  // Where the sea goes, for a world that is all Mirror. It is held in tanks from when the last sea floor is covered, and goes up from
  // when the elevators are ready, twice as fast every 20 years, like everything else. `share` is of the whole sea, in the order it goes.
  const SEA = { volume: 1.335e9, mass: 1.38e21, tanks: 2412, start: 2472, end: 2800, parts: [["the first homes", .001], ["the Moon", .01], ["Mars", .15], ["homes in space", .836], ["kept, for the fish", .003]] };
  const sea = year => { const up = 1 - SEA.parts[4][1], gone = year < SEA.start ? 0 : Math.min(up, up * 2 ** ((year - SEA.end) / 20)); let sum = 0, to = null; for (const [n, s] of SEA.parts.slice(0, 4)) { sum += s; if (!to && gone < sum - 1e-9) to = n; } return { gone, to: year < SEA.start ? null : to, done: year >= SEA.end }; };
  const sharp = (across, ly) => 1.22 * K.lambda / across * ly * K.c * K.year;                                    // metres of detail
  root.MAP = { NOW, START, LAYER, CITY, KMY, WHOLE, STATIONS, RINGS, GEO: 42164000 / K.R, plan, ground, sharp, NAME, COUNT, number, read, world, stack, lifted, power, rings, holding, SUNLIGHT, until, lay, NAME2, COUNT2, FIRST, number2, read2, COLOURS, SEA, sea };
})(typeof window !== "undefined" ? window : globalThis);
