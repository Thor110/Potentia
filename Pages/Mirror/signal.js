// The signal: how much of the loop's light arrives, how far away, and what picture it makes. No page, no drawing.
(function (root) {
  "use strict";
  const c = 299792458, h = 6.62607e-34, lambda = 550e-9, YEAR = 365.25 * 86400, LY = c * YEAR, AU = 1.495979e11, SUN = 1361;
  const OWN = root.LINK.spec().power;                       // the light in one tube, unboosted: 3.4 millionths of a watt
  const KEEP = .5, SPECKS = 10;                             // ASSUMED: half is lost in the mirrors; a dot needs ten specks to be a shade of grey
  const speck = h * c / lambda, disc = d => Math.PI / 4 * d * d;
  // One sending mirror, one receiving dish, `L` metres apart: the share of the light sent that is caught.
  const caught = (send, dish, L) => Math.min(1, disc(send) * disc(dish) / (lambda * L) ** 2);
  // Sent in every direction at once instead.
  const spread = (dish, L) => Math.min(1, disc(dish) / (4 * Math.PI * L * L));
  // Sunlight that gets into the picture: the Sun is right beside the Earth as seen from out there. A signal in one pure
  // colour can be told apart from it (a filter that lets through one part in 10^8); the loop's own light is every colour.
  const glare = (dish, L, pure) => {
    const all = SUN * .45 * (AU / L) ** 2 * disc(dish) * KEEP / speck, dot = lambda / dish, off = Math.min(1, AU / L);
    return all * Math.min(1, (dot / off) ** 3 + .1 * dot * dot) * (pure ? 1e-8 : 1);
  };
  // What arrives. `watts` above OWN means the light has been boosted, and made one pure colour on the way out.
  function arrive({ watts = OWN, send = 100, dish = 40, L, every = false }) {
    const sent = watts / speck, s = sent * KEEP * (every ? spread(dish, L) : caught(send, dish, L)), b = glare(dish, L, watts > OWN * 1.001);
    return { specks: s, glare: b, dots: s * s / (SPECKS * (s + b)), wide: every ? Infinity : Math.max(send, 1.03 * lambda * L / send), years: L / LY };
  }
  // The power for so many dots a second.
  function needs(dots, o) { let a = 1e-12, b = 1e40; for (let i = 0; i < 200; i++) { const m = Math.sqrt(a * b); if (arrive({ ...o, watts: m }).dots < dots) a = m; else b = m; } return b; }
  // Light sent to a flat mirror `L` away and back again. How wide must that mirror be?
  function back({ watts, send = 100, dish = 100, L, dots = 1e5 }) {
    const want = dots * SPECKS / (watts / speck * KEEP), x = Math.sqrt(want * (lambda * L) ** 4 / disc(send) / disc(dish));
    return Math.sqrt(x * 4 / Math.PI);
  }
  // Without any signal: a curved mirror `L` away, looking at the Earth by daylight, to make out something `size` metres wide.
  const daylight = (size, L) => 1.22 * lambda * L / size;
  // A picture 8 dots by 5: how fine, and how many a second, for so many dots a second.
  function picture(dots) {
    const grid = n => ({ w: Math.max(2, Math.round(Math.sqrt(n * 1.6))), h: Math.max(2, Math.round(Math.sqrt(n / 1.6))) });
    if (dots >= 1e4) return { ...grid(Math.min(dots / 10, 256000)), every: .1 };
    return { ...grid(1000), every: 1000 / dots };
  }
  root.SIGNAL = { c, LY, AU, OWN, SUNLIGHT: SUN * Math.PI * 6371000 ** 2, YEAR, LIGHTHOUR: c * 3600, lambda, speck, arrive, needs, back, daylight, picture, caught };
})(typeof window !== "undefined" ? window : globalThis);
