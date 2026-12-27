// Sieve's own voice, in a page. The same method as Sieve/tools/cli/voice.cpp, step for step: speech made by joining small sounds cut
// from one reader's recordings (LJ Speech, public domain). Each unit runs from the middle of one speech sound to the middle of the next.
// All the takes of a sentence are chosen at once, for the smoothest joins; each join is lined up on the wave and faded over 3 ms.
// The same words always give the same samples. No page here, and nothing is sent anywhere.
// What is different from Sieve: only the takes the narrator needs are carried (voice-units.js, made by make-voice.mjs), not the whole
// hour; a name made up in a town is read as it is spelt; a year is said as a year; and there is a longer rest after a full stop.
(function (root) {
  "use strict";
  const RATE = 22050, EDGE = 512, FADE = 64, SLIDE = 110, PAUSE = 2646, WEIGHT = 20, BINS = 33, REST = .42;
  const HAM = Float64Array.from({ length: EDGE }, (_, i) => .54 - .46 * Math.cos(2 * Math.PI * i / (EDGE - 1))), COS = Float64Array.from({ length: EDGE / 2 }, (_, i) => Math.cos(2 * Math.PI * i / EDGE)), SIN = COS.map((_, i) => -Math.sin(2 * Math.PI * i / EDGE)), REV = Uint16Array.from({ length: EDGE }, (_, i) => { let r = 0; for (let b = 0; b < 9; b++) r |= (i >> b & 1) << 8 - b; return r; });
  // The spectrum at a join: 512 samples, the log of the power at every sixth bin from the fifth.
  const re = new Float64Array(EDGE), im = new Float64Array(EDGE);
  function edge(x, at, n) { for (let i = 0; i < EDGE; i++) { re[REV[i]] = i < n ? x[at + i] * HAM[i] : 0; im[i] = 0; } for (let l = 2; l <= EDGE; l <<= 1) { const h = l >> 1, s = EDGE / l; for (let i = 0; i < EDGE; i += l) for (let k = 0; k < h; k++) { const c = COS[k * s], d = SIN[k * s], a = i + k, b = a + h, p = re[b] * c - im[b] * d, q = re[b] * d + im[b] * c; re[b] = re[a] - p; im[b] = im[a] - q; re[a] += p; im[a] += q; } } const e = new Float32Array(BINS); for (let b = 0; b < BINS; b++) { const i = 5 + 6 * b; e[b] = Math.log(re[i] * re[i] + im[i] * im[i] + 1e-3); } return e; }
  const ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split(" "), TENS = "  twenty thirty forty fifty sixty seventy eighty ninety".split(" ");
  function number(d) { if (d.length > 6) return [...d].map(c => ONES[c]); const n = +d, o = [], under = v => { if (v >= 100) { o.push(ONES[v / 100 | 0], "hundred"); v %= 100; if (!v) return; o.push("and"); } if (v >= 20) { o.push(TENS[v / 10 | 0]); if (v % 10) o.push(ONES[v % 10]); } else o.push(ONES[v]); }; if (n >= 1000) { under(n / 1000 | 0); o.push("thousand"); if (n % 1000) under(n % 1000); } else under(n); return o; }
  const plain = d => number(d).join(" "), year = d => { const a = +d.slice(0, 2), b = +d.slice(2); return a % 10 === 0 && b < 10 ? `${ONES[a / 10]} thousand${b ? " and " + ONES[b] : ""}` : `${plain(String(a))} ${b ? b < 10 ? "oh " + ONES[b] : plain(String(b)) : "hundred"}`; };
  // A made-up name, read as it is spelt. Where a vowel was never recorded beside its neighbour (`has`), it bends to the nearest that was, as a reader's would.
  const SOUNDS = [["sh", "SH"], ["th", "TH"], ["dh", "DH"], ["ch", "CH"], ["ay", "EY"], ["ey", "EY"], ["oo", "UW OW"], ["ou", "UW OW"], ["uo", "UW OW"], ["ee", "IY"], ["ii", "IY"], ["iy", "IY"], ["a", "AA AE AO AH ER"], ["e", "EH EY IH AH"], ["i", "IY IH"], ["o", "OW AO AA AH"], ["u", "UW UH AH"], ["b", "B"], ["d", "D"], ["f", "F"], ["g", "G"], ["h", "HH"], ["j", "JH"], ["k", "K"], ["l", "L"], ["m", "M"], ["n", "N"], ["p", "P"], ["r", "R"], ["s", "S"], ["t", "T"], ["v", "V"], ["w", "W"], ["y", "Y"], ["z", "Z"], ["c", "K"], ["q", "K"], ["x", "K"]];
  function spelt(w, has = () => true) {
    const l = []; w = w.replace(/h$/, m => /[aeiou]h$/.test(w) ? "" : m).replace(/'/g, ""); for (let i = 0; i < w.length;) { const s = SOUNDS.find(q => w.startsWith(q[0], i)); if (!s) { i++; continue; } i += s[0].length; if (!l.length || l[l.length - 1] !== s[1]) l.push(s[1]); }
    let ways = [{ p: ["SIL"], c: 0 }]; for (const a of [...l.map(s => s.split(" ")), ["SIL"]]) ways = a.map((q, k) => ways.map(o => ({ p: [...o.p, q], c: o.c + k + (has(o.p[o.p.length - 1], q) ? 0 : 20) })).reduce((x, y) => y.c < x.c ? y : x)); return ways[0].p.slice(1, -1);
  }
  // What to read for what is written.
  const read = t => t.replace(/[\u2018\u2019]/g, "'").replace(/[\u201c\u201d]/g, "").replace(/\b(\d+) m\b/g, "$1 metres").replace(/\b[1-9]\d{3}\b/g, year).replace(/-/g, " ").replace(/\u2014/g, ", ");
  // `words` is each word's sounds, `units` each pair of sounds' takes: { c, at, n, k, off }, c a stretch of samples in `wave`.
  // `said` is sentences whose takes were chosen beforehand, by ear (make-voice.mjs).
  function make({ wave, words, units, unknown = spelt, said = {} }) {
    const get = (a, b) => units.get(a + " " + b), open = t => t.s || (t.s = edge(wave[t.c], t.at, t.n)), close = t => t.e || (t.e = t.n >= EDGE ? edge(wave[t.c], t.at + t.n - EDGE, EDGE) : edge(wave[t.c], t.at, t.n)), none = [{ c: -1, n: 1102, k: -9, off: 0, s: new Float32Array(BINS), e: new Float32Array(BINS) }];
    const knows = w => Object.prototype.hasOwnProperty.call(words, w), has = (a, b) => !!get(a, b);
    function phones(text) { const o = ["SIL"], add = w => { w = w.replace(/^'+|'+$/g, ""); if (w) o.push(...(knows(w) ? words[w] : w.endsWith("'s") ? [...unknown(w.slice(0, -2), has), "Z"] : unknown(w, has))); }; for (const [m] of text.toLowerCase().matchAll(/[a-z][a-z']*|\d+|[,.;:!?]/g)) if (/[a-z]/.test(m)) add(m); else if (/\d/.test(m)) number(m).forEach(add); else o.push("SIL"); o.push("SIL"); return o.filter((p, i) => p !== "SIL" || o[i - 1] !== "SIL"); }
    function choose(text) {
      if (Object.prototype.hasOwnProperty.call(said, text)) return said[text];
      const ph = phones(text), set = []; if (ph.length < 3) return [];
      for (let i = 0; i + 1 < ph.length; i++) set.push(get(ph[i], ph[i + 1]) || get(ph[i], "SIL") || get("SIL", ph[i + 1]) || none);
      let cost = Float64Array.from(set[0], t => WEIGHT * t.off); const back = [null];
      for (let i = 1; i < set.length; i++) { const A = set[i - 1], B = set[i], next = new Float64Array(B.length), from = new Uint32Array(B.length), E = A.map(close); for (let b = 0; b < B.length; b++) { const t = B[b], s = open(t); let best = Infinity, arg = 0; for (let a = 0; a < A.length; a++) { let v = cost[a]; if (v >= best) continue; if (!(A[a].c === t.c && t.c >= 0 && A[a].k + 1 === t.k)) { const e = E[a]; for (let q = 0; q < BINS; q++) { const d = e[q] - s[q]; v += d * d; } } if (v < best) { best = v; arg = a; } } next[b] = best + WEIGHT * t.off; from[b] = arg; } cost = next; back.push(from); }
      let j = 0; for (let i = 1; i < cost.length; i++) if (cost[i] < cost[j]) j = i; const pick = []; for (let i = set.length - 1; i >= 0; i--) { pick.push({ t: set[i][j], rest: i > 0 && ph[i] === "SIL" }); if (i) j = back[i][j]; } return pick.reverse();
    }
    function join(pick) {
      let len = 0; for (const p of pick) len += p.t.n + PAUSE; const out = new Float64Array(len); let o = 0;
      for (const { t, rest } of pick) { const x = wave[t.c], g = k => x ? x[t.at + k] : 0; if (rest) o += PAUSE; let from = 0; if (o >= FADE && t.n >= FADE + SLIDE) { let best = -Infinity; for (let s = 0; s < SLIDE; s++) { let d = 0; for (let k = 0; k < FADE; k++) d += out[o - FADE + k] * g(s + k); if (d > best) { best = d; from = s; } } } if (o >= FADE && t.n - from >= FADE) { for (let k = 0; k < FADE; k++) { const r = k / (FADE - 1); out[o - FADE + k] = out[o - FADE + k] * (1 - r) + g(from + k) * r; } from += FADE; } for (let k = from; k < t.n; k++) out[o++] = g(k); }
      return Int16Array.from(out.subarray(0, o), v => Math.max(-32768, Math.min(32767, Math.sign(v) * Math.round(Math.abs(v)))));
    }
    const speak = text => join(choose(text)), sentences = text => read(text).split(/(?<=[.?!])\s+/).filter(s => /[a-z]/i.test(s));
    return { knows, has, said, phones, choose, speak, sentences, RATE, REST };
  }
  // Four bits a sample (IMA ADPCM), which any page can read by itself.
  const STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767], MOVE = [-1, -1, -1, -1, 2, 4, 6, 8];
  function coder() { let v = 0, i = 0; const put = c => { const s = STEP[i]; let d = s >> 3; if (c & 4) d += s; if (c & 2) d += s >> 1; if (c & 1) d += s >> 2; v = Math.max(-32768, Math.min(32767, c & 8 ? v - d : v + d)); i = Math.max(0, Math.min(88, i + MOVE[c & 7])); return v; }; return { put, code(x) { let d = x - v, c = 0; if (d < 0) { c = 8; d = -d; } let s = STEP[i]; if (d >= s) { c |= 4; d -= s; } s >>= 1; if (d >= s) { c |= 2; d -= s; } s >>= 1; if (d >= s) c |= 1; put(c); return c; } }; }
  // Open what make-voice.mjs made: { words, usual: {pair: its usual length}, runs: "k|sounds|lengths" a line, said: {sentence: its pieces, "-" for a rest before}, sound: base64 }.
  function unpack(D) { const s = atob(D.sound), all = new Int16Array(s.length * 2), c = coder(); for (let i = 0; i < s.length; i++) { const b = s.charCodeAt(i); all[2 * i] = c.put(b & 15); all[2 * i + 1] = c.put(b >> 4); } const units = new Map(), list = []; let at = 0; D.runs.split("\n").forEach((l, q) => { const [k0, ph, ns] = l.split("|"), P = ph.split(" "), L = ns.split(" "); L.forEach((n, i) => { n = +n; const key = P[i] + " " + P[i + 1], u = D.usual[key]; if (!units.has(key)) units.set(key, []); const t = { c: 0, at, n, k: q * 1000 + i, off: Math.abs(n - u) / u }; units.get(key).push(t); list.push(t); at += n; }); }); const words = {}; for (const l of D.words.split("\n")) { const [w, ...p] = l.split(" "); words[w] = p; } const said = {}; for (const k in D.said || {}) said[k] = D.said[k].split(" ").map(r => ({ t: list[+r.replace("-", "")] || { c: -1, n: 1102 }, rest: r[0] === "-" })); return make({ wave: [all], words, units, said }); }
  const API = { make, unpack, coder, number, year, read, spelt, ONES, TENS, RATE, REST }; root.VOICE = API; if (typeof module !== "undefined") module.exports = API;
})(typeof window !== "undefined" ? window : globalThis);
