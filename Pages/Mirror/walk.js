// The walkable link: what is where, and when. Everything in the place is a function of the moment, so any moment can
// be visited again. No page and no drawing here. Metres and seconds; x across, y up, z along the tunnel.
(function (root) {
  "use strict";
  const K = root.LINK, M = root.MIRROR, REF = 0.99999, LAP = M.ring().delay, SLIDE = 14;           // the real slide takes about an hour
  const ROOMS = { tunnel: [1.75, 2.75, -40, .8], front: [1.95, 9.5, .4, 2], aisle: [6.1, 9.5, .4, 13.5], boxdoor: [9.2, 11.2, 6.5, 7.1],
    box: [10.75, 13.85, 3.6, 10.2], jointdoor: [7.8, 8.4, 13.2, 15], joint: [6.5, 9.5, 14.75, 19.4] };
  const SPOT = { carriage: [9.4, 3.4], keypad: [8.9, 13.5], splice: [9.4, 16.2], phone: [6.6, 18.4] };
  const BEFORE = 60;                                                                            // the cameras went on a minute before you came in
  const mix = (a, b, k) => a + (b - a) * k, inside = (r, x, z) => x >= r[0] && x <= r[1] && z >= r[2] && z <= r[3];
  const pose = (x, z, yaw, far = 0, arm = 0, pitch = 0) => ({ x, z, yaw, far, arm, pitch });
  // The other worker: writes up the door number, wipes it off, and goes through to the joint room.
  const ROUTE = [[-60, 9.1, 10.9, 0], [-18, 9.1, 10.9, 0], [-12, 9.1, 12.6, 0], [-10, 8.1, 12.6, 1], [-6, 8.1, 16.5, 1], [-3, 7, 18.3, 1.2], [0, 7, 18.4, Math.PI]];
  function create({ code } = {}) {
    const W = { code: String(code ?? 1000 + Math.floor(Math.random() * 9000)), path: [], pulls: [], doors: [], joins: [], calls: [], things: [], start: -BEFORE };
    const flip = (list, t) => { let on = false; for (const e of list) if (e <= t) on = !on; return on; };
    // You, at any moment since you came in. Your path is kept ten times a second.
    W.record = (t, p) => {
      const l = W.path[W.path.length - 1]; if (l && t - l.t < .1) return;
      W.path.push({ t, x: p.x, z: p.z, yaw: p.yaw, pitch: p.pitch || 0, arm: p.arm || 0, far: l ? l.far + Math.hypot(p.x - l.x, p.z - l.z) : 0 });
    };
    W.you = t => {
      const P = W.path; if (!P.length || t < P[0].t) return null;
      let a = 0, b = P.length - 1; if (t >= P[b].t) return P[b];
      while (b - a > 1) { const m = (a + b) >> 1; if (P[m].t <= t) a = m; else b = m; }
      const p = P[a], q = P[b], k = (t - p.t) / (q.t - p.t), r = { t };
      for (const i of ["x", "z", "yaw", "pitch", "arm", "far"]) r[i] = mix(p[i], q[i], k); return r;
    };
    W.worker = t => {
      let i = 0; while (i < ROUTE.length - 2 && ROUTE[i + 1][0] <= t) i++;
      const a = ROUTE[i], b = ROUTE[i + 1], k = Math.max(0, Math.min(1, (t - a[0]) / (b[0] - a[0]))), x = mix(a[1], b[1], k), z = mix(a[2], b[2], k);
      const go = Math.hypot(b[1] - a[1], b[2] - a[2]) > .8, yaw = go ? Math.atan2(b[1] - a[1], b[2] - a[2]) : t < -11 ? Math.PI / 2 : Math.PI;
      return pose(x, z, yaw, go ? k * Math.hypot(b[1] - a[1], b[2] - a[2]) : 0, t > -18 && t < -12 ? .7 + .3 * Math.sin(t * 7) : 0);
    };
    // Blueton's own viewer, in a box like yours, one ring away.
    W.blue = t => pose(12.3 + .35 * Math.sin(t * .31), 7.3, .25 * Math.sin(t * .23), 0, Math.sin(t * .4) > .55 ? 1 : 0);
    W.board = t => t < -14;                                   // is the number still on the board?
    W.door = t => t < -4 || W.doors.some(e => e <= t);
    W.carriage = t => { let s = 0; for (const e of W.pulls) if (e.t <= t) s = mix(e.from, 1 - e.from, Math.min(1, (t - e.t) / SLIDE)); return s; };
    W.through = t => 1 - K.blocked(-1.95 + 3.9 * W.carriage(t));
    W.joined = t => flip(W.joins, t); W.closed = t => flip(W.calls, t);
    W.thing = t => W.things.filter(o => o.from <= t && t < o.to);
    // What the box shows at time t after `laps` laps: whose back, from when, and how much light is left.
    W.window = (t, laps) => {
      const joined = W.joined(t), closed = joined && W.closed(t), rounds = laps * (closed ? 2 : 1);
      return { who: joined && !closed ? "blue" : "you", then: t - rounds * LAP, ago: rounds * LAP, light: REF ** (4000 * rounds) };
    };
    // Things you can do. All of them happen now, whatever moment the goggles show.
    W.near = (x, z) => { let best = null, d = 1.5; for (const [k, p] of Object.entries(SPOT)) { const e = Math.hypot(x - p[0], z - p[1]); if (e < d) { d = e; best = k; } } return best; };
    W.pull = t => { const l = W.pulls[W.pulls.length - 1]; if (l && t - l.t < SLIDE) return false; W.pulls.push({ t, from: Math.round(W.carriage(t)) }); return true; };
    W.unlock = (t, c) => { if (String(c).trim() !== W.code) return false; if (!W.doors.length) W.doors.push(t); return true; };
    W.join = t => W.joins.push(t); W.call = t => W.calls.push(t);
    W.beside = (t, x, z) => W.thing(t).find(o => Math.hypot(o.x - x, o.z - z) < 1.3);
    W.leave = (t, x, z) => { W.things.push({ x, z, from: t, to: Infinity, hue: W.things.length % 5 }); };
    W.take = (t, x, z) => { const o = W.beside(t, x, z); if (o) o.to = t; return !!o; };
    // Walls are solid now, even if the goggles show a moment when a door stood open.
    W.free = (t, x, z) => Object.entries(ROOMS).some(([k, r]) => inside(r, x, z) && (k !== "jointdoor" || W.doors.some(e => e <= t)));
    W.step = (t, p, dx, dz) => { const n = Math.max(1, Math.ceil(Math.hypot(dx, dz) / .05)); for (let i = 0; i < n; i++) { if (W.free(t, p.x + dx / n, p.z)) p.x += dx / n; if (W.free(t, p.x, p.z + dz / n)) p.z += dz / n; } return p; };
    // A way from here to there that keeps off the walls, as a short list of corners; null if a door is shut.
    W.route = (t, p, to) => {
      const G = .25, w = 60, h = 244, id = (x, z) => Math.round((z + 41) / G) * w + Math.round(x / G), X = i => i % w * G, Z = i => Math.floor(i / w) * G - 41, clear = (ax, az, bx, bz) => { const n = Math.ceil(Math.hypot(bx - ax, bz - az) / .05); for (let i = 0; i <= n; i++) if (!W.free(t, ax + (bx - ax) * i / (n || 1), az + (bz - az) * i / (n || 1))) return false; return true; };
      if (clear(p.x, p.z, ...to)) return [to];
      const from = new Map(), q = [], pick = (x, z) => { let b = -1, d = 1.2; for (let i = 0; i < w * h; i++) { const e = Math.hypot(X(i) - x, Z(i) - z); if (e < d && W.free(t, X(i), Z(i)) && clear(x, z, X(i), Z(i))) { d = e; b = i; } } return b; }, a = pick(p.x, p.z), b = pick(...to); if (a < 0 || b < 0) return null;
      q.push(a); from.set(a, -1); for (let k = 0; k < q.length && !from.has(b); k++) for (const s of [1, -1, w, -w]) { const c = q[k] + s; if (c >= 0 && c < w * h && !from.has(c) && W.free(t, X(c), Z(c)) && clear(X(q[k]), Z(q[k]), X(c), Z(c))) { from.set(c, q[k]); q.push(c); } }
      if (!from.has(b)) return null; const l = [to]; for (let c = b; c >= 0; c = from.get(c)) l.unshift([X(c), Z(c)]);
      const out = []; let at = [p.x, p.z]; for (let i = 0; i < l.length;) { let k = i; for (let j = l.length - 1; j > i; j--) if (clear(...at, ...l[j])) { k = j; break; } out.push(l[k]); at = l[k]; i = k + 1; } return out;
    };
    W.inBox = p => inside([10.5, 14.1, 3.3, 10.6], p.x, p.z);
    // Jobs, ticked off as they are done. `then` is the moment the goggles show.
    const facing = (p, x, z) => { const a = Math.atan2(x - p.x, z - p.z) - p.yaw; return Math.cos(a) > .8; };
    W.done = {};
    W.check = (now, then, p, laps) => {
      const D = W.done, v = W.window(then, laps), looking = W.inBox(p) && Math.cos(p.yaw) > .8, me = W.you(then);
      if (looking && v.who === "you" && W.you(v.then)) D.back = 1;
      if (W.pulls.some(e => now - e.t >= SLIDE)) D.mirror = 1;
      if (now - then > 3 && me && Math.hypot(me.x - p.x, me.z - p.z) < 1.8 && facing(p, me.x, me.z)) D.meet = 1;
      if (W.thing(then).some(o => o.to <= now && Math.hypot(o.x - p.x, o.z - p.z) < 2.5 && facing(p, o.x, o.z))) D.lantern = 1;
      if (W.doors.length) D.door = 1;
      if (looking && v.who === "blue") D.blue = 1;
      return D;
    };
    return W;
  }
  root.WALK = { create, ROOMS, SPOT, BEFORE, LAP, SLIDE };
})(typeof window !== "undefined" ? window : globalThis);
