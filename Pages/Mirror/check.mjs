// Checks the figures quoted in IDEAS.md and on the page:  node Pages/Mirror/check.mjs
import "./mirror.js";
import "./level.js";
import "./loop.js";
import "./link.js";
import "./signal.js";
import "./map.js";
import "./walk.js";
import "./earth.js";
import "./ground.js";
import "./tale.js";
import "./tales.js";
import "./tour.js";
import "./story.js";
const M = globalThis.MIRROR, r = M.ring(), s = M.square(), low = M.square({ lap: 1.4e7 * 4 / M.K.c, D: 97 }), g = M.gyro();
const best = M.square({ ref: 0.99999 });
let bad = 0;
const t = (what, got, want, tol = 0.02) => {
  const ok = Math.abs(got - want) <= Math.abs(want) * tol; if (!ok) bad++;
  console.log(`${ok ? "ok  " : "FAIL"} ${what}: ${+got.toPrecision(4)} (quoted ${want})`);
};
t("ring: chambers", r.chambers, 2000, 0); t("ring: delay, s", r.delay, 0.134);
t("ring: light left", r.light, 0.67); t("ring: dots", r.dots, 1020); t("ring: view, degrees", r.view * 180 / Math.PI, 9.8);
t("ring: dip of a tube, m", r.dip, 7.8); t("ring: surface error, nm", r.surface * 1e9, 0.44);
t("ring: rock, km^3", r.rock, 336); t("ring: years for everyone", r.years, 87);
t("ring: gyroscope, microseconds", g.t * 1e6, 0.414); t("ring: gyroscope, million waves", g.waves / 1e6, 226);
t("ring: pressure for 1% loss, Pa", M.air(), 2.15);
t("square: side, km", s.side / 1e3, 74948); t("square: mirror orbit radius, km", s.radius / 1e3, 52996);
t("square: orbit, hours", s.day, 33.7); t("square: clearance over the ground, km", s.clear / 1e3, 31100);
t("square: dots", s.dots, 1007); t("square: mirror length, m", s.long, 318); t("square: mirror area, m^2", s.area, 56230);
t("square: mirror mass, tonnes", s.mass / 1e3, 1125); t("square: hollow of the curve, micrometres", s.hollow * 1e6, 84);
t("square: one dot, nanoradians", s.dot * 1e9, 3); t("square: lead, m", s.lead, 686); t("square: bow, m", s.bow, 242);
t("square: surface error, nm", s.surface * 1e9, 14); t("square: silver, light left", M.square({ ref: 0.98 }).light, 0.92);
t("square: held light to 1%, hours", best.fade, 32);
t("low square: delay, s", low.delay, 0.187); t("low square: dots", low.dots, 1000); t("low square: clearance, km", low.clear / 1e3, 629);
const e = M.earth(), L = l => M.earth({ lambda: l });
t("box: mirror orbit radius, km", e.radius / 1e3, 42164); t("box: side, km", e.side / 1e3, 59629);
t("box: lap, s", e.lap, 0.796); t("box: up and down, s", e.leg, 0.239); t("box: whole delay, s", e.delay, 1.03);
t("box: loop picture, dots", e.loopDots, 1000); t("box: one box, dots", e.dots, 325); t("box: boxes per loop", e.boxes, 9, 0);
t("box: light left (silver)", e.light, 0.52); t("box: mirror length, m", e.long, 283); t("box: each mirror, tonnes", e.mass / 1e3, 889);
t("box: lead, m", e.lead, 611); t("box: gyroscope, microseconds", e.gyro * 1e6, 11.5); t("box: a ball falls, m", e.fall, 5.2);
t("box: 1.5 m drop takes, s", Math.sqrt(3 / 9.81), 0.553); t("box: loop dots at 2 um", L(2e-6).loopDots, 275);
t("box: loop dots at 10 um", L(1e-5).loopDots, 55); t("box: photons a dot a second, millions", M.photons(50000, e.light) / 1e6, 4.7, 0.05);
t("box: years, 20 loops, a minute each", M.K.people * 60 / (20 * e.boxes) / M.K.year, 87);
t("box: one dot at the Moon, m", 1.22 * M.K.lambda / 200 * 3.844e8, 1.3); t("box: area against Webb", Math.PI * 1e4 / 25.4, 1240);
const pl = M.plan();
t("plan: windows a set, 325 dots", M.windows(325), 9, 0); t("plan: windows, 32 dots", M.windows(32), 841, 0); t("plan: windows, 1 dot", M.windows(1), 110889, 0);
t("plan: sets, Great Box, an hour", pl.use.great, 503); t("plan: Great Box, light", M.kept(3600), 0.83); t("plan: sets, 32 dots, a day", M.need(32, 86400), 129);
t("plan: sets, 1 dot, a day", M.need(1, 86400), 0.98); t("plan: sets spare", pl.left, 41, 0.03); t("plan: live windows", pl.live, 34500, 0.03);
t("plan: telescope, 32 dots, m", M.scope(32), 3.8); t("plan: telescope, 1 dot, cm", M.scope(1) * 100, 12); t("plan: million tonnes", pl.mass / 1e9, 3.2);
t("plan: photons a dot a second after a day", M.photons() * M.kept(86400), 116000); t("model: 10 km pair holds, s", M.reach(0.99999, 1e4), 15.4); t("model: its mirrors for 32 dots, m", M.beamFor(32, 1e4), 0.46);
const sun = M.sun(), Y = M.K.year, ly = M.K.c * Y;
t("chain: 900 sets, Great Box, hours", M.room(900, 325) / 3600, 1.8); t("chain: 66,231 sets, Great Box, days", M.room(66231, 325) / 86400, 5.5);
t("chain: 900 sets, 32 dots, days", M.room(900, 32) / 86400, 7); t("chain: 66,231 sets, 32 dots, years", M.room(66231, 32) / Y, 1.4);
t("chain: 900 sets, one spot, years", M.room(900, 1) / Y, 2.5); t("chain: 66,231 sets, one spot, years", M.room(66231, 1) / Y, 185);
t("chain: mirror's sight of the ground, cm", 1.22 * M.K.lambda * e.up / 200 * 100, 12); t("chain: peak to peak at Everest's height, km", 2 * M.horizon(8849) / 1e3, 672);
t("sun: lap, minutes", sun.lap / 60, 47); t("sun: reach, years", sun.reach / Y, 10.3); t("sun: silver reach, days", M.sun(0.98).reach / 86400, 1.85);
t("sun: beam, 1,000 dots, km", sun.beam(1000) / 1e3, 11.9); t("sun: beam, 1 dot, m", sun.beam(1), 377); t("sun: 32-dot windows hold, days", 841 * sun.lap / 86400, 27.5);
t("sun: lead, km", sun.lead / 1e3, 21000); t("star: light-year mirrors for 1 dot, km", M.beamFor(1, ly) / 1e3, 80); t("star: for 32 dots, km", M.beamFor(32, ly) / 1e3, 450);
t("lift: 1 set, years", M.lift(1), 3.1); t("lift: 900 sets, years", M.lift(900), 60); t("lift: 12,067 sets, years", M.lift(12067), 87); t("lift: 66,231 sets, years", M.lift(66231), 105);
const LL = globalThis.LONGLOOP, B = LL.build(), whole = LL.loops(B);
t("loop: small loops on the planet", B.N, 294, 0); t("loop: after the first layer, loops left", LL.loops(B, 2 * B.N - 1).length, 1, 0);
t("loop: with all layers, loops left", whole.length, 1, 0); t("loop: every tube end is in it", whole[0].length, B.nodes, 0);
t("loop: a day, layers' height, km", M.height(86400) / 1e3, 0.127); t("loop: a year, km", M.height(Y) / 1e3, 46); t("loop: a century, km", M.height(100 * Y) / 1e3, 3000);
t("loop: crust made into tube, years", M.holds(2.77e22) / Y, 2930); t("loop: whole Earth, years", M.holds(5.972e24) / Y, 631000);
t("loop: one layer against all human-made mass", M.layer(50) * M.K.c * 1000 / 1.1e15, 9.3); t("loop: reflections in one layer, billions", M.layer(50) * M.K.c / 1e4 / 1e9, 1.02);
t("sail: 10% of light, 100 years, sees back", M.sail(0.1, 100).back, 18.2); t("sail: speed of the past", M.sail(0.1, 100).rate, 0.82); t("sail: 90%, after 100 years", M.sail(0.9, 100).back, 94.7);
t("long shot: Gaia BH1, billions of years a photon", 1 / M.retro(1560, 9.6) / Y / 1e9, 47);
t("gag: a millisecond, km of tube", M.tube(0.001) / 1e3, 300); t("gag: 400 ms, km", M.tube(0.4) / 1e3, 120000); t("gag: half a second, times round the Earth", M.tube(0.5) / (2 * Math.PI * M.K.R), 3.74);
t("gag: 1890, seen in 2026, light-years away", (2026 - 1890) / 2, 68, 0);
{ const ways = 4 * Math.PI / globalThis.LINK.spec().dot ** 2, ground = 4 * Math.PI * M.K.R ** 2;
t("one spot: directions, trillions", ways / 1e12, 382); t("Earth, trillion square metres", ground / 1e12, 510); t("one spot: m2 of Earth a direction", ground / ways, 1.3, 0.03);
t("one spot: dots all round, as sharp as the eye, millions", 4 * Math.PI * (180 / Math.PI * 60) ** 2 / 1e6, 149);
t("addresses: place, way, second of a day (x 10^24)", ground * 360 * 180 * 86400 / 1e24, 2.86); }
{ const K = globalThis.LINK, S = K.spec(), ray = (y, s, r) => K.chamber(y, s, r), off = (a, b) => Math.hypot(...a.map((v, i) => v - b[i]));
t("link: light in flight, microseconds", S.inFlight * 1e6, 66.7); t("link: mirror length, m", S.mirrorLong, 5.2); t("link: mirror, tonnes", S.mirrorMass / 1e3, 3.8);
t("link: aim, billionths of a radian", S.point * 1e9, 0.14, 0.03); t("link: air, tonnes", S.air / 1e3, 425); t("link: light, millionths of a watt", S.power * 1e6, 3.4);
t("link: rock, million m3", S.rock / 1e6, 0.93); t("link: steel, thousand t", S.tubePerMetre * K.L / 1e6, 35); t("link: pressure halfway, Pa", S.midPressure, 0.0059);
t("link: years to dig", S.dig, 1.8); t("ring: years with 100 machines", S.ringDig, 73); t("swap: least light through, %", (1 - K.blocked(0)) * 100, 99.66, 0.001);
t("swap: rolled 3 m, picture moves (dots)", Math.max(...[-1.5, 0, 1.5].map(y => off(ray(y, 0, true), ray(y, 3, true)))) / S.dot, 0, 1e-6); t("swap: slid straight 3 m, dots off", off(ray(0, 0), ray(0, 3)) / S.dot, 1650);
const T = K.towns(8, 12), go = n => { for (let i = 0; i < n; i++) T.tick(); }; go(40);
t("splice: before, own backs", (T.a.see.who === "a" && T.b.see.who === "b") ? 1 : 0, 1); T.joined = true; go(40);
t("splice: after, each other's", (T.a.see.who === "b" && T.b.see.who === "a") ? 1 : 0, 1); T.b.open = false; go(40);
t("splice: one box closed, own back, whole loop", T.a.see.who === "a" ? T.t - T.a.see.t : 0, 20); }
{ const A = globalThis.MAP, P = A.plan(), L = globalThis.LONGLOOP, y = x => A.NOW + x;
t("map: surface full", y(P.surface), 2412, .0004); t("map: grows faster than light", y(P.rate), 2706, .0004); t("map: oldest moment kept", y(P.kept), 2677, .0004); t("map: Earth used up", y(P.end), 2994, .0004); t("map: oldest light slips out", y(P.last), 633900);
t("map: 50-year doubling, faster than light", y(A.plan({ twice: 50 }).rate), 3726, .0004);
let lo = 0, hi = .1; for (let i = 0; i < 40; i++) { const m = (lo + hi) / 2; A.plan({ mirror: 1 - m }).stay ? hi = m : lo = m; } t("map: OLAP share that houses everyone in time, %", hi * 100, 1.4, .03);
// Count the light by brute force: a moment stays inside only while the loop is longer than the way it has come.
let old = 0; for (let x = 1; x < 960; x += 1) while (x - old > P.light(x) + 1e-9) old += .05; t("map: oldest moment, counted step by step", y(old), y(P.kept), .0004);
const B = L.build({}), cut = L.build({ skip: A.ground(B, .2) }); t("map: 80% OLAP, loops", L.loops(cut).length, 37, 0); t("map: 30% OLAP, loops", L.loops(L.build({ skip: A.ground(B, .7) })).length, 1, 0);
t("map: elevator telescope at the nearest star, m", A.sharp(2 * A.GEO * M.K.R, 4.25), 320); t("map: how many, 10^18", Number(A.COUNT) / 1e18, 3.9);
let same = 0; for (let i = 0n; i < 500n; i++) { const n = i * (A.COUNT / 499n - 1n), m = A.read(n); if (A.number(m) === n) same++; } t("map: numbers that come back the same", same, 500, 0); t("map: past the last number", A.read(A.COUNT) === null ? 1 : 0, 1, 0);
const w = A.world(B, 587, { number: 7n }).trimEnd().split("\n"), g = w.slice(2); t("level: lines as Sieve writes them", w[0] === "sieve-personal-world-v2" && w[1] === "seed 7" && g.every(l => { const q = l.match(/^ground (-?\d+) (-?\d+) 9$/); return q && [q[1], q[2]].every(v => v % 10 == 0 && Math.abs(v) <= 320); }) && new Set(g).size === g.length ? 1 : 0, 1, 0); }
{ const A = globalThis.MAP, L = globalThis.LONGLOOP, D = globalThis.GROUND, K = M.K, P = A.plan(), y = x => A.NOW + x, D2 = Math.PI / 180, at = (a, b) => [Math.cos(a * D2) * Math.cos(b * D2), Math.cos(a * D2) * Math.sin(b * D2), Math.sin(a * D2)], sky = x => A.stack(P.tube(x), 1, .03), when = f => y(A.until(P, f));
t("space: 100 km up", when(x => sky(x).height >= 1e5), 2631, .0004); t("space: past the elevators", when(x => sky(x).top >= A.GEO), 2882, .0004); t("space: too tall for plain steel, 6.5 km", when(x => sky(x).height >= 6500), 2552, .0004);
t("space: whole Earth, times its radius", A.stack(A.WHOLE, 1, .03).top, 24.2, .005); t("space: kg a cubic metre", 1000 / 2500, .4); t("space: detail at the nearest star, m", A.sharp(2 * A.stack(A.WHOLE, 1, .03).top * K.R, 4.25), 87); t("space: the same in 2412, km", A.sharp(2 * K.R, 4.25) / 1e3, 2.1);
t("space: energy, 10^32 J", A.lifted(A.WHOLE) / 1e32, 2.15); t("space: needs all Earth's sunlight", when(x => A.power(P, x) > A.SUNLIGHT), 2662, .0004); let top = 0; for (let x = 0; x < P.end - 1; x++) top = Math.max(top, A.power(P, x)); t("space: most power, % of the Sun", top / 3.828e26 * 100, .035);
const slow = (n, km) => { let s = 0, p = 0; for (let i = 1; i <= n; i++) { const m = km * i / n, e = A.lifted(m); s += (e - p) / (1361 * Math.PI * (A.stack(m).top * K.R) ** 2); p = e; } return s / K.year; }; t("space: on the sunlight that falls on it, years", slow(5000, A.WHOLE), 230000);
const a = (P.tube(446.5) - P.tube(445.5)) * 1e3 / 365.25; t("space: tonnes a day in 2472, billions", a / 1e9, 7.75); t("space: elevators that would take", a / 1e5, 77500); const g = 42164000; t("space: up an elevator, million J/kg", (K.GM * (1 / K.R - 1 / g) - K.spin ** 2 * (g * g - K.R ** 2) / 2) / 1e6, 48.5); t("space: up the stack in 2472, thousand J/kg", 9.81 * A.stack(P.tube(446)).height / 2 / 1e3, 2, .03);
t("space: the day at the end, days", .4 * A.stack(A.WHOLE).top ** 2 / .3307 * .9973, 695); t("space: weight at the end, g", 1 / A.stack(A.WHOLE).top ** 2, .00174);
const cells = D.cells(16), eye = L.eyes(L.ball(16), 46, A.FIRST), open = new Set(eye.list), B = L.grow({ start: A.FIRST, cost: i => cells[i].hard, open }), T = L.thread(B); t("eyes: furthest place, km", eye.furthest * 6371, 2760, .002); t("eyes: ever built over", B.steps.filter(s => s.L && open.has(s.cells.at(-1) % B.N)).length, 0, 0); t("one point: covers the Earth", B.first[0], 1536, 0);
t("one point: easiest ground", cells.map((c, i) => [c.land > .95 ? c.hard : 99, i]).sort((p, q) => p[0] - q[0])[0][1], A.FIRST, 0);
let one = 0; for (const k of [1, 2, 700, 1536, 1540, 5000, B.steps.length, 1537, 3]) { T.to(k); const l = L.loops(B, k); let c = l[0][0], n = 0; do { c = T.next[c]; n++; } while (c !== l[0][0] && n < 1e6); if (l.length === 1 && n === l[0].length && T.next.filter(v => v >= 0).length === n) one++; } t("one point: always one loop, forwards and back", one, 9, 0);
const lay = A.STATIONS.map(A.lay), near = (a, b) => Math.max(...lay.map(v => v.reduce((q, x, i) => q + x * at(a, b)[i], 0))); t("OLAP: stations where UCBID has them", [[60.876, 26.416], [20.203, -104.922], [59.339, 126.707], [22.037, -6.355], [21.932, 58.904], [59.531, -74.285], [-.098, 116.241], [-29.124, 26.187], [.098, -63.759], [-30.381, 135.251], [30.196, 97.269], [64.388, -153.962], [6.14, 26.252]].filter(([a, b]) => near(a, b) > Math.cos(.002 * D2)).length, 13, 0);
t("data: Tibet, m", D.at(at(33, 88)).height, 5000, .08); t("data: London is land, Atlantic is not", D.at(at(51.8, -.5)).land > .5 && D.at(at(30, -40)).land === 0 ? 1 : 0, 1, 0); t("data: Japan is near a plate edge, km", D.at(at(36, 139)).edge < 100 ? 1 : 0, 1, 0);
let same = 0; for (let i = 0n; i < 500n; i++) { const n = i * (A.COUNT2 / 499n - 1n); if (A.number2(A.read2(n)) === n) same++; } t("map 2: numbers that come back the same", same, 500, 0); t("map 2: how many, 10^23", Number(A.COUNT2) / 1e23, 6.07); t("map 2: number 0 is the first map", Number(A.number2({})), 0, 0);
const S = globalThis.STORY, stops = S.chapters.flatMap(c => c.stops || []); t("story: every stop is a place", S.chapters.flatMap(c => (c.stops || []).filter(s => s.stay > 0 && s.say && (c.page ? s.at.length === 2 : c.space ? A.read(s.map) : A.read2(s.map)))).length, stops.length, 0);
t("story: every chapter has its moment", S.all.filter(c => { const m = A.read2(c.map), P = A.plan({ mirror: m.share / 1000, twice: m.twice }); return Math.abs(A.NOW + P.at(m.moment / 10000) - c.year) < (c.year > 2994 ? 2 : .6); }).length, S.all.length, 0); t("story: no two chapters share an id", new Set(S.all.map(c => c.id)).size, S.all.length, 0);
for (const c of S.chapters.filter(c => c.page && c.stops)) { const W = globalThis.WALK.create({}), p = { x: 2.2, z: -19 }; let ok = 0, z = 0; for (const s of c.stops) { if (s.door) W.unlock(z, W.code); const r = W.route(z, p, s.at); if (r && r.every(([x, y]) => { const n = 60, a = { ...p }; p.x = x; p.z = y; return Array.from({ length: n + 1 }, (_, i) => W.free(z, a.x + (x - a.x) * i / n, a.z + (y - a.z) * i / n)).every(Boolean); })) ok++; z += 20; } t("story: " + c.title + ", every stop can be walked to", ok, c.stops.length, 0); t("story: a shut door stops it", globalThis.WALK.create({}).route(0, { x: 8, z: 12 }, [8.6, 16.2]) === null ? 1 : 0, 1, 0); }
t("story: the loop is as long as the Earth is round", when(x => P.tube(x) * 1000 > 2 * Math.PI * K.R), 2062, .0004);
const sea = 1.4e21 * 2.016 / 18.015, heavy = sea / 1.008 * 1.56e-4 * 2.014 * 3.45e14, light = sea * 6.4e14, all = A.lifted(A.WHOLE); t("Sun: the sea's heavy hydrogen, % of the energy", heavy / all * 100, 8, .1); t("Sun: the sea's ordinary hydrogen, times the energy", light / all, 470, .03);
const area = top / 1361 / .2 / 25; t("Sun: panels close in, million km2 million", area / 1e18, 19.5, .03); t("Sun: a kilogram a square metre, % of Mercury", area / 3.3e23 * 100, .0059, .03); t("Sun: ring as warm as, K, if a tenth is wasted (800 C)", (() => { let h = 0; for (let x = 0; x < P.end - 1; x++) h = Math.max(h, .1 * A.power(P, x) / 4 / Math.PI / (A.stack(P.tube(x)).top * K.R) ** 2); return (h / 5.67e-8) ** .25; })(), 1070, .02); { const E = globalThis.TALE, T = globalThis.TALES[0], N = E.count(T); t("tale: every one is sound", globalThis.TALES.filter(x => !E.wrong(x)).length, globalThis.TALES.length, 0); t("tale: families, 10^14", Number(N) / 1e14, 1.065); t("tale: endings", E.endings(T).length, 49, 0);
let r = 7; const rnd = k => (r = (Math.imul(r, 48271) >>> 0) % 2147483647, r % k), seen = new Set(); let dead = 0, odd = 0, same = 0, long = 0; for (let i = 0; i < 260; i++) { let p = "", m = null; const n = N * BigInt(rnd(1e6)) / 1000000n; for (let k = 0; k < 40; k++) { m = E.at(T, { number: n, path: p }); if (!m) { dead++; break; } if (m.end) seen.add(m.end); if (/[{}]|undefined|NaN|null/.test(m.say + m.choose.map(c => c.say)) || !A.read2(m.map)) odd++; p += rnd(m.choose.length || 1); } if (m) { long++; if (JSON.stringify(E.at(T, { number: String(n), path: p.slice(0, -1) })) === JSON.stringify(m)) same++; } }
t("tale: ways that stop dead", dead, 0, 0); t("tale: words that went wrong", odd, 0, 0); t("tale: the same address, the same words", same, long, 0); t("tale: endings met by wandering", seen.size, 49, 0); const far = E.at(T, { number: 5, path: "00000" + "0".repeat(1500) }); t("tale: still going after 1,500 steps", far && far.year > 9999 ? 1 : 0, 1, 0);
const votes = [0, 1, 2, 3, 4].map(v => A.plan({ mirror: T.knots.level.choose[v].set.share / 1000 })); t("tale: one part in 200 is too little, one in 50 enough", !votes[1].stay && votes[2].stay ? 1 : 0, 1, 0); t("tale: room below when the ground runs out, %", votes[1].homes(votes[1].surface) * 100, 35, .03); t("tale: one in 50 is ready before the ground runs out", votes[2].housed < votes[2].surface && votes[2].surface - votes[2].housed < 15 ? 1 : 0, 1, 0); t("tale: half was ready long before 2400", A.NOW + votes[3].housed < 2340 ? 1 : 0, 1, 0);
t("tale: bad files are refused", [null, {}, { ...T, start: "x" }, { ...T, knots: { ...T.knots, leaflet: { say: "a", to: "nowhere" } } }, { ...T, slots: { a: [] } }, { ...T, knots: { ...T.knots, table: { say: "a", choose: [{ say: "b", set: { share: -4 }, to: "level" }] } } }].filter(x => E.wrong(x)).length, 6, 0);
const U = globalThis.TALES[1], seen2 = new Set(), W = globalThis.WALK.create({}); W.unlock(0, W.code); let stuck = 0, lost = 0, q = 3; const rnd2 = k => (q = q * 48271 % 2147483647, q % k); for (let i = 0; i < 200; i++) { let p = "", me = null; const n = E.count(U) * BigInt(rnd2(1e6)) / 1000000n; for (let k = 0; k < 40; k++) { const m = E.at(U, { number: n, path: p }); if (!m) { stuck++; break; } if (m.end) seen2.add(m.end); if (/[{}]|undefined|[?!]” Said/.test(m.say) || !m.stage?.at || !W.free(1, ...m.stage.at)) lost++; if (i < 3 && k < 12 && me && !W.route(1, me, m.stage.at)) lost++; me = { x: m.stage.at[0], z: m.stage.at[1] }; p += rnd2(m.choose.length || 1); } }
t("who may look: ways that stop dead", stuck, 0, 0); t("who may look: places nobody could stand or walk to", lost, 0, 0); t("who may look: endings met by wandering", seen2.size, E.endings(U).length, 0); t("who may look: she is at the board, then it is wiped", W.board(U.knots.there.stage.moment) && !W.board(U.knots.there.stage.moment + 10) && Math.hypot(W.worker(-22).x - 9.1, W.worker(-22).z - 10.9) < .1 ? 1 : 0, 1, 0); t("who may look: she goes through the door", W.worker(U.knots.follow.stage.moment + 7).z > 16 ? 1 : 0, 1, 0);
const V = globalThis.TALES[2], seen3 = new Set(); let stop3 = 0, bad3 = 0, z3 = 11; const rnd3 = k => (z3 = z3 * 48271 % 2147483647, z3 % k); for (let i = 0; i < 400; i++) { let p = ""; const n = E.count(V) * BigInt(rnd3(1e6)) / 1000000n; for (let k = 0; k < 50; k++) { const m = E.at(V, { number: n, path: p }); if (!m) { stop3++; break; } if (m.end) seen3.add(m.end); if (/[{}]|undefined|NaN|null|[?!]” Said/.test(m.say + m.choose.map(c => c.say)) || !A.read2(m.map)) bad3++; p += rnd3(m.choose.length || 1); } }
t("the last lift: ways that stop dead", stop3, 0, 0); t("the last lift: words that went wrong", bad3, 0, 0); t("the last lift: endings met by wandering", seen3.size, E.endings(V).length, 0);
{ const R = 6378, H = 35786, v = H / (7 * 24), L = A.plan({ mirror: 1 }); t("the last lift: a week to the top, km/h", v, 213, .01); t("the last lift: weight after half a day", (R / (R + v * 12.5)) ** 2, .5, .02); t("the last lift: 29 years, as a share of the way to the Sun", 29 * 365.25 / 14 * 2 * H / 149.6e6, .33, .12); t("the last lift: minutes spent passing in 20 years", 20 * 52.18 * .25 / 60, 4, .1); t("the last lift: the lifts are up by 2472", L.lift(2472 - A.NOW), 1, .02); }
const G = globalThis.TALES[3], seen4 = new Set(); let stop4 = 0, bad4 = 0, z4 = 5; const rnd4 = k => (z4 = z4 * 48271 % 2147483647, z4 % k); for (let i = 0; i < 500; i++) { let p = ""; const n = E.count(G) * BigInt(rnd4(1e6)) / 1000000n; for (let k = 0; k < 90; k++) { const m = E.at(G, { number: n, path: p }); if (!m) { stop4++; break; } if (m.end) seen4.add(m.end); if (/[{}]|undefined|NaN|null|[?!]” Said/.test(m.say + m.choose.map(c => c.say)) || !A.read2(m.map)) bad4++; p += rnd4(m.choose.length || 1); } }
t("the signal: ways that stop dead", stop4, 0, 0); t("the signal: words that went wrong", bad4, 0, 0); t("the signal: endings met by wandering", seen4.size, E.endings(G).length, 0);
t("the signal: days of light in the loop when it opens", A.plan({ mirror: 1 }).light(2502 - A.NOW) * 365.25, 9, .02); t("the signal: four hours of light, in distances to the Sun", 4 * 3600 * 299792.458 / 149.6e6, 29, .01);
{ const Z = globalThis.SIGNAL, H = Z.LIGHTHOUR, town = Z.arrive({ L: 4 * H }), star = 4.25 * Z.LY, n = 1e5; let lo = 1, hi = 1e6; const find = (w, a, b) => { for (let i = 0; i < 99; i++) { const m = Math.sqrt(a * b); Z.arrive({ L: m, watts: w }).dots > n ? a = m : b = m; } return a; };
t("signal: joules in nine days of light", Z.OWN * 8.914 * 86400, 2.6, .01); t("signal: specks a second at the town, millions", town.specks / 1e6, 8.2, .01); t("signal: beam at the town, km", town.wide / 1000, 24, .03); t("signal: dots across at the town", Z.picture(town.dots).w, 361, 0); t("signal: how far its own light makes a picture, light-hours", find(Z.OWN, H, 1e4 * H) / H, 11.4, .01);
t("signal: watts for a picture at the nearest star", Z.needs(n, { L: star }), 36, .01); t("signal: beam there, km", Z.arrive({ L: star }).wide / 1000, 228000, .01); t("signal: every direction, town, billion watts", Z.needs(n, { L: 4 * H, every: true }) / 1e9, 135, .01); t("signal: every direction, nearest star, in Earths of sunlight", Z.needs(n, { L: star, every: true }) / Z.SUNLIGHT, 67, .01); t("signal: a power station reaches, light-years", find(1e9, Z.LY, 1e6 * Z.LY) / Z.LY, 22500, .01); t("signal: watts at 1,000 light-years, millions", Z.needs(n, { L: 1000 * Z.LY }) / 1e6, 2, .02);
t("signal: a mirror ten light-years off, km", Z.back({ watts: 1e9, L: 10 * Z.LY }) / 1000, 3.4, .02); t("signal: the same at one light-year, m", Z.back({ watts: 1e9, L: Z.LY }), 343, .01); t("signal: by daylight, to see a country, km", Z.daylight(1e6, 10 * Z.LY) / 1000, 63, .01); t("signal: by daylight, to see you, times the distance to the Sun", Z.daylight(1, 10 * Z.LY) / Z.AU, .42, .02);
const m = Z.back({ watts: 1e9, L: Z.LY }), S = 1e9 / (6.62607e-34 * Z.c / Z.lambda) * .5 * Z.caught(100, m, Z.LY) * Z.caught(m, 100, Z.LY); t("signal: there and back, specks a second, millions", S / 1e6, 1, .001); }
{ const Q = globalThis.TALES.find(x => x.id === "the-last-gap"), met = new Set(); let stop = 0, bad = 0, z = 9; const roll = k => (z = z * 48271 % 2147483647, z % k); for (let i = 0; i < 500; i++) { let p = ""; const n = E.count(Q) * BigInt(roll(1e6)) / 1000000n; for (let k = 0; k < 60; k++) { const m = E.at(Q, { number: n, path: p }); if (!m) { stop++; break; } if (m.end) met.add(m.end); if (/[{}]|undefined|NaN|null|[?!]” Said/.test(m.say + m.choose.map(c => c.say)) || !A.read2(m.map)) bad++; p += roll(m.choose.length || 1); } }
t("the last gap: ways that stop dead", stop, 0, 0); t("the last gap: words that went wrong", bad, 0, 0); t("the last gap: endings met by wandering", met.size, E.endings(Q).length, 0);
const P = A.plan({ mirror: 1 }), y = P.surface; t("the last gap: hours for light to go round, the day it closes", P.light(y) * 365.25 * 24, 9.5, .01); t("tale: speech that carries on keeps its small letter", /said [^,]+, “say it now/.test(E.trail(Q, { number: 0, path: "000000" }).map(m => m.say).join(" ")) ? 1 : 0, 1, 0); t("the last gap: years for a lap in 2706", P.light(2706 - A.NOW), 29, .02); t("the last gap: tube laid that day, million km", (P.tube(y) - P.tube(y - 1 / 365.25)) / 1e6, 1, .04); t("the last gap: years since the first tunnel", y, 386, .002);
const cells = globalThis.GROUND.cells(16), ball = L.ball(16), open = new Set(L.eyes(ball, 46, A.FIRST).list), B = L.grow({ start: A.FIRST, cost: i => cells[i].hard, open }), last = B.steps[B.first[0] - 1].cells.at(-1), v = ball.middle(last); t("the last gap: how far north, degrees", Math.asin(v[2]) * 180 / Math.PI, 11, .06); t("the last gap: how far east, degrees", Math.atan2(v[1], v[0]) * 180 / Math.PI, 138, .01); t("the last gap: how deep, km", -cells[last].height / 1000, 4.2, .02); }
{ const Q = globalThis.TALES.find(x => x.id === "everyones-loop"), met = new Set(); let stop = 0, bad = 0, z = 17; const roll = k => (z = z * 48271 % 2147483647, z % k); for (let i = 0; i < 500; i++) { let p = ""; const n = E.count(Q) * BigInt(roll(1e6)) / 1000000n; for (let k = 0; k < 60; k++) { const m = E.at(Q, { number: n, path: p }); if (!m) { stop++; break; } if (m.end) met.add(m.end); if (/[{}]|undefined|NaN|null|[?!]” Said/.test(m.say + m.choose.map(c => c.say)) || !A.read2(m.map)) bad++; p += roll(m.choose.length || 1); } }
t("everyone's loop: ways that stop dead", stop, 0, 0); t("everyone's loop: words that went wrong", bad, 0, 0); t("everyone's loop: endings met by wandering", met.size, E.endings(Q).length, 0);
const P = A.plan({ mirror: 1 }), y = 2350 - A.NOW; t("book two: endings in all", ["everyones-loop", "room-below", "the-last-gap", "the-last-lift", "the-signal"].reduce((n, id) => n + E.endings(globalThis.TALES.find(x => x.id === id)).length, 0), 161, 0); t("everyone's loop: minutes for light to go round in 2350", P.light(y) * 365.25 * 1440, 66, .01); t("everyone's loop: share of the ground it is under, %", P.tube(y) / A.LAYER * 100, 12, .04); t("everyone's loop: a town's loop, km of tube for one second in 100 laps", 299792.458 / 100, 3000, .001); t("everyone's loop: ground under that, square km", 299792.458 / 100 * .05, 150, .001); }
const X = globalThis.SHELF(null), a = { edition: 1, number: "42", path: "001" }; X.reach("room-below", a); const Y = globalThis.SHELF(X.data()); t("tale: left on the way, and found there", Y.where("room-below").path === "001" && Y.next() === "room-below" ? 1 : 0, 1, 0); Y.found("room-below", "The envelope", { ...a, path: "00101" }); t("tale: an ending is kept, with the way to it", globalThis.SHELF(Y.data()).ends["room-below"]["The envelope"].path === "00101" ? 1 : 0, 1, 0); }
let kept = null; const [c1, c2] = S.chapters.map(c => c.id), X = globalThis.SHELF(null, d => kept = d); X.reach(c1, 3); const Z = globalThis.SHELF(JSON.parse(JSON.stringify(kept))); t("story: left at a stop, and found there", Z.next() === c1 && Z.where(c1) === 3 ? 1 : 0, 1, 0); Z.finish(c1); t("story: finished, then the next chapter", Z.next() === c2 && Z.done[c1] && Z.where(c1) === null ? 1 : 0, 1, 0); t("story: a spoiled save does no harm", globalThis.SHELF({ at: { x: 1, [c1]: 99 }, last: "x" }).next() === c1 ? 1 : 0, 1, 0); }
{ const W = globalThis.WALK.create({ code: 1234 }), p = { x: 2.2, z: -19, yaw: 0 }; t("walk: delay a lap, s", W.window(0, 1).ago, 0.134); t("walk: 110 laps, s", W.window(0, 110).ago, 14.7); t("walk: 110 laps, light", W.window(0, 110).light, 0.012, .03);
W.record(0, p); W.step(1, p, 0, 19.5); W.record(1, p); t("walk: you, halfway, z", W.you(.5).z, (-19 + p.z) / 2); t("walk: walls hold", W.free(1, 1, -5) || W.free(1, 8, 14) ? 1 : 0, 0, 0);
t("walk: board before and after", W.board(-30) && !W.board(0) ? 1 : 0, 1, 0); t("walk: wrong number", W.unlock(2, 9999) ? 1 : 0, 0, 0); t("walk: right number opens it, from then on", W.unlock(3, "1234") && !W.door(2) && W.door(3) && W.free(3, 8, 14) ? 1 : 0, 1, 0);
W.leave(5, 3, 1); W.take(9, 3, 1); t("walk: a lantern only while it was there", [4, 6, 10].map(x => W.thing(x).length).join("") === "010" ? 1 : 0, 1, 0);
W.pull(20); let least = 1; for (let x = 20; x < 35; x += .01) least = Math.min(least, W.through(x)); t("walk: least light during the change, %", least * 100, 99.66, .0005); W.join(40); t("walk: spliced", W.window(41, 8).who === "blue" ? 1 : 0, 1, 0); W.call(42); t("walk: their box closed, twice round", W.window(43, 8).ago / W.LAP || W.window(43, 8).ago / globalThis.WALK.LAP, 16); }
const day = M.tie(12067), sky = e.side, G = globalThis.MIRRORLEVEL, V = G.LEVELS[0];
t("tie: sky reach, 99.999%, hours", M.reach(0.99999, sky) / 3600, 25.4); t("tie: sky reach, 99.99%, hours", M.reach(0.9999, sky) / 3600, 2.5);
t("tie: sky reach, silver, s", M.reach(0.98, sky), 45); t("tie: 20 km tubes reach, s", M.reach(0.99999, 1e4), 15.4);
t("tie: 500 km tubes reach, minutes", M.reach(0.99999, 2.5e5) / 60, 6.4); t("tie: 500 km tube depth, km", 2.5e11 / 8 / M.K.R / 1e3, 4.9);
t("tie: 500 km tube beam, m", M.beamFor(1000, 5e5), 18); t("tie: one layer of tubes holds, hours", M.layer(50) / 3600, 9.45);
t("tie: OLAP's 180 tubes, s", 180 * r.delay, 24); t("tie: sets at 74 km", M.sets(73590), 900); t("tie: sets at 1 km", M.sets(1000), 66231, 0.0001);
t("tie: 1 set, s", M.tie(1).past, 7.2); t("tie: 20 sets, minutes", M.tie(20).past / 60, 2.4); t("tie: 900 sets, hours", M.tie(900).past / 3600, 1.8);
t("tie: 900 sets, light", M.tie(900).light, 0.72); t("tie: a day, hours", day.past / 3600, 24); t("tie: a day, light", day.light, 0.013);
t("tie: a day, million tonnes", day.mass / 1e9, 43); t("tie: a day, surface error, nm", M.surface(4 * day.laps) * 1e9, 0.042);
const four = [270, 450, 630, 90], three = G.arrangement(V, 101033697645n), rightHand = s => G.look(V, s, -0.01).right > G.look(V, s, 0.01).right;
t("level: solved arrangement wins", +G.wins(V, G.look(V, four)), 1, 0); t("level: opening arrangement does not", +G.wins(V, G.look(V, V.mirrors.map(m => m.start))), 0, 0);
t("level: four mirrors keep right on the right", +rightHand(four), 1, 0); t("level: three mirrors swap it", +rightHand(three), 0, 0);
t("level: arrangements", Number(G.count(V)), 268738560000, 0); const sol = G.solutions(V);
t("level: winning arrangements", Number(sol.total), 2168348, 0); t("level: routes", Object.keys(sol.routes).length, 4, 0);
console.log(bad ? `${bad} FAILED` : "All figures hold."); process.exit(bad ? 1 : 0);
