// The Mirror, level engine: no page, no drawing, no randomness. A level is a record (LEVELS below);
// a state is one whole number per mirror (its facing, in steps); the same state always gives the same result.
(function (root) {
  "use strict";
  const LEVELS = [{
    id: "mirror-room", version: 1, title: "Four mirrors in a room",
    steps: 720,                                   // facings in a full turn: half a degree each
    room: 1.35,                                   // walls at +/- this, metres
    player: { x: 0, y: -1, facing: 0, radius: 0.23 },
    mirrors: [                                    // pivot, length; `start` is the facing the level opens with
      { name: "A", x: 1, y: -1, length: 0.5, start: 293 },
      { name: "B", x: 1, y: 1, length: 0.5, start: 419 },
      { name: "C", x: -1, y: 1, length: 0.5, start: 647 },
      { name: "D", x: -1, y: -1, length: 0.5, start: 64 }
    ],
    goal: { behind: 0.7, centre: 0.12 },          // see your back: how square-on, and how near the middle (m)
    maxBounces: 24
  }];
  const C = 299792458;
  // Follow one ray. Returns every leg, and what it ended on: "wall", "back" (a mirror's back), "player" or "lost".
  function trace(L, state, ox, oy, a) {
    let x = ox, y = oy, dx = Math.cos(a), dy = Math.sin(a), dist = 0, last = -1;
    const pts = [[x, y]], via = [], P = L.player;
    for (;;) {
      let t = Infinity, what = null, id = -1;
      if (dx) { const k = ((dx > 0 ? L.room : -L.room) - x) / dx; if (k < t) { t = k; what = "wall"; id = dx > 0 ? 0 : 2; } }
      if (dy) { const k = ((dy > 0 ? L.room : -L.room) - y) / dy; if (k < t) { t = k; what = "wall"; id = dy > 0 ? 1 : 3; } }
      for (let i = 0; i < L.mirrors.length; i++) {
        if (i === last || state[i] == null) continue;
        const m = L.mirrors[i], n = state[i] / L.steps * 2 * Math.PI, nx = Math.cos(n), ny = Math.sin(n), d = dx * nx + dy * ny;
        if (Math.abs(d) < 1e-9) continue;
        const k = ((m.x - x) * nx + (m.y - y) * ny) / d;
        if (k < 1e-9 || k >= t) continue;
        if (Math.abs((x + dx * k - m.x) * -ny + (y + dy * k - m.y) * nx) > m.length / 2) continue;
        t = k; what = d < 0 ? "mirror" : "back"; id = i;
      }
      if (via.length) {                             // you cannot see yourself without a mirror
        const px = P.x - x, py = P.y - y, b = px * dx + py * dy, h = P.radius ** 2 - (px * px + py * py - b * b);
        if (b > 0 && h > 0 && b - Math.sqrt(h) > 1e-9 && b - Math.sqrt(h) < t) { t = b - Math.sqrt(h); what = "player"; }
      }
      x += dx * t; y += dy * t; dist += t; pts.push([x, y]);
      if (what === "mirror" && via.length < L.maxBounces) {
        const n = state[id] / L.steps * 2 * Math.PI, nx = Math.cos(n), ny = Math.sin(n), d = 2 * (dx * nx + dy * ny);
        dx -= d * nx; dy -= d * ny; via.push(id); last = id; continue;
      }
      const f = P.facing, out = { what: what === "mirror" ? "lost" : what, id, x, y, dx, dy, dist, pts, via };
      if (what === "player") {
        out.behind = dx * Math.cos(f) + dy * Math.sin(f);              // 1 = exactly from behind
        out.right = (P.y - y) * dx - (P.x - x) * dy;                   // where on the body it lands, + is to the ray's right
        out.miss = Math.abs((P.x - x) * dy - (P.y - y) * dx);
      }
      return out;
    }
  }
  const eye = L => [L.player.x, L.player.y, L.player.facing];
  const look = (L, s, off = 0) => { const [x, y, f] = eye(L); return trace(L, s, x, y, f + off); };
  const wins = (L, r) => r.what === "player" && r.behind >= L.goal.behind && r.miss <= L.goal.centre;
  // Every arrangement has one address, and every address one arrangement.
  const count = L => BigInt(L.steps) ** BigInt(L.mirrors.length);
  const address = (L, s) => s.reduce((n, v) => n * BigInt(L.steps) + BigInt(v), 0n);
  const arrangement = (L, n) => { const s = [], b = BigInt(L.steps); for (let i = 0; i < L.mirrors.length; i++) { s.unshift(Number(n % b)); n /= b; } return s; };
  // Counts every winning arrangement exactly: a mirror is only branched on when the ray comes near it.
  function solutions(L) {
    let total = 0n; const routes = {};
    const go = s => {
      const r = look(L, s);
      for (let k = 1; k < r.pts.length; k++) {
        const [x0, y0] = r.pts[k - 1], [x1, y1] = r.pts[k], len = Math.hypot(x1 - x0, y1 - y0) || 1;
        let best = -1, bt = Infinity;
        L.mirrors.forEach((m, i) => {
          if (s[i] != null) return;
          const t = Math.max(0, Math.min(len, ((m.x - x0) * (x1 - x0) + (m.y - y0) * (y1 - y0)) / len));
          if (Math.hypot(x0 + (x1 - x0) * t / len - m.x, y0 + (y1 - y0) * t / len - m.y) <= m.length / 2 + 1e-9 && t < bt) { bt = t; best = i; }
        });
        if (best >= 0) { for (let v = 0; v < L.steps; v++) { const q = s.slice(); q[best] = v; go(q); } return; }
      }
      if (wins(L, r)) {
        const n = BigInt(L.steps) ** BigInt(s.filter(v => v == null).length), key = r.via.map(i => L.mirrors[i].name).join("");
        total += n; routes[key] = (routes[key] || 0n) + n;
      }
    };
    go(L.mirrors.map(() => null));
    return { total, routes };
  }
  root.MIRRORLEVEL = { LEVELS, trace, look, wins, count, address, arrangement, solutions, C };
})(typeof window !== "undefined" ? window : globalThis);
