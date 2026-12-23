// Draws the walkable link at true size. Give it the world from walk.js; it draws any moment from any place.
(function (root) {
  "use strict";
  const X0 = -.84, Y0 = 2.68, CY = 2.43, R = 3.85, TUBE = 2.35, UP = 9.6;                       // from the cross-section on link.html
  const mul = (a, b) => { const o = new Float32Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k]; return o; };
  const lens = (fov, asp, n = .06, f = 700) => { const t = 1 / Math.tan(fov / 2); return new Float32Array([t / asp, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0]); };
  // yaw 0 looks along +z; turning right raises yaw when seen from inside (x is to the left of +z, so right is -x).
  const look = (x, y, z, yaw, pitch) => {
    const cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch), f = [sy * cp, sp, cy * cp], r = [-cy, 0, sy], u = [-sy * sp, cp, -cy * sp];
    return new Float32Array([r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0, -(r[0] * x + r[2] * z), -(u[0] * x + u[1] * y + u[2] * z), f[0] * x + f[1] * y + f[2] * z, 1]);
  };
  const hex = h => [1, 3, 5].map(i => parseInt(h.substr(i, 2), 16) / 255);
  const VS = `#version 300 es
in vec3 p;in vec3 n;in vec4 c;in vec2 u;uniform mat4 vp,m;out vec3 w,N;out vec4 C;out vec2 U;
void main(){vec4 q=m*vec4(p,1.);w=q.xyz;N=mat3(m)*n;C=c;U=u;gl_Position=vp*q;}`;
  const FS = `#version 300 es
precision highp float;in vec3 w,N;in vec4 C;in vec2 U;out vec4 o;uniform vec3 eye,tint;uniform vec4 col;uniform float glow,past,tex,dim,time;uniform sampler2D s;
float line(vec2 q){vec2 f=abs(fract(q-.5)-.5)/fwidth(q);return 1.-min(min(f.x,f.y),1.);}
void main(){vec4 c=C*col;vec3 n=normalize(N),v=eye-w;float d=length(v);if(dot(n,v)<0.)n=-n;
if(tex>.5){vec4 t=texture(s,U);c=vec4(t.rgb*dim,1.);}
else if(glow<.5){
 vec3 L;float far;if(w.z<0.){L=vec3(2.2,5.1,floor(w.z/8.)*8.+4.);far=26.;}else if(w.x>10.15){L=vec3(12.3,3.1,6.5);far=16.;}else if(w.z>14.15){L=vec3(8.,3.2,17.);far=18.;}else{L=vec3(7.6,9.,6.5);far=110.;}
 vec3 l=L-w;float e=dot(l,l);float k=max(dot(n,normalize(l)),0.)*far/(far*.55+e)*1.5;
 if(C.a<.9){vec3 a=abs(n);vec2 q=a.y>.6?w.xz:a.x>.6?w.zy:w.xy;c.rgb*=1.-.28*line(q)*clamp(1.-d/30.,0.,1.);}
 k+=.12*max(dot(n,v/d),0.)*clamp(1.-d/14.,0.,1.);c.rgb*=(.3+.12*n.y+k);c.a=1.*col.a;}
c.rgb*=tint;float g=dot(c.rgb,vec3(.3,.6,.1));c.rgb=mix(c.rgb,mix(vec3(g),c.rgb,.45)*vec3(.82,1.,1.22),past);
c.rgb=mix(vec3(.02,.02,.035),c.rgb,exp(-d*(w.z<0.?.012:.004)));o=c;}`;
  function sheet() {                                                                              // a pile of triangles
    const a = [], S = { a, tri: (p, q, r, c, k = 1, uv = [[0, 0], [0, 0], [0, 0]], ns) => {
      const u = q.map((v, i) => v - p[i]), v = r.map((x, i) => x - p[i]); let n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]; const l = Math.hypot(...n) || 1; n = n.map(x => x / l);
      [p, q, r].forEach((e, i) => a.push(...e, ...(ns ? ns[i] : n), ...c, k, ...uv[i])); } };
    S.quad = (p, q, r, s, c, k, ns) => { S.tri(p, q, r, c, k, [[0, 0], [1, 0], [1, 1]], ns && [ns[0], ns[1], ns[2]]); S.tri(p, r, s, c, k, [[0, 0], [1, 1], [0, 1]], ns && [ns[0], ns[2], ns[3]]); };
    S.box = (x, y, z, X, Y, Z, c, k) => { const v = i => [i & 1 ? X : x, i & 2 ? Y : y, i & 4 ? Z : z]; for (const f of [[0, 1, 3, 2], [4, 5, 7, 6], [0, 1, 5, 4], [2, 3, 7, 6], [0, 2, 6, 4], [1, 3, 7, 5]]) S.quad(...f.map(v), c, k); };
    S.pipe = (x, y, z, Z, r, c, k = 1, n = 40, keep = () => true) => { for (let i = 0; i < n; i++) { const e = [i, i + 1].map(j => [Math.cos(j / n * 2 * Math.PI), Math.sin(j / n * 2 * Math.PI)]); if (!keep((e[0][0] + e[1][0]) / 2, (e[0][1] + e[1][1]) / 2)) continue; const m = e.map(q => [q[0], q[1], 0]);
      S.quad([x + r * e[0][0], y + r * e[0][1], z], [x + r * e[1][0], y + r * e[1][1], z], [x + r * e[1][0], y + r * e[1][1], Z], [x + r * e[0][0], y + r * e[0][1], Z], c, k, [m[0], m[1], m[1], m[0]]); } };
    return S;
  }
  root.WALK3D = (canvas, W) => {
    const g = canvas.getContext("webgl2", { antialias: true, alpha: false }); if (!g) return null;
    const sh = (t, s) => { const o = g.createShader(t); g.shaderSource(o, s); g.compileShader(o); if (!g.getShaderParameter(o, g.COMPILE_STATUS)) throw Error(g.getShaderInfoLog(o)); return o; };
    const P = g.createProgram(); g.attachShader(P, sh(g.VERTEX_SHADER, VS)); g.attachShader(P, sh(g.FRAGMENT_SHADER, FS));["p", "n", "c", "u"].forEach((x, i) => g.bindAttribLocation(P, i, x)); g.linkProgram(P); if (!g.getProgramParameter(P, g.LINK_STATUS)) throw Error(g.getProgramInfoLog(P)); g.useProgram(P);
    const L = {}; for (const x of ["vp", "m", "eye", "tint", "col", "glow", "past", "tex", "dim", "s"]) L[x] = g.getUniformLocation(P, x);
    const mesh = f => { const S = sheet(); f(S); const v = g.createVertexArray(); g.bindVertexArray(v); g.bindBuffer(g.ARRAY_BUFFER, g.createBuffer()); g.bufferData(g.ARRAY_BUFFER, new Float32Array(S.a), g.STATIC_DRAW); let o = 0; for (const [i, n] of [[0, 3], [1, 3], [2, 4], [3, 2]]) { g.enableVertexAttribArray(i); g.vertexAttribPointer(i, n, g.FLOAT, false, 48, o); o += n * 4; } return { v, n: S.a.length / 12 }; };
    const rock = hex("#5b586c"), wall = hex("#77778c"), dark = hex("#3c3c50"), steel = hex("#b5b1aa"), floor = hex("#565666"), blue = hex("#3d566e"), gold = hex("#f2c14e"), lamp = [1, .96, .84];
    const hole = (S, x, y, X, Y, a, b, h, at, c) => { S.quad(at(x, y), at(a, y), at(a, Y), at(x, Y), c, .5); S.quad(at(b, y), at(X, y), at(X, Y), at(b, Y), c, .5); S.quad(at(a, h), at(b, h), at(b, Y), at(a, Y), c, .5); };
    const place = mesh(S => {
      // Tunnel, its floor, and the tube with two inspection windows
      S.pipe(0, CY, -400, 0, R, rock, .5, 48, (x, y) => CY + R * y > -.1); S.quad([-3, 0, -400], [3, 0, -400], [3, 0, 0], [-3, 0, 0], floor, .5);
      for (const [a, b] of [[-400, -30], [-24, -12], [-6, 2.5]]) S.pipe(X0, Y0, a, b, TUBE, steel, 1, 48);
      for (const [a, b] of [[-30, -24], [-12, -6]]) { S.pipe(X0, Y0, a, b, TUBE, steel, 1, 48, x => x < .35); for (const z of [a, a + 2, a + 4, b]) S.pipe(X0, Y0, z - .06, z + .06, TUBE + .04, dark, 1, 48); }
      for (let z = -396; z < 0; z += 4) S.pipe(X0, Y0, z - .09, z + .09, TUBE + .1, dark, 1, 40);
      for (let z = -396; z < 0; z += 8) S.box(-1.6, .0, z - .2, -.1, .55, z + .2, dark, 1);
      S.box(1.5, 0, -400, 1.56, .06, 0, gold, 1); S.box(2.94, 1, -400, 3, 1.06, 0, steel, 1); for (const y of [1.5, 1.7]) S.box(3.5, y, -400, 3.6, y + .08, 0, dark, 1);
      S.box(1.5, 0, -40.7, 3.3, 1.1, -40.62, gold, 1);
      // Chamber
      const c = [-8, 0, 0, 10, 13, 14], n = 72, ring = []; for (let i = 0; i <= n; i++) { const a = i / n * 2 * Math.PI, x = Math.cos(a), y = Math.sin(a), k = Math.min(x > 0 ? 10 / x : x < 0 ? -8 / x : 1e9, y > 0 ? (13 - CY) / y : y < 0 ? -CY / y : 1e9), r = Math.min(R, y < 0 ? -CY / y : 1e9); ring.push([[r * x, CY + r * y, 0], [k * x, CY + k * y, 0]]); }
      for (let i = 0; i < n; i++) S.quad(ring[i][0], ring[i][1], ring[i + 1][1], ring[i + 1][0], wall, .5);
      for (const [x, y] of [[-8, 13], [10, 13], [-8, 0], [10, 0]]) { const e = ring.map(r => r[1]).sort((a, b) => Math.hypot(a[0] - x, a[1] - y) - Math.hypot(b[0] - x, b[1] - y)); const side = e.find(q => Math.abs(q[0] - x) < 1e-6), top = e.find(q => Math.abs(q[1] - y) < 1e-6); if (side && top) S.tri(side, [x, y, 0], top, wall, .5); }
      S.quad([-8, 0, 0], [10, 0, 0], [10, 0, 14], [-8, 0, 14], floor, .5); S.quad([-8, 13, 0], [10, 13, 0], [10, 13, 14], [-8, 13, 14], dark, .5); S.quad([-8, 0, 0], [-8, 13, 0], [-8, 13, 14], [-8, 0, 14], wall, .5);
      hole(S, 0, 0, 14, 13, 6.2, 7.4, 2.3, (z, y) => [10, y, z], wall); hole(S, -8, 0, 10, 13, 7.5, 8.7, 2.3, (x, y) => [x, y, 14], wall);
      // The tank that holds the mirrors, with glass sides
      const T = [-7.4, 0, 2.5, 5.5, 12.3, 9.5]; for (const x of [T[0], T[3]]) for (const z of [T[2], T[5]]) S.box(x - .14, 0, z - .14, x + .14, 12.3, z + .14, steel, 1); for (const y of [.12, 6.2, 12.2]) { for (const z of [T[2], T[5]]) S.box(T[0], y - .12, z - .12, T[3], y + .12, z + .12, steel, 1); for (const x of [T[0], T[3]]) S.box(x - .12, y - .12, T[2], x + .12, y + .12, T[5], steel, 1); }
      S.box(-7.2, .02, 3.6, 5.3, .2, 3.8, gold, 1); S.box(-7.2, .02, 8.2, 5.3, .2, 8.4, gold, 1); S.pipe(X0, UP, 9.5, 14, TUBE, steel, 1, 40);
      // Box, joint room, and the two short doorways
      const room = (x, z, X, Z, h, k) => { S.quad([x, 0, z], [X, 0, z], [X, 0, Z], [x, 0, Z], floor, .5); S.quad([x, h, z], [X, h, z], [X, h, Z], [x, h, Z], dark, 1); S.quad([X, 0, z], [X, h, z], [X, h, Z], [X, 0, Z], k, 1); };
      room(10.3, 3, 14.3, 11, 3.2, blue); S.quad([10.3, 0, 3], [14.3, 0, 3], [14.3, 3.2, 3], [10.3, 3.2, 3], blue, 1); S.quad([10.3, 0, 11], [14.3, 0, 11], [14.3, 3.2, 11], [10.3, 3.2, 11], blue, 1); hole(S, 3, 0, 11, 3.2, 6.2, 7.4, 2.3, (z, y) => [10.3, y, z], blue);
      room(6, 14.3, 10, 20, 3.4, wall); S.quad([6, 0, 14.3], [6, 3.4, 14.3], [6, 3.4, 20], [6, 0, 20], wall, .5); S.quad([6, 0, 20], [10, 0, 20], [10, 3.4, 20], [6, 3.4, 20], wall, .5); hole(S, 6, 0, 10, 3.4, 7.5, 8.7, 2.3, (x, y) => [x, y, 14.3], wall);
      S.quad([10, 0, 6.2], [10.3, 0, 6.2], [10.3, 0, 7.4], [10, 0, 7.4], floor, 1); S.quad([7.5, 0, 14], [8.7, 0, 14], [8.7, 0, 14.3], [7.5, 0, 14.3], floor, 1);
      for (const z of [6.2, 7.4]) S.quad([10, 0, z], [10.3, 0, z], [10.3, 2.3, z], [10, 2.3, z], steel, 1); for (const x of [7.5, 8.7]) S.quad([x, 0, 14], [x, 0, 14.3], [x, 2.3, 14.3], [x, 2.3, 14], steel, 1); S.quad([10, 2.3, 6.2], [10.3, 2.3, 6.2], [10.3, 2.3, 7.4], [10, 2.3, 7.4], steel, 1); S.quad([7.5, 2.3, 14], [8.7, 2.3, 14], [8.7, 2.3, 14.3], [7.5, 2.3, 14.3], steel, 1);
      S.box(10.74, .3, 10.9, 13.86, 2.72, 10.98, dark, 1); S.box(12, 1.2, 3, 12.6, 1.8, 3.08, dark, 1);
      // Levers' posts, the phone, the keypad, the board's frame, and the cameras that remember it all
      for (const [x, z] of [[9.7, 3.4], [9.7, 16.2]]) S.box(x - .15, 0, z - .2, x + .15, 1, z + .2, steel, 1); S.box(6, 1.2, 18.2, 6.12, 1.7, 18.6, dark, 1); S.box(8.8, 1.2, 13.93, 9.05, 1.5, 14, steel, 1); S.box(9.93, .95, 10.9, 9.99, 2.25, 13.1, steel, 1);
      const cam = (x, y, z) => S.box(x - .09, y - .07, z - .09, x + .09, y + .07, z + .09, dark, 1); for (let z = -36; z < 0; z += 8) cam(3.1, 4.4, z); for (let z = 1; z < 14; z += 3) cam(9.85, 3.4, z); for (const [x, z] of [[10.5, 3.2], [14.1, 3.2], [10.5, 10.7], [14.1, 10.7]]) cam(x, 3, z); for (const [x, z] of [[6.2, 14.5], [9.8, 14.5], [6.2, 19.8], [9.8, 19.8]]) cam(x, 3.2, z);
    });
    const shine = mesh(S => { for (let z = -396; z < 0; z += 8) S.box(1.6, 5.35, z - .7, 2.4, 5.42, z + .7, lamp, 1); S.box(6.5, 12.9, 3, 8.7, 12.98, 11, lamp, 1); S.box(11.9, 3.13, 5, 12.7, 3.19, 9, lamp, 1); S.box(7.6, 3.33, 16, 8.4, 3.39, 18.4, lamp, 1); });
    const cube = mesh(S => S.box(-.5, -.5, -.5, .5, .5, .5, [1, 1, 1], 1)), flat = mesh(S => S.quad([-.5, -.5, 0], [.5, -.5, 0], [.5, .5, 0], [-.5, .5, 0], [1, 1, 1], 1)), rod = mesh(S => S.pipe(0, 0, 0, 1, 1, [1, 1, 1], 1, 40));
    const ball = mesh(S => { const e = (a, b) => [Math.cos(a) * Math.cos(b), Math.sin(b), Math.sin(a) * Math.cos(b)]; for (let i = 0; i < 16; i++) for (let j = -5; j < 5; j++) { const a = i * Math.PI / 8, A = a + Math.PI / 8, b = j * Math.PI / 10, B = b + Math.PI / 10, q = [e(a, b), e(A, b), e(A, B), e(a, B)]; S.quad(...q, [1, 1, 1], 1, q); } });
    const paper = (w, h, f) => { const c = document.createElement("canvas"); c.width = w; c.height = h; f(c.getContext("2d")); const t = g.createTexture(); g.bindTexture(g.TEXTURE_2D, t); g.pixelStorei(g.UNPACK_FLIP_Y_WEBGL, true); g.texImage2D(g.TEXTURE_2D, 0, g.RGBA, g.RGBA, g.UNSIGNED_BYTE, c); g.generateMipmap(g.TEXTURE_2D); return t; };
    const sign = (s, bg = "#14141d", ink = "#f2c14e") => paper(512, 128, c => { c.fillStyle = bg; c.fillRect(0, 0, 512, 128); c.fillStyle = ink; c.textAlign = "center"; c.font = "bold 52px 'Courier New',monospace"; c.fillText(s, 256, 82, 490); });
    const white = (f) => paper(1024, 600, c => { c.fillStyle = "#e8e5e0"; c.fillRect(0, 0, 1024, 600); f(c); });
    const boards = [white(c => { c.strokeStyle = "rgba(80,80,110,.12)"; c.lineWidth = 60; c.beginPath(); for (let i = 0; i < 6; i++) c.lineTo(i % 2 ? 940 : 90, 80 + i * 90); c.stroke(); }), white(c => { c.fillStyle = "#8c3355"; c.font = "bold 84px 'Courier New',monospace"; c.textAlign = "center"; c.fillText("JOINT ROOM DOOR", 512, 180); c.font = "bold 230px 'Courier New',monospace"; c.fillText(W.code, 512, 420); c.font = "44px 'Courier New',monospace"; c.fillText("(wipe this off!)", 512, 530); })];
    const signs = { box: sign("THE BOX"), joint: sign("JOINT ROOM"), carriage: sign("CHANGE MIRRORS"), splice: sign("SPLICE LOOPS"), phone: sign("CALL BLUETON") };
    // Three pictures deep: the window in the picture shows an older picture still.
    const PW = 512, PH = 384, pics = [0, 1, 2].map(() => { const t = g.createTexture(); g.bindTexture(g.TEXTURE_2D, t); g.texImage2D(g.TEXTURE_2D, 0, g.RGBA, PW, PH, 0, g.RGBA, g.UNSIGNED_BYTE, null); for (const [k, v] of [[g.TEXTURE_MIN_FILTER, g.LINEAR], [g.TEXTURE_WRAP_S, g.CLAMP_TO_EDGE], [g.TEXTURE_WRAP_T, g.CLAMP_TO_EDGE]]) g.texParameteri(g.TEXTURE_2D, k, v); const d = g.createRenderbuffer(); g.bindRenderbuffer(g.RENDERBUFFER, d); g.renderbufferStorage(g.RENDERBUFFER, g.DEPTH_COMPONENT16, PW, PH); const f = g.createFramebuffer(); g.bindFramebuffer(g.FRAMEBUFFER, f); g.framebufferTexture2D(g.FRAMEBUFFER, g.COLOR_ATTACHMENT0, g.TEXTURE_2D, t, 0); g.framebufferRenderbuffer(g.FRAMEBUFFER, g.DEPTH_ATTACHMENT, g.RENDERBUFFER, d); return { t, f }; });
    g.enable(g.DEPTH_TEST);
    const I = new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);
    const at = (x, y, z, sx = 1, sy = sx, sz = sx, yaw = 0, tip = 0) => { const c = Math.cos(yaw), s = Math.sin(yaw), a = Math.cos(tip), b = Math.sin(tip); return new Float32Array([c * sx, 0, -s * sx, 0, s * b * sy, a * sy, c * b * sy, 0, s * a * sz, -b * sz, c * a * sz, 0, x, y, z, 1]); };
    const put = (o, m = I, c = [1, 1, 1, 1], glow = 0) => { g.bindVertexArray(o.v); g.uniformMatrix4fv(L.m, false, m); g.uniform4fv(L.col, c.length === 4 ? c : [...c, 1]); g.uniform1f(L.glow, glow); g.drawArrays(g.TRIANGLES, 0, o.n); };
    const show = (t, m, dim = 1) => { g.uniform1f(L.tex, 1); g.uniform1f(L.dim, dim); g.bindTexture(g.TEXTURE_2D, t); put(flat, m); g.uniform1f(L.tex, 0); };
    function person(p, shirt) {
      const A = (x, y, z, sx, sy, sz, tip = 0) => { const c = Math.cos(p.yaw), s = Math.sin(p.yaw); return at(p.x + x * c + z * s, y, p.z - x * s + z * c, sx, sy, sz, p.yaw, tip); };
      const skin = hex("#b97f5d"), hair = hex("#35241d"), leg = hex("#33334a"), s = Math.sin(p.far * 4.2) * .45, k = shirt.map(v => v * .8);
      for (const [x, d] of [[-.11, s], [.11, -s]]) { put(cube, A(x, .43, Math.sin(d) * -.2, .15, .86, .17, d), leg); }
      put(ball, A(0, 1.13, 0, .25, .38, .16), shirt); put(cube, A(0, 1.46, 0, .1, .14, .1), skin); put(ball, A(0, 1.63, .015, .105, .14, .12), skin); put(ball, A(0, 1.66, -.025, .118, .135, .125), hair);
      put(cube, A(.29, 1.08, s * .1, .09, .58, .1, -s * .7), k); put(ball, A(.29, .77, s * .25, .05), skin);
      const h = p.arm; if (h > .15) { put(cube, A(-.31, 1.33 + .27 * h, .03, .09, .6, .1), k); put(ball, A(-.31, 1.63 + .3 * h, .03, .07), skin); } else { put(cube, A(-.29, 1.08, -s * .1, .09, .58, .1, s * .7), k); put(ball, A(-.29, .77, -s * .25, .05), skin); }
    }
    const HUE = ["#f2c14e", "#ee7ba0", "#6db4f2", "#8fd694", "#c79bf2"].map(hex);
    const ROSE = hex("#a63d66"), BLUE = hex("#3f7fc0"), GOLD = hex("#c8963a");
    // One picture of the place at moment t. `home` is false in Blueton, whose rooms are the same but blue.
    function paint(cam, asp, t, { me = true, home = true, past = 0, pic, light, clock }) {
      const vp = mul(lens(cam.fov, asp), look(cam.x, cam.y, cam.z, cam.yaw, cam.pitch));
      g.clearColor(.02, .02, .035, 1); g.clear(g.COLOR_BUFFER_BIT | g.DEPTH_BUFFER_BIT); g.disable(g.BLEND); g.depthMask(true);
      g.uniformMatrix4fv(L.vp, false, vp); g.uniform3f(L.eye, cam.x, cam.y, cam.z); g.uniform3fv(L.tint, home ? [1, 1, 1] : [.7, .92, 1.3]); g.uniform1f(L.past, past); g.uniform1f(L.tex, 0);
      put(place); put(shine, I, [1, 1, 1, 1], 1);
      const s = home ? W.carriage(t) : 0, tip = Math.PI / 4;
      for (const [i, c] of [[0, hex("#d9d4ca")], [1, hex("#9fd0f5")]]) { const x = X0 + (s - i) * 3.9; put(cube, at(x, Y0, 6, 3.86, 5.2, .18, 0, tip), c); put(cube, at(x, UP, 6, 3.86, 5.2, .18, 0, tip), c); for (const X of [-1.8, 1.8]) put(cube, at(x + X, 6, 6 + (X > 0 ? 2.1 : 2.1), .16, 11.6, .16), dark); }
      const lever = (z, k) => put(cube, at(9.6, 1.15, z + (k - .5) * .3, .06, .5, .06, 0, (k - .5) * 1.1), hex("#e0556f")); lever(3.4, home && W.pulls.filter(e => e.t <= t).length % 2 ? 1 : 0); lever(16.2, home && W.joined(t) ? 1 : 0);
      if (!(home && W.door(t))) put(cube, at(8.1, 1.15, 14.15, 1.2, 2.3, .08), hex("#8c3355")); else put(cube, at(7.46, 1.15, 14.9, .08, 2.3, 1.2), hex("#8c3355"));
      show(boards[home && W.board(t) ? 1 : 0], at(9.92, 1.6, 12, 2.1, 1.2, 1, -Math.PI / 2)); show(signs.box, at(9.98, 2.6, 6.8, 1.6, .4, 1, -Math.PI / 2)); show(signs.joint, at(8.1, 2.6, 13.98, 1.8, .45, 1, Math.PI)); show(signs.carriage, at(9.98, 1.75, 3.4, 1.7, .42, 1, -Math.PI / 2)); show(signs.splice, at(9.98, 1.75, 16.2, 1.7, .42, 1, -Math.PI / 2)); show(signs.phone, at(6.02, 2.05, 18.4, 1.5, .37, 1, Math.PI / 2));
      if (home) { const y = W.scene ? null : W.you(t); if (me && y && Math.hypot(y.x - cam.x, y.z - cam.z) > .55) person(y, ROSE); if (!(t > (W.hide ?? Infinity))) person(W.worker(t), GOLD); if (!W.scene) for (const o of W.thing(t)) { put(cube, at(o.x, .1, o.z, .2, .2, .2), dark); put(ball, at(o.x, .36, o.z, .16), HUE[o.hue], 1); } } else person(W.blue(t), BLUE);
      show(pic || boards[0], at(12.3, 1.51, 10.88, 3, 2.25, 1, Math.PI), pic ? light : .03);
      // Glass and light. In a real vacuum the beam could not be seen from the side.
      g.enable(g.BLEND); g.depthMask(false); g.blendFunc(g.SRC_ALPHA, g.ONE); const pink = [.93, .48, .63], th = (home ? W.through(t) : 1);
      const beam = (m, a) => put(rod, m, [...pink, a * th], 1); beam(at(X0, Y0, -400, 1.85, 1.85, 406), .1); beam(at(X0, Y0, -400, 1.1, 1.1, 406), .1); beam(at(X0, UP, 6, 1.85, 1.85, 8), .1);
      { const m = new Float32Array([1.85, 0, 0, 0, 0, 0, 1.85, 0, 0, UP - Y0, 0, 0, X0, Y0, 6, 1]); beam(m, .1); }
      for (let i = 0; i < 5; i++) { const z = ((clock * 22 + i * 24) % 120) - 114; if (z < 6) put(rod, at(X0, Y0, z, 1.86, 1.86, 1.2), [1, .85, .9, .2], 1); }                     // slowed 13 million times
      g.blendFunc(g.SRC_ALPHA, g.ONE_MINUS_SRC_ALPHA); const pane = [.65, .85, 1, .07]; put(cube, at(5.5, 6.2, 6, .02, 12, 7), pane, 1); put(cube, at(-.95, 6.2, 2.5, 12.9, 12, .02), pane, 1); put(cube, at(-.95, 6.2, 9.5, 12.9, 12, .02), pane, 1);
      g.depthMask(true); g.disable(g.BLEND);
    }
    return { draw(eye, now, then, laps, clock) {
      const d = Math.min(devicePixelRatio || 1, 2), w = Math.round(canvas.clientWidth * d), h = Math.round(canvas.clientHeight * d); if (!w || !h) return; if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
      const near = eye.x > 9.2 && eye.z > 2.5 && eye.z < 11.5; let pic = null, light = 1;
      if (near) {                                                                                  // work back through the pictures, oldest first
        const views = []; let t = then, blue = false;
        for (let i = 0; i < 3; i++) { const v = W.window(t, laps); if (v.who === "blue") blue = !blue; t = v.then; views.push({ t, blue, light: Math.pow(v.light, .4) }); }
        g.viewport(0, 0, PW, PH);
        for (let i = 2; i >= 0; i--) { const v = views[i]; g.bindFramebuffer(g.FRAMEBUFFER, pics[i].f); paint({ x: 12.3, y: 1.5, z: 3.12, yaw: 0, pitch: -.03, fov: .72 }, PW / PH, v.t, { home: !v.blue, pic: i < 2 ? pics[i + 1].t : null, light: i < 2 ? views[i + 1].light : 0, clock }); }
        pic = pics[0].t; light = views[0].light;
      }
      g.bindFramebuffer(g.FRAMEBUFFER, null); g.viewport(0, 0, w, h);
      paint({ ...eye, y: 1.62 + .025 * Math.sin((eye.far || 0) * 8.4), fov: w < h * 1.1 ? 1.25 : 1.05 }, w / h, then, { me: now - then > .3, past: now - then > .05 ? 1 : 0, pic, light, clock });
    } };
  };
})(window);
