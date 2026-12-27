// Every world as a set of switches. No page and no drawing.
//   What is on the ground: any of the five plans, and empty ground, as many at once as you like. They share it, with an open edge between.
//   What the people do: run lines, wind cable, put up roofs, and keep off a way that somebody still walks.
//   The place: whether it ever comes down, how fast it comes, how high it may go, lamps, and hills.
// The worlds with names are only some of the settings. Their links, and those of any two crossed, still open the same worlds as before.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), K = root.COIL || require("./coil.js"), W = root.WORLDS || require("./worlds.js"), D = root.HANDS || require("./hands.js"), old = W.find, NEVER = 1e9, LOW = 12;
  const GROUND = { mess: "As it comes", coil: "The longest line", spiral: "One great coil", meet: "Many lines meeting", boxes: "Little boxes", empty: "Nothing planned" };
  const PEOPLE = { l: ["Run a line to a friend", "They run a line to whoever they walk to see."], w: ["Wind cable by their door", "They wind their own cable, as near to their front door as it will go."], r: ["Roof over their way", "They put a roof over the way they walk."], k: ["Keep off a walked way", "Nobody builds on a way that somebody still walks."] };
  const PLACE = { s: ["It never comes down", "It never comes down."], h: ["It comes twice as fast", "It comes twice as fast."], o: ["Nothing over 12 m", "Nobody builds higher than 12 m."], d: ["No lamps", "There are no lamps."], f: ["Flat ground", "The ground is flat, wherever you are."] };
  const only = (t, all) => Object.keys(all).filter(c => t.includes(c)).join("");
  // "coil+meet~lwk.sh": the ground, then the people, then the place. A name without a ~ is a world as it was before there were switches.
  function read(key) {
    const [g, t] = String(key).split("~"); let ground = [...new Set(g.split("+"))]; if (t === undefined) { const hands = ground.includes("hands"), free = ground.includes("free"); ground = [...new Set(ground.map(k => k === "hands" || k === "free" ? "empty" : k))]; if (!ground.length || !ground.every(k => GROUND[k])) return null; return { ground, people: hands ? "lwrk" : free ? "lwr" : "", place: "" }; }
    if (!ground.every(k => GROUND[k])) return null; const [p, q] = t.split("."); return tidy({ ground, people: p || "", place: q || "" });
  }
  // Nobody can keep off a way if nobody builds, and with no ground chosen it is empty ground.
  const tidy = o => { const ground = Object.keys(GROUND).filter(k => o.ground.includes(k)), p = only(o.people, PEOPLE); return { ground: ground.length ? o.ground.filter((k, i, a) => GROUND[k] && a.indexOf(k) === i) : ["empty"], people: p === "k" ? "" : p, place: only(o.place, PLACE) }; };
  function write(o) { const { ground, people, place } = tidy(o); if (!place && ground.length === 1 && ground[0] === "empty" && people === "lwrk") return "hands"; if (!place && ground.length === 1 && ground[0] === "empty" && people === "lwr") return "free"; if (!place && !people && ground.length < 3 && !ground.includes("empty")) return ground.join("+"); return ground.join("+") + "~" + people + (place ? "." + place : ""); }
  // Nothing higher than so many metres over the ground. A cable goes whole or not at all.
  function low(T, most, more) {
    const under = (x, y, z) => y <= T.land(x, z) + most, cut = new Set(T.cables.filter(c => !c.points.every(p => under(...p))).flatMap(c => c.points)); return W.finish(T, T.parts.filter(p => p.kind === 4 || p.kind === 0 || under(p.x, p.y + p.b, p.z)), T.lines.filter(l => !cut.has(l.a) && under(...l.a) && under(...l.b)), T.lamps.filter(l => under(l.x, l.y, l.z)), more);
  }
  const loops = k => k !== "mess" && k !== "empty", keep = T => ({ built: T.built, tidy: (x, z) => T.tidy ? T.tidy(x, z) : !!T.path, side: T.side, towns: T.towns });
  function grower(o) {
    const has = c => o.place.includes(c), does = c => o.people.includes(c), one = k => k === "empty" ? D.empty : W.all[k].grow; let g = one(o.ground[0]); o.ground.slice(1).forEach((k, i) => { g = i ? W.cross(g, one(k), 23 + 6 * i, 1 / (i + 2)) : W.cross(g, one(k)); });
    return (seed = 0, rules = {}) => {
      const late = rules.late ?? (rules.fall < NEVER ? 3000 - rules.fall : 0), R = { ...rules, ...(has("s") ? { fall: NEVER } : {}), ...(has("f") ? { drop: 0 } : {}), ...(has("h") ? { double: S.RULES.double / 2, lap: K.RULES.lap / 2, years: 220 } : {}) };
      let T = g(seed, R); const planned = o.ground.some(loops), more = keep(T); if (has("o")) T = low(T, LOW, more);
      if (/[lwr]/.test(o.people)) { const h = D.grow(seed, { fall: R.fall ?? NEVER, drop: R.drop ?? 0, late, over: T, line: does("l"), wind: does("w"), roofs: does("r"), keep: does("k"), high: has("o") ? LOW : NEVER, ...(has("h") ? { acts: 10, every: 3.5 } : {}), ...(rules.to ? { to: rules.to } : {}) }); Object.assign(more, { folk: h.folk, deeds: h.deeds, maker: h.maker }); T = h; }
      if (!planned && !does("w")) more.tell = undefined;
      T = W.finish(T, T.parts, T.lines, has("d") ? [] : T.lamps, more); T.stays = has("s"); T.nothing = !T.parts.some(p => p.kind && p.kind !== 4); return T;
    };
  }
  // Down the gaps where it is tidy, and through the holes where it is not.
  const light = o => o.ground.every(loops) ? (o.ground.length > 1 ? W.light : K.light) : o.ground.some(loops) ? W.light : S.light;
  function say(o) {
    const g = o.ground.map(k => GROUND[k].toLowerCase()), n = g.length, a = n === 1 ? (o.ground[0] === "empty" ? "Old streets, and nothing planned." : `The whole ground is ${o.ground[0] === "mess" ? "left to grow as it comes" : g[0]}.`) : `${["", "", "Two", "Three", "Four", "Five", "Six"][n]} kinds of ground side by side, with an open edge between them: ${g.slice(0, -1).join(", ")} and ${g[n - 1]}.`;
    const b = [...o.people].map(c => PEOPLE[c][1]), c = [...o.place].map(c => PLACE[c][1]); if (/[lwr]/.test(o.people) && !o.people.includes("k")) b.push("They build on a way whether or not somebody still walks it."); if (o.ground.join() === "empty" && !o.people) return "Old streets, and nobody ever lays anything in them. " + (o.place.includes("f") ? PLACE.f[1] : ""); return [a, ...b, ...c].join(" ");
  }
  // What the narrator may talk about there: only what is true of it.
  function speaks(o) { const p = o.people, any = /[lwr]/.test(p), planned = o.ground.some(k => k === "coil" || k === "spiral"), l = o.ground.filter(k => k !== "empty"); if (any) { if (o.ground.join() === "empty") l.push("theirs"); else if (planned) l.push("lean"); l.push(p.includes("k") ? "kept" : "free"); if (p.includes("w")) l.push("wound"); } if (l.length) for (const c of o.place) if (c !== "f") l.push({ s: "stays", h: "hurry", o: "low", d: "dark" }[c]); return l; }
  const made = {}; function find(name) {
    const o = read(name); if (!o) return null; const was = String(name).includes("~") ? null : old(name); if (was && !(was.key.includes("+") && o.ground.length > 2)) { const k = was.key; return { ...was, set: o, speaks: k === "hands" || k === "free" ? speaks(o) : k.split("+").flatMap(q => q === "hands" ? ["kept"] : q === "free" ? ["free"] : [q]) }; }
    const key = write(o); if (!key.includes("~")) { const q = old(key); if (q && read(key).ground.length === o.ground.length) return find(key); } return made[key] = made[key] || { key, set: o, name: "Your own", who: "A world of your own.", say: say(o), life: "", grow: grower(o), light: light(o), speaks: speaks(o) };
  }
  // How many there are. Settings that change nothing are not counted: with nothing planned and nobody building, there is only the ground, flat or not.
  const many = () => { const g = 2 ** Object.keys(GROUND).length - 1, p = 1 + 7 * 2, q = 2 ** Object.keys(PLACE).length; return g * p * q - q + 2; };
  // What a world did to the people in it, counted. Years are local. Who they know and how far they get is from `from` to `to`; doors built on, and ways cut or made three times as long, are all of them since it began, one for each person.
  function measure(T, A, from, to) {
    const P = root.PEOPLE, N = S.N, c = P.count(A, from, to), ok = new Uint8Array(N * N), go = P.walker(A.heights); let doors = 0, ways = 0, n = 0;
    A.steps.forEach((s, q) => { const x = A.steps[q + 1]; if (s.year < S.START - 25 || s.year >= to || !x) return; P.open(T, x.year, ok); for (const p of s.people) { n++; if (p.died < x.year) continue; if (!ok[p.home]) { doors++; continue; } if (p.sees === undefined) continue; const f = go(ok, p.home, 400, p.goal), m = f.has(p.goal) ? f.far[p.goal] : 0; if (!m || m > p.far * 3 && m > p.far + 25) ways++; } }); return { knows: c.knows, reach: c.reach, doors, ways, people: n };
  }
  Object.assign(W, { find, mix: { GROUND, PEOPLE, PLACE, LOW, read, write, tidy, many, measure } }); if (typeof module !== "undefined") module.exports = W.mix;
})(typeof window !== "undefined" ? window : globalThis);
