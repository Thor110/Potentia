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
  const BARS = [.5, 1, 1.5, 2, 3, 5, 8, 12, 20], TESTS = ["scope", "flat", "tunnel", "ball", "two", "corner", "switch"];
  const B = { ball, twice, bounces, coil, BARS, TESTS }; root.BENCH = B; if (typeof module !== "undefined") module.exports = B;
})(typeof window !== "undefined" ? window : globalThis);
