// The tidy answer: the longest line in the least room, and nobody's mess. No page and no drawing.
// One line, laid back and forth beside itself into walls, a layer at a time, with a gap left between them for air, repairs and you.
// Every town has the same line: it leaves one piece of ground where it comes into the next, so along each strip of land there is only one.
// It gives back the same things as STREET.grow (street.js), so the same page can draw it and the same feet can walk in it.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), { N, H, C, NC, HC, START } = S, NEVER = 1e9;
  const RULES = { wall: 6, gap: 2, tall: 44, lap: 10, fall: NEVER, back: 190, drop: 0 };   // metres thick, metres between, metres high at the end, years for each metre up, the year it starts to be taken back, and how long that takes
  const LIGHT = 299792458, YEAR = 31557600, GLASS = 1.468, ACROSS = .25e-3, NEAT = Math.PI / 2 / Math.sqrt(3), HOP = 80e3;   // the glass slows light by this much; a thread with its coat, metres; the best circles can fill; metres between boosts
  const thread = NEAT / (Math.PI / 4 * ACROSS * ACROSS), seconds = m3 => m3 * thread * GLASS / LIGHT;                       // metres of thread in a cubic metre, and seconds of light
  function grow(seed = 0, rules = {}) {
    // The ground is the same ground as in the other kinds: only the town is left out of it.
    const R = { ...RULES, ...rules }, G = S.grow(seed, { drop: R.drop, most: 0 }), born = new Float32Array(N * N * H).fill(NEVER), gone = new Float32Array(born.length).fill(NEVER), parts = G.parts.filter(p => p.kind === 4), lamps = [], step = R.wall + R.gap, rows = N / step, far = N - R.gap;
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) for (let y = 0, h = G.land(x, z); y < h; y++) born[x + N * (z + N * y)] = 0;
    // Where the line goes: down one row, across, up the next, across, and out into the next piece of ground.
    const path = []; for (let i = 0; i < rows; i++) { const n = [], x = i * step; for (let z = 0; z < far; z += R.wall) n.push([x, z, R.wall, R.wall]); if (i % 2) n.reverse(); path.push(...n, [x + R.wall, i % 2 ? 0 : far - R.wall, R.gap, R.wall]); }
    const low = path.map(([x, z, a, c]) => { let l = H; for (let k = 0; k < c; k++) for (let i = 0; i < a; i++) l = Math.min(l, G.land(x + i, z + k)); return l; }), all = path.length * R.tall, top = new Int16Array(N * N);
    for (let j = 0; j < R.tall; j++) path.forEach(([x, z, a, c], i) => {
      const year = START + 1 + (j + i / path.length) * R.lap; if (year >= R.fall) return; const off = R.fall < NEVER ? R.fall + (1 - (j * path.length + i) / all) * R.back : NEVER, y = low[i] + j;
      parts.push({ kind: 5, x, y, z, a, b: 1, c, year, gone: off, tint: (j % 12 + .5) / 12 }); for (let k = 0; k < c; k++) for (let q = 0; q < a; q++) { const m = x + q + N * (z + k + N * y); if (born[m] !== 0) { born[m] = year; gone[m] = off; } }
      if (a === R.wall && j % 9 === 3 && (z / R.wall) % 2 === 1) lamps.push({ x: x + R.wall, y, z: z + 3, year, gone: off, warm: 1.7 });
    });
    for (const p of parts) if (p.kind === 4) p.gone = NEVER; const by = (a, b) => a.year - b.year; parts.sort(by); lamps.sort(by);
    const solid = (x, y, z, year) => { if (y < 0) return true; if (y >= H) return false; const i = S.w(Math.floor(x)) + N * (S.w(Math.floor(z)) + N * Math.floor(y)); return born[i] <= year && gone[i] > year; };
    const room = year => { let v = 0; for (const p of parts) if (p.kind === 5 && p.year <= year && p.gone > year) v += p.a * p.b * p.c; return v; };                                                  // cubic metres of line, here, in this year
    return { seed, parts, lines: [], cables: [], boxes: [], lamps, born, gone, solid, room, path, land: G.land, built: () => false, wet: G.wet, tell: year => { const v = room(year), s = seconds(v), h = s / 3600; return v ? `The line on this ground so far: ${(v * thread / LIGHT / 3600).toFixed(h < 10 ? 1 : 0)} light hours long. Light takes ${h.toFixed(h < 10 ? 1 : 0)} hours to go through it, with ${Math.round(v * thread / HOP / 1e5) / 10} million boosts on the way.` : "There is no line here in this year."; } };
  }
  // Daylight comes down the gaps, and off the glass on each side. The lamps are as in the street.
  function light(T, year, out) {
    out = S.light(T, year, out); const top = new Uint8Array(NC * NC); for (let z = 0; z < NC; z++) for (let x = 0; x < NC; x++) { let y = H - 1; while (y >= 0 && !T.solid(x * C, y, z * C, year)) y--; top[x + NC * z] = y + 1; }
    const w = v => (v + NC) % NC; for (let z = 0; z < NC; z++) for (let x = 0; x < NC; x++) { const side = Math.max(Math.min(top[w(x - 1) + NC * z], top[w(x + 1) + NC * z]), Math.min(top[x + NC * w(z - 1)], top[x + NC * w(z + 1)])), own = top[x + NC * z]; for (let y = 0; y < HC; y++) { const at = y * C + 1, d = Math.max(0, side - at); out[2 * (x + NC * (z + NC * y))] = at < own ? 0 : 255 * 4 / (4 + d * .3); } }
    return out;
  }
  root.COIL = { RULES, grow, light, thread, seconds, NEAT, LIGHT, YEAR, GLASS, HOP }; if (typeof module !== "undefined") module.exports = root.COIL;
})(typeof window !== "undefined" ? window : globalThis);
