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
  // How far back tied-together paths can reach. `hop` is the distance light travels per reflection.
  M.reach = (ref, hop) => Math.log(100) / -Math.log(ref) * hop / K.c;    // s, until 1% of the light is left
  // Tie `sets` of four mirrors together at one box's quality: each set lends all its picture's tiles.
  M.tie = (sets, ref = 0.99999) => {
    const e = M.earth(), laps = sets * e.boxes;
    return { laps, past: laps * e.lap, light: ref ** (4 * laps), mirrors: 4 * sets, mass: 4 * sets * e.mass };
  };
  // The most sets one orbit can hold, with neighbouring mirrors `gap` metres apart.
  M.sets = gap => Math.floor(2 * Math.PI * M.earth().radius / gap / 4);
  // Light held by one layer of tubes under the whole surface, side by side at `spacing` metres.
  M.layer = spacing => 4 * Math.PI * K.R ** 2 / spacing / K.c;
  // The worldwide plan: one pool of mirror sets, shared by one Great Box and many small stations.
  // A set's picture is cut into square windows, with 2 dots left dark between them so they don't mix.
  M.windows = dots => { const n = Math.round(M.earth().loopDots); return Math.floor(n / (dots + 2)) ** 2; };
  M.laps = past => Math.max(1, Math.round(past / M.earth().lap));
  M.need = (dots, past) => M.laps(past) / M.windows(dots);                 // sets for one station
  M.scope = dots => dots * 1.22 * K.lambda * M.earth().up / 200;           // its ground telescopes, m
  M.kept = (past, ref = 0.99999) => ref ** (4 * M.laps(past));             // light left after the loops
  M.plan = ({ sets = 900, great = 3600, picture = 2, spot = 100 } = {}) => {
    const use = { great: M.need(325, great), picture: picture * M.need(32, 86400), spot: spot * M.need(1, 86400) };
    const left = sets - use.great - use.picture - use.spot;
    return { use, left, live: Math.max(0, Math.floor(left * M.windows(32))), mirrors: 4 * sets, mass: 4 * sets * M.earth().mass };
  };
  // Chains with cameras: a camera and screen renew the light, so only room limits how far back. Seconds.
  M.room = (sets, dots) => sets * M.windows(dots) * M.earth().lap;
  // Four mirrors round the Sun, on the Earth's orbit.
  M.sun = (ref = 0.99999) => {
    const au = 1.495978707e11, side = au * Math.SQRT2;
    return { side, lap: 4 * side / K.c, reach: M.reach(ref, side), beam: d => M.beamFor(d, side), lead: 29780 * side / K.c };
  };
  // Years to lift a number of sets, if lifting starts at `start` tonnes a year and grows by `grow` a year.
  M.lift = (sets, start = 1000, grow = 0.1) => Math.log(1 + sets * 4 * M.earth().mass / 1000 * Math.log(1 + grow) / start) / Math.log(1 + grow);
  M.horizon = h => Math.sqrt(2 * K.R * h);                                  // m, from a height h
  // The Long Loop: one path covering the planet in lanes `lane` metres apart, in layers as far apart.
  M.height = (past, lane = 50) => Math.cbrt(K.R ** 3 + 3 * past * K.c * lane * lane / 4 / Math.PI) - K.R; // m of layers to hold `past` s
  M.holds = (kg, perMetre = 1000) => kg / perMetre / K.c;   // s of light, if `kg` is made into tube (1 t/m ASSUMED)
  // A mirror sailing away at a fraction b of light speed: how much of your past it shows after t years,
  // and how fast that past seems to run.
  M.sail = (b, t) => { const rate = (1 - b) / (1 + b); return { rate, back: t * (1 - rate) }; };
  // Our own old light, turned round by a black hole of `suns` solar masses `ly` light-years away, collected by
  // a mirror as wide as the Earth. Photons a second, generously (one impact parameter squared per steradian).
  M.retro = (ly, suns) => {
    const d = ly * K.c * K.year, b = 3 * Math.sqrt(3) * 1476.6 * suns, watts = 0.3 * 1361 * Math.PI * K.R ** 2 / Math.PI;
    return watts / d ** 2 * b ** 2 / d ** 2 * Math.PI * K.R ** 2 / (6.626e-34 * K.c / K.lambda);
  };
  M.tube = past => past * K.c;            // metres of path to hold `past` seconds
  // Light on one dot of the picture, in photons a second, from a scene lit at `lux` (half reflected).
  M.photons = (lux = 50000, light = 1) =>
    lux * 0.5 / Math.PI / 683 * (1.22 * K.lambda) ** 2 * (Math.PI / 4) ** 2 * light / (6.626e-34 * K.c / K.lambda);
  // The time between light sent both ways round the Equator.
  M.gyro = () => { const t = 4 * Math.PI * K.R ** 2 * K.spin / K.c ** 2; return { t, waves: t * K.c / K.lambda }; };
  // Pressure at which air scatters 1% of green light in a lap (85 km scattering length at sea level).
  M.air = () => 0.01 * 85000 / (2 * Math.PI * K.R) * 101325;
  root.MIRROR = M;
})(typeof window !== "undefined" ? window : globalThis);
