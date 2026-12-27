// Makes voice-units.js: the part of Sieve's voice that the narrator needs. Only run again when the narrator's words change.
//   node make-voice.mjs [folder of the clips as raw 16-bit samples]
// Needs the Sieve folder two levels up (its data/voice and the clips in data/anchors), and ffmpeg to open the clips. A minute or two.
// voice-takes.json holds the takes chosen by ear for the sentences that never change: up to twenty of each were made, and an offline
// recogniser (whisper.cpp) kept the first it heard with the fewest words wrong. A sentence that is not there is made in the ordinary way.
// It listens to many walks through many towns, has the whole hour's voice say every line, and keeps the pieces that were used.
import fs from "node:fs"; import path from "node:path"; import os from "node:os"; import { execFileSync } from "node:child_process"; import { fileURLToPath } from "node:url"; import { Worker, isMainThread, workerData, parentPort } from "node:worker_threads";
import "./street.js"; import "./coil.js"; import "./worlds.js"; import "./people.js"; import "./hands.js"; import "./mix.js"; import "./stories.js"; import "./narrator.js"; import "./voice.js";
const { STREET: S, WORLDS: W, PEOPLE: P, STORIES: Y, NARRATOR: R, VOICE: V } = globalThis, HERE = path.dirname(fileURLToPath(import.meta.url)), SIEVE = path.join(HERE, "../../Sieve"), DATA = path.join(SIEVE, "data/voice/lj-speech"), CLIPS = path.join(SIEVE, "data/anchors/public-domain/voice/lj-speech/clips"), plain = p => p.replace(/\d+$/, "");

// Every sort of thing the narrator can say in one town, by putting them in every sort of place.
export function listen(world, seed) {
  const T = W.find(world).grow(seed, { fall: 1000 + 2026 - 26 * (seed % 3), drop: 10 }), A = P.grow(T, seed), ST = Y.grow(T, A), C = P.crowd(T, A), lines = new Set(), names = new Set(A.all.map(p => p.name)); let r = seed; const rnd = () => (r = Math.imul(r, 1664525) + 1013904223 >>> 0) / 4294967296;
  for (let go = 0; go < 4; go++) {
    const n = R.grow(T, A, ST, { world, seed: go }), me = { x: 0, y: 0, z: 0 }, heard = [];
    for (const v of n.has) lines.add(Y.say(ST, n.me, v, 3300, 0));
    for (let y = 2010 + rnd() * 30, i = 0; i < 1300; i++) {
      y = Math.min(3300, y + 1); const folk = C.tick(y, 1, me), a = folk[Math.floor(rnd() * folk.length)], f = rnd() < .4 && folk.find(q => n.from.has(q.p.id)); if (a) Object.assign(me, { x: a.x, y: a.y, z: a.z }); if (rnd() < .02) heard.push({ e: rnd() < .5 ? n.has[Math.floor(rnd() * n.has.length)].e : ST.events[Math.floor(rnd() * ST.events.length)], seen: true });
      const s = n.next({ year: y, me, folk, light: rnd() * .4, facing: f || a, stopped: rnd() < .02, still: rnd() * 60, heard, up: rnd() < .1 ? 10 + rnd() * 40 : 0, pitch: rnd() < .2 ? 1 : 0, been: rnd() < .1 ? 9999 : 0, busy: false }, 30); if (s) lines.add(s);
    }
  }
  return { lines: [...lines], names: [...names] };
}
function hour(raw) {
  const words = {}; for (let l of fs.readFileSync(path.join(DATA, "cmudict.dict"), "utf8").split("\n")) { const [w, ...p] = l.split("#")[0].trim().split(/\s+/); if (w && !w.includes("(") && p.length && !words[w]) words[w] = p.map(plain); }
  const al = []; for (const l of fs.readFileSync(path.join(DATA, "alignment.tsv"), "utf8").split("\n")) { if (!l || l[0] === "#") continue; const [c, p, s, e] = l.split("\t"); if (!al.length || al[al.length - 1][0] !== c) al.push([c, []]); al[al.length - 1][1].push([plain(p), +s, +e]); }
  const wave = [], names = [], units = new Map(), usual = {};
  for (const [c, ph] of al) {
    names.push(c);
    const f = path.join(raw, c + ".raw"); if (!fs.existsSync(f)) execFileSync("ffmpeg", ["-loglevel", "error", "-y", "-i", path.join(CLIPS, c + ".flac"), "-f", "s16le", "-ac", "1", f]);
    const b = fs.readFileSync(f), x = new Int16Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)), q = wave.push(x) - 1, sq = [["SIL", 0, ph[0][1]], ...ph, ["SIL", ph[ph.length - 1][2], x.length]], m = sq.map(p => Math.floor((p[1] + p[2]) / 2)); m[0] = Math.max(0, sq[1][1] - 1102); m[m.length - 1] = Math.min(x.length, sq[sq.length - 2][2] + 1102);
    for (let k = 0; k + 1 < sq.length; k++) { const n = m[k + 1] - m[k]; if (n < 200 || m[k + 1] > x.length) continue; const key = sq[k][0] + " " + sq[k + 1][0]; if (!units.has(key)) units.set(key, []); units.get(key).push({ c: q, at: m[k], n, k, key }); }
  }
  for (const [key, l] of units) { const n = l.map(t => t.n).sort((a, b) => a - b), h = n.length >> 1, u = usual[key] = n.length % 2 ? n[h] : (n[h - 1] + n[h]) / 2; for (const t of l) t.off = Math.abs(t.n - u) / u; l.sort((a, b) => Math.abs(a.n - u) - Math.abs(b.n - u)); }
  return { wave, names, words, units, usual };
}
const id = t => t.c + ":" + t.k, NEAR = 3;
if (!isMainThread) { const { job, raw } = workerData; if (job.world) parentPort.postMessage(job.world.map(([w, s]) => listen(w, s))); else { const v = V.make(hour(raw)), used = new Set(); for (const s of job.say) for (const p of v.choose(s)) if (p.t.c >= 0) used.add(id(p.t)); parentPort.postMessage([...used]); } }
else if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const raw = process.argv[2] || fs.mkdtempSync(path.join(os.tmpdir(), "voice-")), work = job => new Promise((ok, no) => new Worker(fileURLToPath(import.meta.url), { workerData: { job, raw } }).on("message", ok).on("error", no)), CORES = Math.min(4, os.cpus().length), deal = l => Array.from({ length: CORES }, (_, i) => l.filter((_, k) => k % CORES === i));
  const t0 = Date.now(), tick = w => console.log(`${((Date.now() - t0) / 1000).toFixed(0)} s ${w}`); const D = hour(raw), kinds = ["hands", "mess", "coil", "spiral", "meet", "boxes", "mess+boxes", "coil+meet", "spiral+mess", "free", "coil~lwk.sh", "mess~lwr.od", "empty~", "empty~lwk50.h50o30"], heard = (await Promise.all(deal(kinds.flatMap((w, i) => [[w, 11 + i], [w, 31 + i]])).map(world => work({ world })))).flat(), v = V.make(D), names = new Set(heard.flatMap(h => h.names)), lines = [...new Set(heard.flatMap(h => h.lines))];
  tick("heard");
  // Three of each sort of sentence are enough: the rest differ only in a name or a number. A name is a capital that is not the start of one, or a word nobody has in a dictionary.
  const kind = {}, said = new Set(), need = {}, word = w => w.toLowerCase().replace(/^'+|'+$/g, ""); for (const l of lines) for (const s of v.sentences(l)) { let k = s.replace(/[A-Za-z][A-Za-z']*/g, (w, at) => { const q = word(w); if (at && /[A-Z]/.test(w) && !/^I('|$)/.test(w) || !D.words[q]) { if (!/[A-Z]/.test(w)) console.log("not in the dictionary:", w, "|", s); names.add(w.replace(/'s$/, "")); return "N"; } need[q] = D.words[q]; return q; }); k = k.replace(new RegExp(`\\b(${V.ONES.concat(V.TENS.filter(Boolean)).join("|")})\\b`, "g"), "0").replace(/0( (and )?(hundred |thousand |and )*0)*/g, "0"); if ((kind[k] = (kind[k] || 0) + 1) <= 3) said.add(s); }
  for (const n of [...names].sort().filter((_, i, a) => i % Math.ceil(a.length / 300) === 0)) said.add(`I'm ${n}.`);
  for (let i = 0; i < 1000; i++) for (const w of V.number(String(i))) need[w] = D.words[w]; const every = { ...D, words: need };
  const used = new Set((await Promise.all(deal([...said]).map(say => work({ say })))).flat());
  const could = V.make(every), pairs = new Set(); for (const s of [...said, ...[...names].map(n => `I'm ${n}. ${n}'s, ${n}. ${n} is, and ${n}.`)]) { const p = could.phones(s); for (let i = 0; i + 1 < p.length; i++) pairs.add(p[i] + " " + p[i + 1]); }
  const takes = fs.existsSync(path.join(HERE, "voice-takes.json")) ? JSON.parse(fs.readFileSync(path.join(HERE, "voice-takes.json"), "utf8")) : {}, clip = Object.fromEntries(D.names.map((n, i) => [n, i])), ref = r => { const [c, k] = r.replace(/^-/, "").split(":"); return clip[c] + ":" + k; }; for (const s in takes) for (const r of takes[s].split(" ")) if (!r.endsWith("x")) used.add(ref(r));
  let none = 0; for (const k of pairs) { const l = D.units.get(k); if (!l) none++; else for (const t of l.slice(0, NEAR)) used.add(id(t)); }
  // Written out in runs: pieces that lay next to each other in a recording stay together.
  const keep = [...D.units.values()].flat().filter(t => used.has(id(t))).sort((a, b) => a.c - b.c || a.k - b.k), runs = []; for (const t of keep) { const r = runs[runs.length - 1], p = r && r[r.length - 1]; if (p && p.c === t.c && p.k + 1 === t.k && p.at + p.n === t.at) r.push(t); else runs.push([t]); }
  tick("chosen"); const c = V.coder(), codes = []; let sig = 0, err = 0; for (const t of keep) for (let i = 0; i < t.n; i++) { const x = D.wave[t.c][t.at + i]; const q = c.code(x); codes.push(q); } const back = V.coder(); let j = 0; for (const t of keep) for (let i = 0; i < t.n; i++) { const x = D.wave[t.c][t.at + i], y = back.put(codes[j++]); sig += x * x; err += (x - y) ** 2; } if (codes.length % 2) codes.push(0);
  const sound = Buffer.alloc(codes.length / 2); for (let i = 0; i < sound.length; i++) sound[i] = codes[2 * i] | codes[2 * i + 1] << 4; const usual = {}; for (const t of keep) usual[t.key] = D.usual[t.key];
  const place = new Map(keep.map((t, i) => [id(t), i])), chosen = {}; for (const s in takes) { const l = takes[s].split(" ").map(r => r.endsWith("x") ? r : place.has(ref(r)) ? (r[0] === "-" ? "-" : "") + place.get(ref(r)) : null); if (l.includes(null)) console.log("a take is missing:", s); else chosen[s] = l.join(" "); }
  const out = { said: chosen, words: Object.entries(need).map(([w, p]) => [w, ...p].join(" ")).join("\n"), usual, runs: runs.map(r => `${r[0].k}|${[r[0].key.split(" ")[0], ...r.map(t => t.key.split(" ")[1])].join(" ")}|${r.map(t => t.n).join(" ")}`).join("\n"), sound: sound.toString("base64") };
  const note = fs.readFileSync(path.join(DATA, "cmudict-LICENSE.txt"), "utf8").trim().replace(/\*\//g, "* /");
  fs.writeFileSync(path.join(HERE, "voice-units.js"), `// Made by make-voice.mjs from Sieve's voice (Sieve/data/voice/lj-speech): pieces of LJ Speech, one reader's recordings, public domain,\n// and the sounds of the words the narrator uses, from the CMU Pronouncing Dictionary, whose notice follows.\n/*\n${note}\n*/\nVOICE.data=${JSON.stringify(out)};\n`);
  console.log(`${lines.length} lines, ${Object.keys(kind).length} sorts, ${said.size} sentences, ${names.size} names, ${Object.keys(need).length} words; ${keep.length} pieces in ${runs.length} runs, ${(codes.length / 22050 / 60).toFixed(1)} minutes; pairs never recorded: ${none} of ${pairs.size}; noise ${(10 * Math.log10(sig / err)).toFixed(1)} dB down; file ${(fs.statSync(path.join(HERE, "voice-units.js")).size / 1e6).toFixed(1)} MB`);
  if (process.env.SAID) fs.writeFileSync(process.env.SAID, JSON.stringify(lines)); if (!process.argv[2]) fs.rmSync(raw, { recursive: true });
}
