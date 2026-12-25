// Tales: stories that branch, and never have to end. No page and no drawing.
// A tale is plain data (tales.js, or a file somebody adds). One telling has an address: the tale, its edition, a whole
// number for the family, and the way taken, one digit a step. The same address always gives the same words, so the way
// is all that is saved. Every number up to the last is a family, and a way can always be made longer.
(function (root) {
  "use strict";
  const FORMAT = "mirror-tale-v1", has = (o, k) => Object.prototype.hasOwnProperty.call(o, k);
  const mix = (...a) => { let h = 0x811c9dc5; for (const s of a.join("|")) { h = Math.imul(h ^ s.codePointAt(0), 0x01000193); } h ^= h >>> 15; h = Math.imul(h, 0x2c1b3c6d); h ^= h >>> 12; h = Math.imul(h, 0x297a2d39); return (h ^ h >>> 15) >>> 0; };
  const order = T => Object.keys(T.slots || {});
  // How many families: the first two generations are read straight from the number, so no two numbers are the same.
  const count = T => order(T).reduce((n, k) => n * BigInt(T.slots[k].length), 1n) ** 2n;
  function people(T, number, gen) {
    let n = BigInt(number); const out = {}, keys = order(T);
    if (gen < 2) { if (gen) n /= keys.reduce((a, k) => a * BigInt(T.slots[k].length), 1n); for (const k of keys) { const l = BigInt(T.slots[k].length); out[k] = T.slots[k][Number(n % l)]; n /= l; } }
    else for (const k of keys) out[k] = T.slots[k][mix(number, gen, k) % T.slots[k].length];
    return out;
  }
  const span = y => { const s = y * 31557600, r = (n, w) => `${n} ${w}${n === 1 ? "" : "s"}`; return s < 90 ? r(Math.max(1, Math.round(s)), "second") : s < 5400 ? r(Math.round(s / 60), "minute") : s < 172800 ? r(Math.round(s / 3600), "hour") : y < 1.5 ? r(Math.round(y * 365.25), "day") : Math.round(y).toLocaleString("en") + " years"; };
  // One moment of the story: the words, the year, the map behind it, and the ways on.
  function show(T, st, knot, text) {
    const A = root.MAP, P = A && A.plan({ mirror: st.share / 1000 }), t = st.year - 2026, who = people(T, st.number, st.gen), full = P && Math.min(P.surface, 1e9);
    const more = { year: String(st.year), light: P && st.share ? span(P.light(t)) : "nothing", held: P && st.share ? span(P.light(t) * A.COLOURS) : "nothing", homes: P ? String(Math.round(P.homes(Math.min(t, isFinite(full) ? full : t)) * 100)) : "", oldest: P && st.share ? String(Math.round(2026 + P.oldestOf(t, A.COLOURS))) : "" };
    const fill = s => { const o = s.replace(/\{(\w+)\}/g, (m, k) => has(who, k) ? who[k] : has(more, k) ? more[k] : m); return o.replace(/(^["“]?|[.?!] ["“]?|\.["”] ["“]?|[?!]["”] ["“]|: ["“])([a-z])/g, (m, a, b) => a + b.toUpperCase()); };
    const say = fill(text), choose = (st.ways || []).map(w => ({ say: fill(w.say) }));
    return { say, stay: Math.max(6, Math.min(16, 3 + say.length / 17)), choose, end: st.end ? fill(st.end) : null, year: st.year, share: st.share, gen: st.gen, where: st.where, stage: st.stage, knot, map: A ? String(A.number2({ share: st.share, moment: Math.max(0, Math.min(10000, Math.round(P.where(Math.min(t, P.last)) * 10000))) })) : null };
  }
  const fits = (k, st) => { const w = k.when || {}; return (!w.where || w.where.includes(st.where)) && (w.mirror === undefined || w.mirror === st.share > 0) && (w.from === undefined || st.year >= w.from) && (w.to === undefined || st.year < w.to); };
  // Walk an address from the start. Returns the moment it leads to, or null if there is no such way.
  function at(T, { number = 0, edition = T.edition, path = "" } = {}, trail) {
    const first = (root.DRAFTS || []).find(d => d.id === T.id && edition <= d.edition && d.edition < T.edition); if (first) T = first;   // an older edition keeps its own words
    const n = BigInt(number); if (n < 0n || n >= count(T)) return null;
    const st = { number: String(n), gen: 0, year: T.year || 2026, share: 1000, where: "home", ways: [], end: null, stage: null }, used = {}; let name, text;
    const put = s => { for (const k of ["share", "where", "year"]) if (s && has(s, k)) st[k] = s[k]; };
    // In the tunnel: where to stand and look, and how doors and loops are, last until they change. The goggles come off
    // when a new place is given, and stay as they are when it is not.
    const stand = s => { if (!s && !st.stage) return; const o = {}; for (const k of ["at", "look", ...(s?.at ? [] : ["up"]), "door", "joined", "laps"]) if (st.stage && has(st.stage, k)) o[k] = st.stage[k]; st.stage = s ? { ...o, ...s } : { ...o, keep: 1 }; };
    const enter = id => {
      if (id === "@later") {                                               // the next to tell it: older, elsewhere, or somebody new
        st.gen++; st.year += st.where === "mirror" ? 100 : 20 + mix(st.number, st.gen, "gap") % 21;
        const l = Object.keys(T.knots).filter(k => T.knots[k].later && (T.knots[k].edition || 1) <= edition && fits(T.knots[k], st)), least = Math.min(...l.map(k => used[k] || 0)), f = l.filter(k => (used[k] || 0) === least);
        if (!f.length) return false; id = f[mix(st.number, st.gen, "pick") % f.length];
      }
      const k = T.knots[id]; if (!k) return false; used[id] = (used[id] || 0) + 1; name = id; if (k.next) st.gen++; put(k); stand(k.stage); text = k.say; st.end = k.end || null; st.ways = k.end ? [{ say: k.on || T.on || "Go on: years later", to: "@later" }] : k.choose || [{ say: "", to: k.to }]; return true;
    };
    if (!enter(T.start)) return null; const see = () => { const m = show(T, st, name, text); if (st.ways.length === 1 && !st.end) m.choose = []; return m; }; if (trail) trail.push(see());
    for (const d of path) {
      const w = st.ways[parseInt(d, 36)]; if (!w) return null; put(w.set);
      if (w.then) { stand(w.stage); text = w.then; st.end = w.end || null; st.ways = w.end ? [{ say: w.on || T.on || "Go on: years later", to: "@later" }] : [{ say: "", to: w.to }]; } else if (!enter(w.to)) return null;
      if (trail) trail.push(see());
    }
    return see();
  }
  const endings = T => [...new Set(Object.values(T.knots).flatMap(k => [k.end, ...(k.choose || []).map(c => c.end)]).filter(Boolean))];
  // Is this a tale that can be played? Returns what is wrong with it, in plain words, or null.
  function wrong(T) {
    const text = (s, n = 1200) => typeof s === "string" && s.length > 0 && s.length <= n, bad = [];
    if (!T || typeof T !== "object" || T.format !== FORMAT) return `The file must say "format": "${FORMAT}".`;
    if (!/^[a-z0-9-]{1,40}$/.test(T.id || "")) return "It needs an id of small letters, numbers and dashes."; for (const k of ["title", "who", "about"]) if (!text(T[k], 400)) return `It needs a ${k}.`;
    if (!Number.isInteger(T.edition) || T.edition < 1) return "It needs an edition, a whole number from 1."; if (T.year !== undefined && !(Number.isInteger(T.year) && T.year >= 2026)) return "The year must be 2026 or later.";
    if (!T.slots || typeof T.slots !== "object" || Array.isArray(T.slots)) return "It needs slots, even if empty: {}."; for (const [k, l] of Object.entries(T.slots)) if (!/^\w+$/.test(k) || !Array.isArray(l) || !l.length || !l.every(s => text(s, 200))) return `The slot "${k}" must be a list of words.`;
    if (!T.knots || typeof T.knots !== "object" || !has(T.knots, T.start)) return "Its start must be one of its knots.";
    const later = Object.values(T.knots).some(k => k?.later), set = (s, w) => { if (!s) return; if (has(s, "share") && !(Number.isInteger(s.share) && s.share >= 0 && s.share <= 1000)) bad.push(`${w}: share must be 0 to 1000.`); if (has(s, "year") && !(Number.isInteger(s.year) && s.year >= 2026 && s.year < 1e6)) bad.push(`${w}: the year must be from 2026.`); if (has(s, "where") && !text(s.where, 40)) bad.push(`${w}: "where" must be a word.`); };
    const num = (v, a, b) => typeof v === "number" && v >= a && v <= b, stage = (s, w) => { if (s === undefined) return; if (!s || typeof s !== "object" || (has(s, "at") && !(Array.isArray(s.at) && s.at.length === 2 && num(s.at[0], 0, 15) && num(s.at[1], -40, 20))) || (has(s, "look") && !num(s.look, -7, 7)) || (has(s, "up") && !num(s.up, -1.3, 1.3)) || (has(s, "moment") && !num(s.moment, -60, 0)) || (has(s, "ago") && !num(s.ago, 0, 60)) || (has(s, "laps") && !(Number.isInteger(s.laps) && num(s.laps, 1, 110))) || (has(s, "called") && !text(s.called, 60))) bad.push(`${w}: something in its stage is out of range.`); };
    if (T.page !== undefined && T.page !== "walk") return 'A page can only be "walk".';
    const to = (x, w) => { if (x === "@later" ? !later : !has(T.knots, x ?? "")) bad.push(`${w} leads to "${x}", which isn't there.`); };
    for (const [id, k] of Object.entries(T.knots)) {
      if (!k || !text(k.say)) { bad.push(`"${id}" has no words.`); continue; } set(k, `"${id}"`); stage(k.stage, `"${id}"`); if (T.page && id === T.start && !k.stage?.at) bad.push("A story in the tunnel must start with a place to stand.");
      if (k.end) { if (!text(k.end, 120)) bad.push(`"${id}": an ending needs a title.`); if (!later) bad.push(`"${id}" ends, but no knot is marked "later" to go on to.`); } else if (k.choose) { if (!Array.isArray(k.choose) || !k.choose.length || k.choose.length > 9) { bad.push(`"${id}" needs 1 to 9 choices.`); continue; } for (const c of k.choose) { if (!text(c?.say, 200)) bad.push(`"${id}" has a choice with no words.`); set(c?.set, `"${id}"`); stage(c?.stage, `"${id}"`); if (c?.then) { if (!text(c.then)) bad.push(`"${id}" has a result with no words.`); if (!c.end) to(c.to, `"${id}"`); else if (!later) bad.push(`"${id}" ends, but nothing is marked "later".`); } else to(c?.to, `"${id}"`); } } else to(k.to, `"${id}"`);
    }
    return bad[0] || null;
  }
  root.TALE = { FORMAT, count, people, at, endings, wrong, mix, trail: (T, a) => { const l = []; return at(T, a, l) ? l : null; } };
})(typeof window !== "undefined" ? window : globalThis);
