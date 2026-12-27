// Names, and what people tell each other. No page and no drawing.
// Nothing here is made up beforehand. A story begins as something that really happened in this town, worked out from the walls and the people.
// Then it is told: by parents to children, and between friends. Each time it is told, something in it may change. What really happened stays in the walls.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), P = root.PEOPLE || require("./people.js"), { N, START } = S, NEVER = 1e8;
  const RULES = { change: .3, keep: 6, tells: 2, pass: .8, sound: .25 };                                   // assumed: how often a telling changes something, how many stories a person keeps, how many friends they tell, how likely a parent is to pass one on, and how often a name is handed down with one sound changed
  const random = seed => { let a = seed >>> 0; return () => { a = a + 0x6d2b79f5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
  // Names begin as two or three plain sounds, and wear down or turn into others as they are handed on.
  const ON = ["b", "d", "f", "h", "j", "k", "l", "m", "n", "p", "r", "s", "t", "v", "w", "sh", "th", "br", "tr"], IN = ["a", "e", "i", "o", "u", "ay", "oo"], OFF = ["", "", "", "n", "l", "r", "s", "m", "k"], TURN = { b: "p", p: "b", d: "t", t: "d", k: "h", v: "f", f: "v", s: "sh", l: "r", r: "l", m: "n", n: "m", a: "e", e: "i", i: "e", o: "u", u: "o" };
  const fresh = r => { const of = a => a[Math.floor(r() * a.length)]; return (of(ON) + of(IN) + of(ON) + of(["a", "e", "i", "o"]) + of(OFF)).replace(/^./, c => c.toUpperCase()); };
  const turned = (name, r) => { const s = name.toLowerCase().split(""), at = s.map((c, i) => TURN[c] ? i : -1).filter(i => i >= 0); if (s.length > 5 && r() < .3) s.pop(); else if (at.length) { const i = at[Math.floor(r() * at.length)]; s[i] = TURN[s[i]]; } return s.join("").replace(/shh+/g, "sh").replace(/(.)\1\1+/g, "$1$1").replace(/^./, c => c.toUpperCase()); };
  const COATS = ["red", "orange", "yellow", "lime", "green", "sea green", "turquoise", "blue", "deep blue", "violet", "pink", "rose"], coat = f => COATS[Math.round(P.hue(f) * 12) % 12];

  function grow(T, A, rules = {}) {
    const R = { ...RULES, ...rules }, rnd = random(A.seed ^ 0x9e3779b9), id = new Map(A.all.map(p => [p.id, p])), g = A.heights, go = P.walker(g), ok = new Uint8Array(N * N), events = []; const one = a => a[Math.floor(rnd() * a.length)];
    // Names: after a grandparent, or somebody your parents know.
    for (const s of A.steps) for (const p of s.people) { p.has = []; if (p.mum < 0) { p.name = fresh(rnd); p.after = null; continue; } const M = id.get(p.mum), D = id.get(p.dad), old = [M.mum, M.dad, D.mum, D.dad].filter(i => i >= 0), q = id.get(old.length && rnd() < .5 ? one(old) : one(rnd() < .5 || !D.known.length ? M.known : D.known)); p.after = q.id; p.name = rnd() < R.sound ? turned(q.name, rnd) : q.name; }
    // What really happened.
    const add = (kind, year, at, p, more = {}) => { const e = { id: events.length, kind, year, x: at % N, z: at / N | 0, who: p.id, name: p.name, n: 0, ...more }; events.push(e); (p.lived = p.lived || []).push(e); return e; };
    const made = T.parts.filter(p => p.kind && p.kind !== 4), first = made.reduce((a, p) => !a || p.year < a.year ? p : a, null), down = made.reduce((a, p) => p.gone < NEVER && p.gone > p.year && (!a || p.gone < a.gone) ? p : a, null), off = (a, b) => { const d = Math.abs(a - b); return Math.min(d, N - d); };
    const beside = (q, year) => A.all.filter(p => p.born + 8 < year && p.died > year).reduce((a, p) => { const d = Math.hypot(off(p.home % N, q.x), off(p.home / N | 0, q.z)); return !a || d < a.d ? { d, p } : a; }, null);
    if (first) { const b = beside(first, first.year); if (b) add("first", first.year, S.w(first.x) + N * S.w(first.z), b.p); } if (down) { const b = beside(down, down.gone); if (b) add("fall", down.gone, S.w(down.x) + N * S.w(down.z), b.p); }
    A.steps.forEach((s, k) => {
      const doors = [], apart = []; for (const p of s.people) { const i = p.home + N * N * g[p.home], y = Math.min(T.born[i], T.born[i + N * N]); if (y > START && y > p.born + 6 && y < p.died - 2 && y < NEVER) doors.push([y, p]); }
      const next = A.steps[k + 1]; if (next) { P.open(T, next.year, ok); for (const p of s.people) { if (p.sees === undefined || !ok[p.home] || !ok[p.goal]) continue; const f = go(ok, p.home, 400, p.goal), m = f.has(p.goal) ? f.far[p.goal] : 0; if (!m || m > p.far * 3 && m > p.far + 25) apart.push([m || 999, p, m]); } }
      doors.sort((a, b) => a[1].look - b[1].look).slice(0, 4).forEach(([y, p]) => add("door", y, p.home, p)); apart.sort((a, b) => b[0] - a[0]).slice(0, 4).forEach(([, p, m]) => { const q = id.get(p.sees), y = next.year; if (Math.min(p.died, q.died) > y && Math.max(p.born, q.born) < y) add("apart", y, p.home, p, { other: q.name, n: p.far, m }); });
      if (T.deeds) T.deeds.filter(q => q.kind === "line" && q.year >= s.year && q.year < s.year + 25 && q.year < id.get(q.by).died).sort((a, b) => b.n - a.n).slice(0, 3).forEach(q => { const p = id.get(q.by); add("line", q.year, p.home, p, { other: id.get(q.to).name, n: q.n }); });
      const big = s.people.map(p => [(A.kids.get(p.id) || []).length, p]).sort((a, b) => b[0] - a[0])[0]; if (big && big[0] > 6) add("many", Math.max(...A.kids.get(big[1].id)), big[1].home, big[1], { n: big[0] }); const old = s.people.reduce((a, p) => !a || p.died - p.born > a.died - a.born ? p : a, null); if (old && k % 4 === 1) add("old", old.died, old.home, old, { n: Math.floor(old.died - old.born) });
    });
    const last = {}; for (const p of A.all) { const c = coat(p.family); if (!last[c] || p.died > last[c].died) last[c] = p; } const end = A.steps[A.steps.length - 1].year; for (const f in last) if (last[f].died < end) add("last", last[f].died, last[f].home, last[f], { coat: f });
    // Telling. A story somebody lived through is known to them and to the people they know.
    const knows = (p, e) => p.has.some(v => v.e === e), take = (p, v) => { if (knows(p, v.e)) return; p.has.push(v); if (p.has.length > R.keep) { const k = Math.floor(rnd() * (p.has.length - 1)); p.has.splice(p.has[k].e.who === p.id ? p.has.length - 1 : k, 1); } };
    const tell = v => { const o = { ...v, told: v.told + 1 }; if (rnd() >= R.change) return o; o.changed++; const q = rnd(); if (v.told > 2 && q < .2) o.myth = true; else if (q < .5) o.name = turned(v.name, rnd); else if (q < .7 && v.n) o.n = Math.max(v.n + 1, Math.round(v.n * (1.15 + .5 * rnd()))); else o.year = v.year + (rnd() - .5) * 60; return o; };
    for (const s of A.steps) {
      for (const p of s.people) for (const q of [p.mum, p.dad]) if (q >= 0) for (const v of id.get(q).has) if (rnd() < R.pass) take(p, tell(v));
      for (const p of s.people) for (const e of p.lived || []) { const v = { e, name: e.name, other: e.other, n: e.n, year: e.year, told: 0, changed: 0, myth: false }; take(p, v); if (e.kind !== "old" && e.kind !== "last") for (const q of p.known) if (rnd() < .5) take(id.get(q), { ...v, told: 1 }); }
      for (const p of s.people) for (let k = 0; k < R.tells; k++) if (p.has.length && p.known.length) { const v = one(p.has); take(id.get(one(p.known)), tell(v)); }
      for (const p of s.people) for (const e of p.lived || []) if (e.kind === "old" || e.kind === "last") for (const q of p.known) if (rnd() < .5) take(id.get(q), { e, name: e.name, n: e.n, year: e.year, told: 1, changed: 0, myth: false });
    }
    return { events, id };
  }
  // Who that was to the one who is speaking.
  const KIN = [["mother", "father"], ["grandmother", "grandfather"], ["great-grandmother", "great-grandfather"]];
  function kin(id, p, who) { let row = [[p.mum, 0], [p.dad, 1]]; for (let d = 0; d < 3; d++) { for (const [i, s] of row) if (i === who) return "my " + KIN[d][s]; row = row.flatMap(([i]) => i < 0 ? [] : [[id.get(i).mum, 0], [id.get(i).dad, 1]]); } return p.known.includes(who) ? "my friend" : ""; }
  // `d` turns a year in the town into a year on the calendar, and `now` is the year it is being said.
  const when = (v, now, d) => { const y = Math.floor(v.year + d), ago = now - v.year; return v.told < 3 ? "in " + y : ago < 45 ? "not so long ago" : ago < 130 ? "in the old days" : `${["a", "a", "two", "three", "four", "five", "six", "seven", "eight", "nine"][Math.round(ago / 100)] || "a"} ${ago < 950 ? "hundred" : "thousand"} years ago${v.myth ? "" : ", they say"}`; };
  function say(ST, p, v, now, d) {
    const e = v.e, me = e.who === p.id, k = me ? "" : kin(ST.id, p, e.who), who = me ? "I" : k ? `${k}, ${v.name},` : v.name, plain = me ? "me" : k ? `${k} ${v.name}` : v.name, t = when(v, now, d), more = s => v.myth ? " " + s : ""; const up = s => s.replace(/^./, c => c.toUpperCase());
    if (e.kind === "door") return me ? `The wall took my front door ${t}. I had to start again round the corner.` : up(`the wall took ${plain}'s front door ${t}.`) + more(`They say ${v.name} is still in there.`);
    if (e.kind === "apart") return (me ? `It used to be ${v.n} m to ${v.other}'s door.` : up(`it used to be ${v.n} m from ${plain} to ${v.other}.`)) + ` Then they built in between, ${t}, and ${e.m ? `it was ${e.m} m round` : "there was no way round at all"}.` + more("They say the two of them still knock on the wall.");
    if (e.kind === "line") return up(`${who} put a line across to ${v.other}, ${v.n} m of it, ${t}.`) + more(`They say ${v.name} is still at one end of it.`);
    if (e.kind === "first") return up(`${who} lived nearest when the first of it came, ${t}.`) + more(`They say ${v.name} asked for it.`);
    if (e.kind === "fall") return up(`${who} was the nearest when the first piece came down, ${t}.`) + more(`They say ${v.name} pulled it.`);
    if (e.kind === "many") return up(`${who} had ${v.n} children.`) + more(`They say everybody here comes from ${v.name}.`);
    if (e.kind === "old") return up(`${who} lived to be ${v.n}.`) + more(`They say nobody ever told ${v.name} it was time to go.`);
    return up(`${who} was the last to wear ${e.coat}. Nobody has since.`) + more("They say the colour went into the walls.");
  }
  const truth = (e, d) => { const y = Math.floor(e.year + d); return e.kind === "door" ? `In ${y} something was built on ${e.name}'s front door, here.` : e.kind === "apart" ? `By ${y} the way from ${e.name}'s door, here, to ${e.other}'s was ${e.m ? `${e.m} m, and not ${e.n}` : `shut. It had been ${e.n} m`}.` : e.kind === "line" ? `In ${y} ${e.name} put a line from over this door to ${e.other}'s. It was ${e.n} m long.` : e.kind === "first" ? `The first of it went up here in ${y}, and ${e.name} lived the nearest.` : e.kind === "fall" ? `The first piece came down here in ${y}. ${e.name} lived the nearest. Nobody pulled it.` : e.kind === "many" ? `${e.name} lived here, and had ${e.n} children, the last in ${y}.` : e.kind === "old" ? `${e.name} lived here, and died in ${y}, ${e.n} years old.` : `${e.name} lived here, and died in ${y}: the last one in ${e.coat}.`; };
  // What somebody can tell you in this year. Nobody tells what has not happened yet.
  const known = (p, now) => p.has.filter(v => v.e.year <= now && v.year <= now + 1);
  function hello(ST, p, now) { const a = now - p.born, q = p.sees === undefined ? null : ST.id.get(p.sees), n = p.after === null ? null : ST.id.get(p.after); return `I'm ${p.name}.` + (n && n.id !== p.id ? ` They called me after ${n.id === p.mum || n.id === p.dad ? "a parent" : kin(ST.id, p, n.id) || "somebody"}${n.name !== p.name ? `, only that was ${n.name}` : ""}.` : "") + (a < 12 ? "" : q && q.died > now ? ` I'm walking to see ${q.name}.` : q ? ` I used to walk to see ${q.name}.` : " There's nobody near enough to walk to."); }

  // What the walls did to the stories.
  function count(A, ST, from, to) { const L = A.steps.filter(s => s.year >= from && s.year < to); let held = 0, right = 0, told = 0, myth = 0, shared = 0, pairs = 0, any = 0, all = 0, same = 0; const alive = [];
    for (const s of L) { const n = {}, names = {}; for (const p of s.people) { names[p.name] = 1; for (const v of p.has) { held++; told += v.told; if (!v.changed) right++; if (v.myth) myth++; n[v.e.id] = (n[v.e.id] || 0) + 1; } } alive.push(Object.keys(n).length); const m = s.people.length; for (const k in n) { any += n[k] * (n[k] - 1); } all += m * (m - 1); same += Object.keys(names).length; for (const p of s.people) for (const q of p.known) { pairs++; const o = ST.id.get(q); for (const v of p.has) if (o.has.some(u => u.e === v.e)) shared++; } }
    return { right: right / held * 100, told: told / held, myth: myth / held * 100, alive: alive.reduce((a, b) => a + b, 0) / alive.length, near: shared / pairs / (any / all), names: same / L.length, each: held / L.reduce((a, s) => a + s.people.length, 0) }; }
  root.STORIES = { RULES, grow, say, truth, known, hello, count, coat }; if (typeof module !== "undefined") module.exports = root.STORIES;
})(typeof window !== "undefined" ? window : globalThis);
