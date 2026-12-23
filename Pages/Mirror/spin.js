// A globe you can turn any way you like. It spins by itself; drag it and it goes where you put it; leave it alone
// for a few seconds and it eases back to its usual spin. A small button in the corner stops and starts the spin.
(function (root) {
  "use strict";
  const mul = (a, b) => [a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3], a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2], a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1], a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0]];
  const unit = q => { const l = Math.hypot(...q); return q.map(x => x / l); };
  root.spinGlobe = (canvas, { period = 88, tilt = .42, start = 0, wait = 3000, ease = 1400 } = {}) => {
    let angle = start, held = [1, 0, 0, 0], from = null, touched = -1e9, last = 0, m, drag = null;
    let on = !matchMedia("(prefers-reduced-motion: reduce)").matches;
    const box = document.createElement("div"), b = document.createElement("button");
    box.style.cssText = "position:relative"; canvas.replaceWith(box); box.append(canvas, b);
    b.type = "button"; b.textContent = "⟳"; b.id = canvas.id + "-spin";
    b.style.cssText = "position:absolute;top:4px;right:4px;width:32px;height:32px;min-width:0;min-height:0;margin:0;padding:0;border:1px solid #66667a;border-radius:50%;font:18px/1 sans-serif;cursor:pointer";
    const show = () => { b.setAttribute("aria-pressed", on); b.setAttribute("aria-label", "Spin the planet"); b.title = on ? "Spinning: press to stop" : "Stopped: press to spin"; b.style.background = on ? "#6db4f2" : "#0a0a0f"; b.style.color = on ? "#0a0a0f" : "#e8e5e0"; };
    b.onclick = () => { on = !on; touched = -1e9; from = null; show(); }; show();
    const turn = (dx, dy) => { const a = dx / 2, c = dy / 2; held = unit(mul(mul([Math.cos(c), Math.sin(c), 0, 0], [Math.cos(a), 0, Math.sin(a), 0]), held)); from = null; touched = performance.now(); };
    const inside = (x, y) => { const r = canvas.getBoundingClientRect(); return Math.hypot(x - r.left - r.width / 2, y - r.top - r.height / 2) < r.width * .47; };
    canvas.style.cursor = "grab"; canvas.style.touchAction = "auto"; canvas.tabIndex = 0;
    canvas.addEventListener("touchstart", e => { if (e.touches.length === 1 && inside(e.touches[0].clientX, e.touches[0].clientY)) e.preventDefault(); }, { passive: false });
    canvas.addEventListener("pointerdown", e => { if (!inside(e.clientX, e.clientY)) return; drag = [e.clientX, e.clientY]; canvas.setPointerCapture(e.pointerId); canvas.style.cursor = "grabbing"; turn(0, 0); });
    canvas.addEventListener("pointermove", e => { if (!drag) return; const k = 2.3 / canvas.clientWidth; turn((e.clientX - drag[0]) * k, (e.clientY - drag[1]) * k); drag = [e.clientX, e.clientY]; });
    for (const x of ["pointerup", "pointercancel"]) canvas.addEventListener(x, () => { if (drag) touched = performance.now(); drag = null; canvas.style.cursor = "grab"; });
    canvas.addEventListener("keydown", e => { const k = { ArrowLeft: [-.12, 0], ArrowRight: [.12, 0], ArrowUp: [0, -.12], ArrowDown: [0, .12] }[e.key]; if (k) { e.preventDefault(); turn(...k); } });
    // Call once a frame. Gives a function from a point on the ball to [right, up, towards you].
    return now => {
      const dt = Math.min(100, now - last); last = now;
      const idle = now - touched;
      if (on && !drag && idle > wait) {
        angle += dt / 1000 / period * 2 * Math.PI;
        if (Math.abs(held[0]) < .999999 || from) {
          from = from || { q: held[0] < 0 ? held.map(x => -x) : held, t: now };
          const k = Math.min(1, (now - from.t) / ease), s = k * k * (3 - 2 * k);
          held = unit(from.q.map((x, i) => x * (1 - s) + (i ? 0 : s))); if (k === 1) { held = [1, 0, 0, 0]; from = null; }
        }
      }
      const c = Math.cos(angle), s = Math.sin(angle), ct = Math.cos(tilt), st = Math.sin(tilt), [w, x, y, z] = held;
      const base = [[c, -s, 0], [s * st, c * st, ct], [-s * ct, -c * ct, st]];
      const h = [[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)], [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)], [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]];
      m = h.map(r => [0, 1, 2].map(j => r[0] * base[0][j] + r[1] * base[1][j] + r[2] * base[2][j]));
      return v => m.map(r => r[0] * v[0] + r[1] * v[1] + r[2] * v[2]);
    };
  };
})(window);
