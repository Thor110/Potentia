// The people. No page and no drawing.
// The same few rules in every world, and none of them knows which world it is in:
//   You know whoever lives within a short walk. You have children with somebody you know. Children settle near where they were born.
// The streets decide how far a short walk gets you, and everything else comes from that. The same town always has the same people.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), { N, H, START, w } = S, M2 = N * N;
  const RULES = { each: 60, step: 25, walk: 40, settle: 20, apart: 3, families: 24, from: START - 75, to: 3300 };                   // assumed: people born in each step of so many years, how far a short walk is, how far from a parent a child settles, metres between front doors, and families at the start
  const random = seed => { let a = seed >>> 0; return () => { a = a + 0x6d2b79f5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  // Where a person can stand on the ground in one year.
  const open = (T, year, out = new Uint8Array(M2)) => { for (let i = 0; i < M2; i++) { const x = i % N, z = i / N | 0, g = T.land(x, z); out[i] = !T.wet(x, z) && !T.solid(x, g, z, year) && !T.solid(x, g + 1, z, year) ? 1 : 0; } return out; };
  const heights = T => { const g = new Uint8Array(M2); for (let i = 0; i < M2; i++) g[i] = T.land(i % N, i / N | 0); return g; };
  // How far everywhere is from one place, on foot, up to `most` metres. `list` is what was reached, nearest first; `via` leads back.
  function walker(g) {
    const far = new Int16Array(M2), mark = new Int32Array(M2), via = new Int32Array(M2), list = new Int32Array(M2); let now = 0;
    return (ok, from, most, stop = -1) => { now++; let head = 0, n = 0; if (ok[from]) { list[n++] = from; mark[from] = now; far[from] = 0; via[from] = -1; } while (head < n) { const c = list[head++]; if (c === stop || far[c] >= most) { if (c === stop) break; continue; } const x = c % N, z = c / N | 0; for (let d = 0; d < 4; d++) { const j = d === 0 ? (x + 1) % N + N * z : d === 1 ? (x + N - 1) % N + N * z : d === 2 ? x + N * ((z + 1) % N) : x + N * ((z + N - 1) % N); if (mark[j] === now || !ok[j] || Math.abs(g[j] - g[c]) > 1) continue; mark[j] = now; far[j] = far[c] + 1; via[j] = c; list[n++] = j; } } return { n, list, far, via, has: i => mark[i] === now }; };
  }
  const nearest = (ok, i) => { if (ok[i]) return i; const x = i % N, z = i / N | 0; for (let r = 1; r < N / 2; r++) for (let k = -r; k <= r; k++) for (let j = -r; j <= r; j++) { if (Math.max(Math.abs(j), Math.abs(k)) !== r) continue; const q = w(x + j) + N * w(z + k); if (ok[q]) return q; } return -1; };

  // In a world its people build (hands.js), they and the town grew together, and are already there. Otherwise `then` is nobody.
  function grow(T, seed = 0, rules = {}) {
    if (T.folk && !rules.then) return T.folk; const R = { ...RULES, ...rules }, rnd = random(seed ^ 0x2545f491), g = heights(T), go = walker(g), all = [], steps = []; let ok = open(T, R.from), last = [];
    const spaced = (taken, i) => { const x = i % N, z = i / N | 0; for (let k = 1 - R.apart; k < R.apart; k++) for (let j = 1 - R.apart; j < R.apart; j++) if (taken.has(w(x + j) + N * w(z + k))) return false; return true; };
    const person = (year, home, family, mum, dad) => { const p = { id: all.length, born: year + rnd() * R.step, home, family, mum, dad, goal: home, far: 0, knows: 0, tall: .92 + .16 * rnd(), pace: .9 + .5 * rnd(), look: rnd() }; p.died = p.born + 50 + 45 * rnd(); all.push(p); return p; };
    for (let year = R.from; year < R.to; year += R.step) {
      open(T, year, ok); const next = [], taken = new Set();
      if (!last.length) { let tries = 0; while (next.length < R.each && tries++ < 9e4) { const i = Math.floor(rnd() * M2); if (ok[i] && spaced(taken, i)) { taken.add(i); next.push(person(year, i, next.length % R.families, -1, -1)); } } }
      else for (let t = 0; next.length < R.each && t < R.each * 12; t++) {
        const mum = last[Math.floor(rnd() * last.length)]; if (!mum.known.length) continue; const dad = all[mum.known[Math.floor(rnd() * mum.known.length)]], parent = rnd() < .5 ? mum : dad, from = nearest(ok, parent.home); if (from < 0) continue; const f = go(ok, from, R.settle); let home = -1; for (let k = 0; k < 30 && home < 0; k++) { const i = f.list[Math.floor(rnd() * f.n)]; if (spaced(taken, i)) home = i; } if (home < 0) continue;
        taken.add(home); next.push(person(year, home, rnd() < .5 ? mum.family : dad.family, mum.id, dad.id));
      }
      // Who knows whom, and who each of them walks to see.
      for (const p of next) { const f = go(ok, p.home, R.walk); p.known = next.filter(q => q !== p && f.has(q.home)).map(q => q.id); p.knows = p.known.length; p.reach = f.n; if (p.known.length) { const q = all[p.known[Math.floor(rnd() * p.known.length)]]; p.goal = q.home; p.far = f.far[q.home]; p.sees = q.id; } }
      if (next.length) last = next; steps.push({ year, people: next }); if (R.then) R.then(year, next, all, go, ok);
    }
    const kids = new Map(); for (const p of all) for (const q of [p.mum, p.dad]) if (q >= 0) { if (!kids.has(q)) kids.set(q, []); kids.get(q).push(p.born); }
    all.sort((a, b) => a.born - b.born); return { seed, all, steps, rules: R, heights: g, kids };
  }
  // What the streets did. Averages over the people born between two years.
  function count(P, from, to) {
    const at = P.steps.filter(s => s.year >= from && s.year < to), list = at.flatMap(s => s.people), by = new Map(P.all.map(p => [p.id, p])), mean = f => list.reduce((a, p) => a + f(p), 0) / Math.max(1, list.length), end = at[at.length - 1].people, size = {}; for (const p of end) size[p.family] = (size[p.family] || 0) + 1;
    const alike = at.map(s => { const c = {}; for (const p of s.people) c[p.family] = (c[p.family] || 0) + 1; const n = s.people.length, any = Object.values(c).reduce((a, k) => a + k * (k - 1), 0) / n / (n - 1); let same = 0, all = 0; for (const p of s.people) for (const q of p.known) { all++; if (by.get(q).family === p.family) same++; } return any ? same / all / any : 1; });
    return { knows: mean(p => p.knows), reach: mean(p => p.reach), alone: mean(p => p.knows ? 0 : 1) * 100, families: Object.keys(size).length, biggest: Math.max(...Object.values(size)) / end.length * 100, alike: alike.reduce((a, b) => a + b, 0) / alike.length, people: end.length };
  }

  // The people you can see: everybody alive in this year, walking to see somebody and home again.
  function crowd(T, P) {
    let first = true;
    const go = walker(P.heights), ok = new Uint8Array(M2), up = new Map(); let when = -1e9, busy = 0; const g = P.heights;
    const path = (a, b) => { const f = go(ok, a, 999, b); if (!f.has(b)) return null; const o = []; for (let c = b; c >= 0; c = f.via[c]) o.push(c); return o.reverse(); };
    const start = p => { const i = nearest(ok, p.home); return i < 0 ? null : { p, x: i % N + .5 + (p.look - .5) * .4, z: (i / N | 0) + .5 + (p.pace - 1.15) * .6, y: g[i], yaw: p.look * 6.28, at: i, way: null, k: 0, out: false, wait: p.look * 9, step: 0, talk: 0, rest: 4 * p.look }; };
    function tick(year, dt, me) {
      if (Math.abs(year - when) > 20) first = true; if (Math.abs(year - when) >= 1) { open(T, year, ok); when = year; } busy = 0; let l = 0, h = P.all.length; while (l < h) { const m = l + h >> 1; P.all[m].born <= year - 100 ? l = m + 1 : h = m; } const seen = new Set();
      for (let i = l; i < P.all.length && P.all[i].born <= year; i++) { const p = P.all[i]; if (p.died <= year) continue; let a = up.get(p.id); if (!a) { a = start(p); if (!a) continue; up.set(p.id, a); if (first && p.look > .3) { const to = nearest(ok, p.goal), way = to < 0 ? null : path(a.at, to); if (way && way.length > 3) { a.way = way; a.k = 1 + Math.floor((p.pace - .9) * 2 * (way.length - 2)); const c = way[a.k], b = way[a.k - 1]; a.at = c; a.x = c % N + .5; a.z = (c / N | 0) + .5; a.y = g[c]; a.yaw = Math.atan2(c % N - b % N, (c / N | 0) - (b / N | 0)); a.step = p.look * 9; a.moving = true; a.wait = 0; } } } seen.add(p.id); }
      first = false; for (const id of up.keys()) if (!seen.has(id)) up.delete(id);
      const list = [...up.values()]; if (dt > 0) for (const a of list) {
        a.near = me && Math.hypot(a.x - me.x, a.z - me.z) < 1.5 && Math.abs(a.y - me.y) < 2; a.moving = false; if (!ok[a.at]) { const i = nearest(ok, a.at); if (i < 0) continue; Object.assign(a, { at: i, x: i % N + .5, z: (i / N | 0) + .5, y: g[i], way: null }); }
        a.rest -= dt; if (a.talk > 0) { a.talk -= dt; continue; } if (a.near) { a.yaw = Math.atan2(me.x - a.x, me.z - a.z); continue; } if (a.wait > 0) { a.wait -= dt; continue; }
        if (!a.way) { if (busy++ > 5) continue; const to = nearest(ok, a.out ? a.p.home : a.p.goal); a.way = to < 0 ? null : path(a.at, to); a.k = 1; if (!a.way || a.way.length < 2) { a.way = null; a.out = !a.out; a.wait = 5 + 9 * a.p.look; continue; } }
        const c = a.way[a.k]; if (!ok[c]) { a.way = null; continue; } const old = year - a.p.born < 10 || year - a.p.born > 70 ? .7 : 1, side = .5 + (a.out ? .22 : -.22) * (.4 + a.p.look); let dx = c % N + side - a.x, dz = (c / N | 0) + side - a.z; dx -= N * Math.round(dx / N); dz -= N * Math.round(dz / N); const d = Math.hypot(dx, dz), go1 = Math.min(d, a.p.pace * old * dt);
        if (d > 1e-6) { a.x = w(a.x + dx / d * go1); a.z = w(a.z + dz / d * go1); const t = Math.atan2(dx, dz); a.yaw += Math.atan2(Math.sin(t - a.yaw), Math.cos(t - a.yaw)) * Math.min(1, dt * 7); a.step += go1; a.moving = true; } a.y += (g[c] - a.y) * Math.min(1, dt * 8);
        if (d - go1 < .08) { a.at = c; if (++a.k >= a.way.length) { a.way = null; a.out = !a.out; a.wait = 4 + 10 * a.p.look; } }
      }
      // Two who pass each other stop for a word.
      if (dt > 0) for (let i = 0; i < list.length; i++) { const a = list[i]; if (a.rest > 0 || a.near) continue; for (let j = i + 1; j < list.length; j++) { const b = list[j]; if (b.rest > 0 || b.near || Math.abs(a.x - b.x) > 1.1 || Math.abs(a.z - b.z) > 1.1 || Math.abs(a.y - b.y) > 1.1) continue; a.talk = b.talk = 2 + 3 * a.p.look; a.rest = b.rest = 25; a.yaw = Math.atan2(b.x - a.x, b.z - a.z); b.yaw = a.yaw + Math.PI; a.moving = b.moving = false; break; } }
      return list;
    }
    return { tick, ok };
  }
  // A coat has the colour of the family, from 0 to 1 round the colour wheel. Children are small, and the old a little bent.
  const hue = f => f * .61803 % 1, size = (p, year) => { const a = year - p.born; return p.tall * (a < 17 ? .42 + .58 * Math.max(0, a) / 17 : a > 70 ? .95 : 1); };
  root.PEOPLE = { hue, size, RULES, grow, count, crowd, open, heights, walker }; if (typeof module !== "undefined") module.exports = root.PEOPLE;
})(typeof window !== "undefined" ? window : globalThis);
