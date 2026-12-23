// The physics of the mirror designs, shared by the page (index.html) and the check (check.mjs).
(function (root) {
  "use strict";
  const K = {
    c: 299792458,        // m/s
    R: 6371000,          // m, the Earth's mean radius
    GM: 3.986004e14,     // m^3/s^2, the Earth
    spin: 7.292115e-5,   // rad/s, the Earth's rotation
    lambda: 550e-9,      // m, green light
    pupil: 0.004,        // m, the eye's pupil
    people: 8.2e9, year: 31557600,
    olapRock: 6600,      // km^3 to dig for OLAP's cities (OLAP.md, step 10)
    areal: 20            // kg/m^2, ASSUMED for an orbiting mirror with its frame
  };
  const M = { K };
  // Dots across the picture and the view's width, for a beam D wide refocused every L metres.
  M.dots = (D, L) => D * D / (1.22 * K.lambda * L);
  M.view = (D, L) => D * D / L / K.pupil;                          // radians, for one eye
  M.beamFor = (dots, L) => Math.sqrt(dots * 1.22 * K.lambda * L);  // metres
  // Surface error each 45-degree mirror may have, if errors are random (Marechal: lambda/14 in all).
  M.surface = n => K.lambda / 14 / Math.sqrt(n) / Math.SQRT2;

  M.ring = ({ laps = 1, D = 3.7, gap = 20, ref = 0.9999, tubes = 20 } = {}) => {
    const path = 2 * Math.PI * K.R, L = gap * 1000, chambers = 4 * Math.round(path / L / 4);
    return {
      laps, chambers, mirrors: 2 * chambers, delay: laps * path / K.c, light: ref ** (2 * chambers * laps),
      dots: M.dots(D, L), view: M.view(D, L), dip: L * L / 8 / K.R,
      rock: 9 * tubes * Math.PI / 4 * (D + 4) ** 2 * path / 1e9,
      years: K.people * 60 * laps / (9 * tubes) / K.year,
      surface: M.surface(2 * chambers * laps)
    };
  };
  M.square = ({ laps = 1, D = 225, lap = 1, ref = 0.9999 } = {}) => {
    const side = lap * K.c / 4, r = side / Math.SQRT2, w = Math.sqrt(K.GM / r ** 3);
    const area = Math.PI / 4 * D * D * Math.SQRT2;                  // the mirror is a tilted ellipse
    return {
      laps, side, radius: r, clear: side / 2 - K.R, day: 2 * Math.PI / w / 3600, delay: laps * lap,
      light: ref ** (4 * laps), dots: M.dots(D, side), view: M.view(D, side),
      long: D * Math.SQRT2, area, mass: area * K.areal, hollow: D * D / 8 / side,
      dot: 1.22 * K.lambda / D,                                    // radians, one dot of the picture
      lead: w * r * side / K.c,                                    // how far a mirror moves while light crosses a side
      bow: w * side * side / 4 / K.c,                              // how far the light bows from a straight side
      surface: M.surface(4 * laps),
      fade: Math.log(100) / -Math.log(ref) / 4 * lap / 3600         // hours until held light falls to 1%
    };
  };
  // The Mirror Box: a square whose mirrors hang over fixed places on the Earth, and boxes on the ground
  // that reach it through telescopes. Each box uses a tile of the loop's picture.
  M.earth = ({ laps = 1, D = 200, ground = 39, ref = 0.98, lambda = K.lambda, air = 0.8 } = {}) => {
    const day = 2 * Math.PI / K.spin, r = Math.cbrt(K.GM * (day / 2 / Math.PI) ** 2), side = r * Math.SQRT2;
    const up = r - 6378137, lap = 4 * side / K.c, leg = 2 * up / K.c, k = 1.22 * lambda;
    const loopDots = D * D / k / side, dots = Math.min(ground * D / k / up, loopDots);
    const s = M.square({ laps, D, lap, ref });
    return Object.assign(s, {
      lap, leg, up, delay: laps * lap + leg, loopDots, dots,
      boxes: Math.max(1, Math.floor(loopDots / dots + 0.05) ** 2), // tiles that fit side by side
      view: dots * k / K.pupil,
      light: ref ** (4 * laps + 6) * air * air,                    // 6 more mirrors ASSUMED in the box's own optics
      gyro: 4 * side * side * K.spin / K.c ** 2,
      fall: 9.81 / 2 * (laps * lap + leg) ** 2
    });
  };
  // Light on one dot of the picture, in photons a second, from a scene lit at `lux` (half reflected).
  M.photons = (lux = 50000, light = 1) =>
    lux * 0.5 / Math.PI / 683 * (1.22 * K.lambda) ** 2 * (Math.PI / 4) ** 2 * light / (6.626e-34 * K.c / K.lambda);
  // The time between light sent both ways round the Equator.
  M.gyro = () => { const t = 4 * Math.PI * K.R ** 2 * K.spin / K.c ** 2; return { t, waves: t * K.c / K.lambda }; };
  // Pressure at which air scatters 1% of green light in a lap (85 km scattering length at sea level).
  M.air = () => 0.01 * 85000 / (2 * Math.PI * K.R) * 101325;
  root.MIRROR = M;
})(typeof window !== "undefined" ? window : globalThis);
