// Every world as a set of sliders. No page and no drawing.
//   What is on the ground: any of the five plans, and empty ground, each with as much of the town as you give it, and an open edge between.
//   What the people do: how many of them run lines, wind cable and keep off a way that somebody still walks, and how much roof they put up.
//   The place: when it starts to come down, how fast it comes, how high it may go, lamps, and hills.
// The worlds with names are only some of the settings. Their links, those of any two crossed, and those from when these were switches, still open the same worlds.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), K = root.COIL || require("./coil.js"), W = root.WORLDS || require("./worlds.js"), D = root.HANDS || require("./hands.js"), old = W.find, NEVER = 1e9, EVER = 3300, PART = 5, MOST = 10;
  const GROUND = { mess: "As it comes", coil: "The longest line", spiral: "One great coil", meet: "Many lines meeting", boxes: "Little boxes", empty: "Nothing planned" };
  // `off` is as if there were no slider, and is left out of the link. `on` is what it was as a switch: its letter alone.
  const who = v => v === 100 ? "Everybody" : v === 50 ? "Half of them" : v < 50 ? `${v} in every 100` : `All but ${100 - v} in every 100`, part = v => v === 0 ? "nobody" : v === 100 ? "everybody" : v + "%";
  const PEOPLE = {
    l: { name: "Run a line to a friend", off: 0, on: 100, min: 0, max: 100, step: 5, show: part, say: v => v === 100 ? "They run a line to whoever they walk to see." : `${who(v)} will run a line to whoever they walk to see.` },
    w: { name: "Wind cable by their door", off: 0, on: 100, min: 0, max: 100, step: 5, show: part, say: v => v === 100 ? "They wind their own cable, as near to their front door as it will go." : `${who(v)} will wind cable, as near to their own front door as it will go.` },
    r: { name: "Roof over their way", off: 0, on: 8, min: 0, max: 40, step: 4, show: v => v ? v + " m at a time" : "none", say: v => v === 8 ? "They put a roof over the way they walk." : `They put a roof over the way they walk, ${v} m at a time.` },
    k: { name: "Keep off a walked way", off: 0, on: 100, min: 0, max: 100, step: 1, show: part, say: v => v === 100 ? "Nobody builds on a way that somebody still walks." : `${who(v)} will keep off a way that somebody still walks.` }
  };
  const PLACE = {
    s: { name: "Starts to come down", off: 3000, on: EVER, min: 2400, max: EVER, step: 50, show: v => v === EVER ? "never" : "in " + v, say: v => v === EVER ? "It never comes down." : `It starts to come down in ${v}.` },
    h: { name: "How fast it comes", off: 100, on: 200, min: 50, max: 300, step: 25, show: v => v === 100 ? "as usual" : v / 100 + " times", say: v => v === 200 ? "It comes twice as fast." : `It comes ${v / 100} times as fast.` },
    o: { name: "How high it may go", off: 72, on: 12, min: 3, max: 72, step: 3, show: v => v === 72 ? "any height" : v + " m", say: v => `Nobody builds higher than ${v} m.` },
    d: { name: "Lamps", off: 100, on: 0, min: 0, max: 100, step: 10, show: v => v === 100 ? "all" : v ? v + "%" : "none", say: v => v ? `Only ${v} lamps in every 100 are lit.` : "There are no lamps." },
    f: { name: "Hills", off: 100, on: 0, min: 0, max: 200, step: 20, show: v => v === 100 ? "as they are" : v ? v / 100 + " times" : "flat", say: v => v ? `The hills are ${v / 100} times as high as they really are there.` : "The ground is flat, wherever you are." }
  };
  const fit = (q, v) => Math.max(q.min, Math.min(q.max, q.min + Math.round((v - q.min) / q.step) * q.step)), fill = (all, v = {}) => Object.fromEntries(Object.keys(all).map(k => [k, v[k] === undefined || !(v[k] >= 0) ? all[k].off : fit(all[k], v[k])]));
  const letters = (t, all) => { const v = {}; for (const [, k, n] of (t || "").matchAll(/([a-z])(\d*)/g)) if (all[k]) v[k] = n === "" ? all[k].on : +n; return v; }, text = (v, all) => Object.keys(all).filter(k => v[k] !== all[k].off).map(k => k + (v[k] === all[k].on ? "" : v[k])).join("");
  // { ground: { coil: 5, mess: 2 }, people: { l, w, r, k }, place: { s, h, o, d, f } }. The order of the ground matters: it says who gets which side.
  function tidy(o) {
    let g = Object.entries(o.ground).filter(([k, v]) => GROUND[k] && v > 0).map(([k, v]) => [k, Math.max(1, Math.min(MOST, Math.round(v)))]); if (!g.length) g = [["empty", PART]]; if (g.length === 1) g[0][1] = PART;
    const people = fill(PEOPLE, o.people), place = fill(PLACE, o.place); if (!people.w) people.k = 0; return { ground: Object.fromEntries(g), people, place };                          // keeping off a way only means something if somebody winds: lines and roofs hang over it
  }
  // "coil+meet3~lw50k.sh": the ground, with its part if that is not 5, then the people, then the place. A name without a ~ is a world as it was before there were switches.
  function read(key) {
    const [g, t] = String(key).split("~"), all = g.split("+"), hands = all.includes("hands"), free = all.includes("free"), ground = {}; for (const q of all) { const m = q.match(/^([a-z]+)(\d*)$/); if (!m) return null; const k = t === undefined && (m[1] === "hands" || m[1] === "free") ? "empty" : m[1]; if (!GROUND[k]) return null; if (!(k in ground)) ground[k] = m[2] === "" ? PART : +m[2]; }
    const [p, q] = t === undefined ? [hands ? "lwrk" : free ? "lwr" : "", ""] : t.split("."); return tidy({ ground, people: letters(p, PEOPLE), place: letters(q, PLACE) });
  }
  function write(o) { o = tidy(o); const g = Object.keys(o.ground), even = g.every(k => o.ground[k] === PART), p = text(o.people, PEOPLE), q = text(o.place, PLACE), bare = g.join() === "empty"; if (!q && bare && p === "lwrk") return "hands"; if (!q && bare && p === "lwr") return "free"; if (!q && !p && even && g.length < 3 && !g.includes("empty")) return g.join("+"); return g.map(k => k + (o.ground[k] === PART ? "" : o.ground[k])).join("+") + "~" + p + (q ? "." + q : ""); }
  // Nothing higher than so many metres over the ground. A cable goes whole or not at all.
  function low(T, most, more) {
    const under = (x, y, z) => y <= T.land(x, z) + most, cut = new Set(T.cables.filter(c => !c.points.every(p => under(...p))).flatMap(c => c.points)); return W.finish(T, T.parts.filter(p => p.kind === 4 || p.kind === 0 || under(p.x, p.y + p.b, p.z)), T.lines.filter(l => !cut.has(l.a) && under(...l.a) && under(...l.b)), T.lamps.filter(l => under(l.x, l.y, l.z)), more);
  }
  const some = (l, share) => { const a = Math.imul(l.x * 73 + 1, 0x9e3779b1) ^ Math.imul(l.z * 151 + l.y * 31 + 7, 0x85ebca6b), b = Math.imul(a ^ a >>> 15, 0xc2b2ae35); return ((b ^ b >>> 13) >>> 0) / 4294967296 < share; };
  const loops = k => k !== "mess" && k !== "empty", keep = T => ({ built: T.built, tidy: (x, z) => T.tidy ? T.tidy(x, z) : !!T.path, side: T.side, towns: T.towns }), builds = o => o.people.l + o.people.w + o.people.r > 0;
  function grower(o) {
    const ks = Object.keys(o.ground), { l, w, r, k: kp } = o.people, { s, h, o: most, d, f } = o.place, one = k => k === "empty" ? D.empty : W.all[k].grow, fast = h / 100; let g = one(ks[0]), sum = o.ground[ks[0]]; ks.slice(1).forEach((k, i) => { sum += o.ground[k]; g = W.cross(g, one(k), 23 + 6 * i, o.ground[k] / sum); });
    return (seed = 0, rules = {}) => {
      const falls = rules.fall < NEVER, late = rules.late ?? (falls ? 3000 - rules.fall : 0), fall = s === EVER || !falls ? NEVER : rules.fall + s - 3000, drop = f === 100 ? rules.drop ?? 0 : f === 0 ? 0 : Math.min(29, Math.round((rules.drop ?? 0) * f / 100)), R = { ...rules, fall, drop, ...(h !== 100 ? { double: S.RULES.double / fast, lap: K.RULES.lap / fast, years: 440 / fast } : {}) };
      let T = g(seed, R); const more = keep(T); if (most < 72) T = low(T, most, more);
      if (builds(o)) { const q = D.grow(seed, { fall, drop, late, over: T, line: l / 100, wind: w / 100, roofs: r > 0, roof: r, keep: kp / 100, high: most < 72 ? most : NEVER, ...(h !== 100 ? { acts: Math.max(1, Math.round(5 * fast)), every: 7 / fast } : {}), ...(rules.to ? { to: rules.to } : {}) }); Object.assign(more, { folk: q.folk, deeds: q.deeds, maker: q.maker }); T = q; }
      if (!ks.some(loops) && !w) more.tell = undefined;
      T = W.finish(T, T.parts, T.lines, d === 100 ? T.lamps : T.lamps.filter(q => some(q, d / 100)), more); T.stays = s === EVER; T.shift = s === EVER ? 0 : s - 3000; T.high = most; T.nothing = !T.parts.some(p => p.kind && p.kind !== 4); return T;
    };
  }
  // Down the gaps where it is tidy, and through the holes where it is not.
  const light = o => { const g = Object.keys(o.ground); return g.every(loops) ? (g.length > 1 ? W.light : K.light) : g.some(loops) ? W.light : S.light; };
  const share = (o, k) => Math.round(100 * (o.ground[k] || 0) / Object.values(o.ground).reduce((a, b) => a + b, 0));
  function say(o) {
    const ks = Object.keys(o.ground), n = ks.length, even = ks.every(k => o.ground[k] === o.ground[ks[0]]), g = ks.map(k => GROUND[k].toLowerCase() + (even ? "" : ` (${share(o, k)}%)`)), flat = o.place.f !== 100 ? " " + PLACE.f.say(o.place.f) : ""; if (ks.join() === "empty" && !builds(o)) return "Old streets, and nobody ever lays anything in them." + flat;
    const a = n === 1 ? (ks[0] === "empty" ? "Old streets, and nothing planned." : `The whole ground is ${ks[0] === "mess" ? "left to grow as it comes" : g[0]}.`) : `${["", "", "Two", "Three", "Four", "Five", "Six"][n]} kinds of ground side by side, with an open edge between them: ${g.slice(0, -1).join(", ")} and ${g[n - 1]}.`;
    const said = (v, all) => Object.keys(all).filter(k => v[k] !== all[k].off).map(k => all[k].say(v[k])), b = said(o.people, PEOPLE); if (o.people.w && !o.people.k) b.push("They build on a way whether or not somebody still walks it."); return [a, ...b, ...said(o.place, PLACE)].join(" ");
  }
  // What the narrator may talk about there: only what is true of it.
  function speaks(o) { const p = o.people, q = o.place, g = Object.keys(o.ground), any = builds(o), l = g.filter(k => k !== "empty"); if (any) { if (g.join() === "empty") l.push("theirs"); else if (g.includes("coil") || g.includes("spiral")) l.push("lean"); if (p.w) l.push(p.k === 100 ? "kept" : p.k ? "some" : "free", "wound"); } if (l.length) { if (q.s === EVER) l.push("stays"); if (q.h >= 150) l.push("hurry"); if (q.h <= 75) l.push("slow"); if (q.o < 45) l.push("low"); if (!q.d) l.push("dark"); } return l; }
  const made = {}; function find(name) {
    const o = read(name); if (!o) return null; const was = String(name).includes("~") ? null : old(name); if (was) { const k = was.key; return { ...was, set: o, speaks: k === "hands" || k === "free" ? speaks(o) : k.split("+").flatMap(q => q === "hands" ? ["kept"] : q === "free" ? ["free"] : [q]) }; }
    const key = write(o); if (!key.includes("~")) return find(key); return made[key] = made[key] || { key, set: o, name: "Your own", who: "A world of your own.", say: say(o), life: "", grow: grower(o), light: light(o), speaks: speaks(o) };
  }
  // How many there are. Not counted twice: shares that come to the same (1 to 2 is 2 to 4), and keeping off a way where nobody winds. With nothing planned and nobody building there are only the hills.
  function many() {
    const at = q => (q.max - q.min) / q.step + 1, hcf = (a, b) => b ? hcf(b, a % b) : a, ways = n => { let m = new Map([[0, 1]]); for (let i = 0; i < n; i++) { const t = new Map(); for (const [d, c] of m) for (let v = 1; v <= MOST; v++) { const e = hcf(v, d); t.set(e, (t.get(e) || 0) + c); } m = t; } return m.get(1) || 0; }, pick = (n, k) => k ? pick(n - 1, k - 1) * n / k : 1, n = Object.keys(GROUND).length;
    let g = n; for (let k = 2; k <= n; k++) g += pick(n, k) * ways(k); const p = at(PEOPLE.l) * at(PEOPLE.r) * (1 + (at(PEOPLE.w) - 1) * at(PEOPLE.k)), q = Object.values(PLACE).reduce((a, v) => a * at(v), 1); return { ground: g, people: p, place: q, all: g * p * q - q + at(PLACE.f) };
  }
  // What a world did to the people in it, counted. Years are local. Who they know and how far they get is from `from` to `to`; doors built on, and ways cut or made three times as long, are all of them since it began, one for each person.
  function measure(T, A, from, to) {
    const P = root.PEOPLE, N = S.N, c = P.count(A, from, to), ok = new Uint8Array(N * N), go = P.walker(A.heights); let doors = 0, ways = 0, n = 0;
    A.steps.forEach((s, q) => { const x = A.steps[q + 1]; if (s.year < S.START - 25 || s.year >= to || !x) return; P.open(T, x.year, ok); for (const p of s.people) { n++; if (p.died < x.year) continue; if (!ok[p.home]) { doors++; continue; } if (p.sees === undefined) continue; const f = go(ok, p.home, 400, p.goal), m = f.has(p.goal) ? f.far[p.goal] : 0; if (!m || m > p.far * 3 && m > p.far + 25) ways++; } }); return { knows: c.knows, reach: c.reach, doors, ways, people: n };
  }
  Object.assign(W, { find, mix: { GROUND, PEOPLE, PLACE, PART, MOST, EVER, read, write, tidy, share, many, measure, fit } }); if (typeof module !== "undefined") module.exports = W.mix;
})(typeof window !== "undefined" ? window : globalThis);
