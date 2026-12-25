// The bench: what a real test at home ought to show. No page and no drawing. Lengths in millimetres.
(function (root) {
  "use strict";
  // A shiny ball makes a small picture just behind its skin, a quarter of its own width in. A microscope that can make out
  // `fine` on that picture makes out fine * distance / (width / 4) on the real thing.
  const ball = (fine, wide, far) => fine * far / (wide / 4);
  const twice = (fine, wide, gap, far) => ball(ball(fine, wide, gap), wide, far);      // a ball seen in a ball of the same size
  const bounces = (keep, left = .1) => Math.log(left) / Math.log(keep);                // mirrors in a row until that much light is left
  // Glass fibre, wound up: ordinary telephone fibre, 0.25 mm across its coat. Light goes at c / 1.468 in it.
  const SLOW = 299792458 / 1.468, coil = seconds => { const m = SLOW * seconds; return { km: m / 1000, m3: m * .25e-3 ** 2, tonnes: m * Math.PI / 4 * .125e-3 ** 2 * 2200 / 1000 }; };
  // One ring of `n` flat mirrors, each `size` wide, `side` apart from the next. Every mirror faces the middle.
  function ring(n, size, side, keep = .9) {
    const wide = size * Math.sin(Math.PI / n), path = n * side, slip = wide / 2 / (2 * (path - side / 2));   // how far out one mirror may be before the view slides off
    return { wide, path, left: keep ** n, degrees: slip * 180 / Math.PI, edge: slip * size, turn: 360 / n, across: side / Math.sin(Math.PI / n), ns: path / 299.792458 };
  }
  // A mirror made of little squares, `k` by `k`: how many a ring takes, and how far one that leans moves its piece of the picture.
  const TILE = 5, TILES = 600, block = (k, n) => ({ size: k * TILE, each: k * k, all: k * k * n, rings: Math.floor(TILES / (k * k * n)) }), lean = (degrees, far) => 2 * degrees * Math.PI / 180 * far;
  const dome = (across, tall) => (across / 2) ** 2 / tall + tall;             // a dome is a slice of this wide a ball
  const BARS = [.5, 1, 1.5, 2, 3, 5, 8, 12, 20], TESTS = ["corners", "ring", "scope", "flat", "tunnel", "ball", "two", "corner", "switch"];
  const B = { TILE, TILES, block, lean, ring, dome, ball, twice, bounces, coil, BARS, TESTS }; root.BENCH = B; if (typeof module !== "undefined") module.exports = B;
})(typeof window !== "undefined" ? window : globalThis);
