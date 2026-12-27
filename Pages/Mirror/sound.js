// What the place sounds like. Nothing here is a recording, and nothing is put on to go with a mood.
//   `sense` measures the place where you are: how much sky, how far the walls are, what they are made of, what is under your feet.
//   `make` turns that into sound. Wind needs sky or height. A gap sings at the note its own width gives it. The hum is as strong as the cable round you.
//   There are birds only where there is sky to fly in, and drips only where there is not. A thud is something really being put down, near you, now.
(function (root) {
  "use strict";
  const S = root.STREET || require("./street.js"), { N, H, NC, HC, w } = S, AIR = 343, clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));
  // How far you could reach in one direction before something stops you, up to `most` metres, and what it was: 0 nothing, 1 the ground or the old town, 2 something made since.
  function ray(T, x, y, z, dx, dy, dz, year, most = 30) { for (let d = .5; d < most; d += .5) { const a = x + dx * d, b = y + dy * d, c = z + dz * d; if (b >= H) return [most, 0]; if (T.solid(a, b, c, year)) { const j = w(Math.floor(a)) + N * (w(Math.floor(c)) + N * Math.floor(b)); return [d, b < 0 || !(T.born[j] > 0) ? 1 : 2]; } } return [most, 0]; }
  function sense(T, me, year, L) {
    const y = me.y + 1.5, R = []; for (let i = 0; i < 16; i++) { const a = i * Math.PI / 8; R.push(ray(T, me.x, y, me.z, Math.sin(a), 0, Math.cos(a), year)); } const up = ray(T, me.x, y, me.z, 0, 1, 0, year), lean = [0, 1, 2, 3].map(i => ray(T, me.x, y, me.z, Math.sin(i * Math.PI / 2) * .7, .7, Math.cos(i * Math.PI / 2) * .7, year));
    let gap = 60; for (let i = 0; i < 8; i++) gap = Math.min(gap, R[i][0] + R[i + 8][0]); const hits = [...R, up, ...lean], i = me.y > H - 3 ? -1 : 2 * ((Math.floor(w(me.x)) >> 1) + NC * ((Math.floor(w(me.z)) >> 1) + NC * Math.min(HC - 1, Math.floor(me.y + 1) >> 1))), g = T.land(me.x, me.z), under = me.y > g + .5 ? 2 : T.wet(me.x, me.z) ? 3 : 1;
    return { sky: i < 0 || !L ? 1 : L[i] / 255, lamp: i < 0 || !L ? 0 : L[i + 1] / 255, wide: R.reduce((a, r) => a + r[0], 0) / 16, gap, roof: up[1] ? up[0] : 99, made: hits.filter(h => h[1] === 2).length / hits.length, high: Math.max(0, me.y - g), under };
  }
  // How loud each thing should be there, 0 to 1. `still` is time stopped: then only what the walls hear is left.
  function levels(q, still = false) {
    const open = clamp(q.sky), shut = clamp(1 - q.wide / 16) * .6 + (q.roof < 30 ? .4 : 0), blow = clamp(.12 + .5 * open + .5 * clamp(q.high / 25)) * (1 - .55 * shut), hum = clamp(.75 * q.made + .3 * q.lamp);
    return { wind: still ? 0 : blow, dull: 180 + 1100 * open + 500 * clamp(q.high / 30), sing: still || q.gap > 7 ? 0 : (1 - q.gap / 7) * clamp(.15 + blow) * .5, note: AIR / 2 / clamp(q.gap, .8, 7), hum: still ? .12 * hum : hum, birds: still || q.sky < .3 ? 0 : clamp((q.sky - .3) * 1.4) * (1 - q.made), drip: still ? 0 : clamp(.5 - q.sky) * 2 * (q.roof < 30 ? 1 : 0), echo: clamp(shut) };
  }
  function make(ctx, out, seed = 1) {
    let r = seed >>> 0; const rnd = () => (r = Math.imul(r, 1664525) + 1013904223 >>> 0) / 4294967296, rate = ctx.sampleRate, node = (k, o = {}) => { const n = ctx["create" + k](); for (const p in o) if (n[p] instanceof AudioParam) n[p].value = o[p]; else n[p] = o[p]; return n; }, wire = (...l) => { l.reduce((a, b) => (a.connect(b), b)); return l[0]; }, to = (p, v, t = .6) => p.setTargetAtTime(v, ctx.currentTime, t);
    const hiss = ctx.createBuffer(1, rate * 6, rate); { const d = hiss.getChannelData(0); for (let i = 0; i < d.length; i++) d[i] = rnd() * 2 - 1; const m = rate / 4 | 0; for (let i = 0; i < m; i++) { const u = i / m; d[i] = d[i] * Math.sqrt(u) + d[d.length - m + i] * Math.sqrt(1 - u); } }
    const all = node("Gain", { gain: 0 }), room = node("Convolver"), wet = node("Gain", { gain: 0 }), tail = ctx.createBuffer(2, rate * 2.2 | 0, rate); for (let c = 0; c < 2; c++) { const d = tail.getChannelData(c); let last = 0; for (let i = 0; i < d.length; i++) { const u = i / d.length; last += ((rnd() * 2 - 1) - last) * (.6 - .5 * u); d[i] = last * Math.exp(-u * 6.5); } } room.buffer = tail; all.connect(out); wire(all, room, wet, out);
    const noise = () => { const n = node("BufferSource", { buffer: hiss, loop: true }); n.start(0, rnd() * 4); return n; };
    const low = node("BiquadFilter", { type: "lowpass", frequency: 400, Q: .4 }), wind = node("Gain", { gain: 0 }), gust = node("Gain", { gain: .7 }); wire(noise(), low, gust, wind, all); for (const [f, a] of [[.07, .22], [.173, .12]]) { const o = node("Oscillator", { frequency: f }), g = node("Gain", { gain: a }); wire(o, g, gust.gain); o.start(); }
    const sing = [1, 2].map(k => { const f = node("BiquadFilter", { type: "bandpass", frequency: 100 * k, Q: 22 }), g = node("Gain", { gain: 0 }); wire(noise(), f, g, all); return { f, g, k }; });
    const hum = node("Gain", { gain: 0 }), warm = node("BiquadFilter", { type: "lowpass", frequency: 420 }); for (const [f, a, t] of [[50, .5, "sine"], [100, .4, "sine"], [100.31, .3, "sine"], [150.2, .1, "triangle"], [200.13, .07, "sine"]]) { const o = node("Oscillator", { type: t, frequency: f }), g = node("Gain", { gain: a }); wire(o, g, warm); o.start(); } wire(warm, hum, all);
    // A short sound somewhere: `pan` from -1, your left, to 1.
    const at = (pan, g, from) => { const p = node("StereoPanner", { pan: clamp(pan, -1, 1) }), v = node("Gain", { gain: 0 }); wire(v, p, all); v.gain.setValueAtTime(0, from); return { v, peak: g }; };
    const puff = (f, q, len, g, pan = 0, when = ctx.currentTime, type = "bandpass") => { const n = node("BufferSource", { buffer: hiss }), b = node("BiquadFilter", { type, frequency: f, Q: q }), { v } = at(pan, g, when); wire(n, b, v); v.gain.linearRampToValueAtTime(g, when + .004); v.gain.exponentialRampToValueAtTime(1e-4, when + len); n.start(when, rnd() * 5, len + .05); };
    const tone = (f0, f1, len, g, pan = 0, when = ctx.currentTime, type = "sine", rise = .006) => { const o = node("Oscillator", { type }), { v } = at(pan, g, when); o.frequency.setValueAtTime(f0, when); o.frequency.exponentialRampToValueAtTime(f1, when + len); wire(o, v); v.gain.linearRampToValueAtTime(g, when + rise); v.gain.exponentialRampToValueAtTime(1e-4, when + len); o.start(when); o.stop(when + len + .05); };
    let l = null, bird = 1, drip = 1;
    return {
      get levels() { return l; },
      // Called a few times a second with the place, and how long it has been.
      place(q, still, dt, loud = 1) { l = levels(q, still); to(all.gain, loud, .35); to(wind.gain, l.wind * .5, still ? .15 : .8); to(low.frequency, l.dull, .8); for (const s of sing) { to(s.g.gain, l.sing * (s.k === 1 ? 2.2 : .8), .5); to(s.f.frequency, l.note * s.k, .3); } to(hum.gain, l.hum * .16, still ? .4 : .8); to(wet.gain, .08 + .75 * l.echo, .5);
        if (l.birds > 0 && (bird -= dt * l.birds) < 0) { bird = 1 + 5 * rnd(); const f = 2400 + 2400 * rnd(), n = 2 + Math.floor(rnd() * 5), p = rnd() * 2 - 1, g = .012 + .03 * rnd() * l.birds, up = .8 + .5 * rnd(); for (let i = 0; i < n; i++) tone(f * (1 + .1 * rnd()), f * up, .06 + .07 * rnd(), g, p, ctx.currentTime + .02 + i * (.1 + .05 * rnd())); }
        if (l.drip > 0 && (drip -= dt * l.drip) < 0) { drip = 2 + 9 * rnd(); const f = 900 + 1300 * rnd(); tone(f, f * 1.7, .09, .02 + .03 * rnd(), rnd() * 2 - 1); } },
      // A foot on stone or grass (1), on something made (2), or in water (3).
      step(under, g = 1, pan = 0) { const v = .8 + .4 * rnd(); if (under === 2) { tone(130 * v, 70, .11, .16 * g, pan); puff(700 * v, 1.2, .05, .13 * g, pan); } else if (under === 3) puff(900 * v, .8, .2, .16 * g, pan); else { puff(380 * v, .8, .09, .28 * g, pan); puff(1900 * v, .7, .04, .05 * g, pan, ctx.currentTime + .03); } },
      // Something put down, or coming down, `d` metres away. `big` is how many cubic metres.
      thud(d, big, pan, down = false) { const g = clamp(.5 / (1 + d / 5)) * clamp(.35 + big / 60), t = ctx.currentTime + d / AIR; tone(down ? 90 : 120, 38, down ? .7 : .28, g, pan, t); puff(down ? 260 : 520, .6, down ? .9 : .16, g * .7, pan, t, "lowpass"); if (down) for (let i = 0; i < 4; i++) puff(500 + 900 * rnd(), 1, .12, g * .3, pan, t + .15 + .6 * rnd()); },
      // Two people having a word: the tune of talk, with no words in it.
      word(high, g, pan) { const o = node("Oscillator", { type: "sawtooth", frequency: high }), a = node("BiquadFilter", { type: "bandpass", frequency: 400 + 350 * rnd(), Q: 5 }), b = node("BiquadFilter", { type: "bandpass", frequency: 1100 + 900 * rnd(), Q: 7 }), t = ctx.currentTime, len = .1 + .13 * rnd(), { v } = at(pan, g, t); o.connect(a); o.connect(b); a.connect(v); b.connect(v); o.frequency.linearRampToValueAtTime(high * (.85 + .25 * rnd()), t + len); v.gain.linearRampToValueAtTime(g, t + .03); v.gain.linearRampToValueAtTime(0, t + len); o.start(t); o.stop(t + len + .02); },
      hush() { to(all.gain, 0, .12); to(wet.gain, 0, .3); }
    };
  }
  root.SOUND = { sense, levels, make, ray }; if (typeof module !== "undefined") module.exports = root.SOUND;
})(typeof window !== "undefined" ? window : globalThis);
