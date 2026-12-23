// The real Earth as a picture on a ball: by day, with its cities lit by night, or coloured by how hard it is to build on.
(function (root) {
  "use strict";
  const E = root.EARTHDATA, W = 2048, H = 1024, pics = {};
  for (const k of ["day", "night"]) { const i = new Image(); i.onload = () => { const c = document.createElement("canvas"); c.width = W; c.height = H; const g = c.getContext("2d"); g.drawImage(i, 0, 0); pics[k] = g.getImageData(0, 0, W, H).data; }; i.src = E[k]; }
  const RAMP = [[1, 24, 52, 84], [3, 60, 112, 150], [5, 130, 170, 180], [7, 214, 178, 120], [10, 214, 96, 70]];                       // hardness, colour
  const colour = h => { let i = 1; while (i < RAMP.length - 1 && h > RAMP[i][0]) i++; const a = RAMP[i - 1], b = RAMP[i], k = Math.max(0, Math.min(1, (h - a[0]) / (b[0] - a[0]))); return [1, 2, 3].map(j => a[j] + (b[j] - a[j]) * k); };
  const hard = () => { const d = new Uint8ClampedArray(W * H * 4 / 16), w = W / 4, h = H / 4; for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { const la = (.5 - (y + .5) / h) * Math.PI, lo = ((x + .5) / w - .5) * 2 * Math.PI, g = root.GROUND.at([Math.cos(la) * Math.cos(lo), Math.cos(la) * Math.sin(lo), Math.sin(la)]), c = colour(g.hard), i = (y * w + x) * 4; d.set([...c.map(v => g.land < .5 ? v * .72 : v), 255], i); } return d; };
  const c = document.createElement("canvas"), g = c.getContext("2d");
  // view: from a point on the ball to [right, up, towards you]. lights: 0 to 1.
  function draw(to, cx, r, view, { alpha = 1, mode = "picture", lights = 1 } = {}) {
    if (mode === "hard") pics.hard = pics.hard || hard(); const day = mode === "hard" ? pics.hard : pics.day; if (!day || r < 1 || alpha <= 0) return false;
    const w = mode === "hard" ? W / 4 : W, h = w / 2, night = mode === "hard" ? null : pics.night, n = Math.max(24, Math.min(420, Math.round(r * 2))); if (c.width !== n) c.width = c.height = n;
    const [a, b, d] = [view([1, 0, 0]), view([0, 1, 0]), view([0, 0, 1])], im = g.createImageData(n, n), o = im.data, S = [-.52, .42, .744];
    for (let j = 0; j < n; j++) { const y = 1 - (j + .5) * 2 / n; for (let i = 0; i < n; i++) { const x = (i + .5) * 2 / n - 1, q = x * x + y * y; if (q > 1) continue; const z = Math.sqrt(1 - q);
      const X = a[0] * x + a[1] * y + a[2] * z, Y = b[0] * x + b[1] * y + b[2] * z, Z = d[0] * x + d[1] * y + d[2] * z, u = Math.min(w - 1, (Math.atan2(Y, X) / (2 * Math.PI) + .5) * w | 0), v = Math.min(h - 1, (.5 - Math.asin(Z > 1 ? 1 : Z < -1 ? -1 : Z) / Math.PI) * h | 0), k = (v * w + u) * 4, p = (j * n + i) * 4;
      const sun = Math.max(0, Math.min(1, (S[0] * x + S[1] * y + S[2] * z + .12) * 1.5)), l = mode === "hard" ? .55 + .45 * z : .1 + .9 * sun, dark = night ? (1 - sun) * lights : 0;
      for (let e = 0; e < 3; e++) o[p + e] = day[k + e] * l + (night ? night[k + e] * dark : 0); o[p + 3] = 255 * Math.min(1, (1 - Math.sqrt(q)) * n / 2); } }
    g.putImageData(im, 0, 0); to.globalAlpha = alpha; to.imageSmoothingEnabled = true; to.drawImage(c, cx - r, cx - r, r * 2, r * 2); to.globalAlpha = 1; return true;
  }
  root.PICTURE = { draw, colour, RAMP };
})(window);
