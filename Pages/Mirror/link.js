// One 20 km link of the ring: its figures, a mirror swap, and the splice of two loops. No page, no drawing.
(function (root) {
  "use strict";
  const D = 3.7, L = 20000, BORE = 4.7, TUNNEL = 7.7, c = 299792458, lambda = 550e-9, E = 200e9, nu = 0.3;
  const spec = () => {
    const f = L / 2, th = Math.PI / 4, area = Math.PI / 4 * D * D * Math.SQRT2, view = D * D / L, dot = 1.22 * lambda / D;
    const wall = 0.015, gas = 1e-7, C = 121 * BORE ** 3;                                   // ASSUMED wall and outgassing
    return {
      inFlight: L / c, volume: Math.PI / 4 * BORE ** 2 * L, air: Math.PI / 4 * BORE ** 2 * L * 1.225,
      mirrorLong: D * Math.SQRT2, mirrorArea: area, mirrorMass: area * 250,                 // 250 kg/m^2 ASSUMED
      radiusAcross: 2 * f * Math.cos(th), radiusAlong: 2 * f / Math.cos(th),
      bend: 360 / 2000, dot, point: dot / 10 / Math.sqrt(4000) / 2,                         // a tenth of a dot in all, errors random
      plainWall: BORE * Math.cbrt(3 * 101325 * (1 - nu * nu) / 2 / E), tubePerMetre: Math.PI * BORE * wall * 7850,
      stretch: 12e-6 * L, rock: Math.PI / 4 * TUNNEL ** 2 * L,
      midPressure: gas * Math.PI * BORE * L * L / 8 / C, endPump: gas * Math.PI * BORE * L / 2 / 0.004,
      power: view ** 2 * (Math.PI / 4) ** 2 * 50000 * 0.5 / Math.PI / 683,
      dig: L / 2 / 15 / 365.25, ringDig: 2000 * L / (100 * 15) / 365.25                     // 15 m a day a machine
    };
  };
  // Share of the beam blocked by the seam between two mirror pairs, `x` metres from the beam's centre.
  const chord = (x, r) => Math.abs(x) >= r ? 0 : 2 * Math.sqrt(r * r - x * x);
  const blocked = (x, seam = 0.01) => chord(x, D / 2) * seam / (Math.PI / 4 * D * D);
  const half = x => { const r = D / 2, u = Math.max(-1, Math.min(1, x / r)); return 0.5 + (u * Math.sqrt(1 - u * u) + Math.asin(u)) / Math.PI; }; // share of the beam to the left of x
  // A ray through a chamber, by reflection alone. The spare pair sits `slide` metres across; `roll` moves the curved
  // mirror along its own arc instead of straight. Returns the ray's direction after the pair.
  function chamber(y, slide, roll) {
    const R = spec().radiusAcross, a = roll ? 0 : slide;      // sliding straight moves the curve's centre; rolling doesn't
    const slope = (y - a) / R, n = [-Math.SQRT1_2, slope, -Math.SQRT1_2], k = Math.hypot(...n), m = n.map(v => v / k), q = [-m[0], 0, 0];
    const d = [1, 0, 0], s = 2 * (d[0] * m[0]); const v = d.map((x, i) => x - s * m[i]);        // curved mirror: forward to down
    const w = [Math.SQRT1_2, 0, Math.SQRT1_2], t = 2 * (v[0] * w[0] + v[2] * w[2]); void q;
    return v.map((x, i) => x - t * w[i]);                                                      // flat mirror: down to forward
  }
  // Two loops that share a chamber. Light moves one place a tick. A box takes what arrives and sends its own.
  function towns(na, nb) {
    const T = { t: 0, joined: false, a: { n: na, open: true, see: null, light: Array(na).fill(null) }, b: { n: nb, open: true, see: null, light: Array(nb).fill(null) }, lost: 0 };
    T.tick = () => {
      const { a, b } = T, ea = a.light.pop(), eb = b.light.pop(); a.light.unshift(T.joined ? eb : ea); b.light.unshift(T.joined ? ea : eb); T.t++;
      for (const [k, o] of [["a", a], ["b", b]]) { const i = o.n >> 1; if (o.open) { o.see = o.light[i]; o.light[i] = { who: k, t: T.t }; } else o.see = null; }
    };
    return T;
  }
  root.LINK = { D, L, BORE, TUNNEL, spec, blocked, half, chamber, towns };
})(typeof window !== "undefined" ? window : globalThis);
