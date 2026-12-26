// Draws the street and the ball (street.js, ball.js), at any year. Everything is sent to the graphics card once, oldest first;
// a year is then only how far along the list to draw.
(function (root) {
  "use strict";
  const mul = (a, b) => { const o = new Float32Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k]; return o; };
  const lens = (fov, asp, n, f) => { const t = 1 / Math.tan(fov / 2); return new Float32Array([t / asp, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0]); };
  const look = (x, y, z, yaw, pitch) => { const cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch), f = [sy * cp, sp, cy * cp], r = [-cy, 0, sy], u = [-sy * sp, cp, -cy * sp]; return new Float32Array([r[0], u[0], -f[0], 0, r[1], u[1], -f[1], 0, r[2], u[2], -f[2], 0, -(r[0] * x + r[2] * z), -(u[0] * x + u[1] * y + u[2] * z), f[0] * x + f[1] * y + f[2] * z, 1]); };
  const AIR = `uniform vec3 eye,sky;uniform float year,over;uniform highp sampler3D lit;uniform vec3 size;
vec3 shade(vec3 c,vec3 w,vec3 n,vec3 here){vec2 l=texture(lit,(here+n*1.3)/size).rg;if(here.y>size.y-2.)l.r=1.;l.r*=over;
 float up=.62+.38*n.y;vec3 k=l.r*up*mix(vec3(1.),sky,.25)*1.5+l.g*vec3(1.,.66,.3)*1.1+vec3(.016,.02,.03);c*=k;
 float d=length(w-eye);vec3 far=mix(vec3(.018,.02,.028),sky,clamp(texture(lit,(eye+vec3(0.,.5,0.))/size).r*1.7+step(size.y,eye.y),0.,1.));return mix(far,c,exp(-d*d*.00038));}`;
  const BOXV = `#version 300 es
in vec3 v,n;in vec3 at,big;in vec4 k;uniform mat4 vp;uniform vec3 off;uniform float year;out vec3 W,M,L;out vec3 G;flat out vec3 K;
void main(){float g=clamp((year-k.y)/1.2,0.02,1.),f=max(0.,year-k.z);vec3 s=big;vec3 p=v*s;if(k.x>1.5&&k.x<2.5){p=vec3(.5,1.,.5)+(v-vec3(.5,1.,.5))*vec3(g,.14,g);}else if(k.x>3.5)p=v*s;else if(k.x>.5&&k.x<1.5){p=vec3(.5)+(v-.5)*vec3(.72,.86,.72)*g;}else if(k.x>2.5)p=vec3(v.x*s.x,v.y*s.y*g,v.z*s.z);
 L=at+p;L.y-=f*f*6.;W=L+off;M=n;G=v*s;K=vec3(k.x,k.w,f);gl_Position=vp*vec4(W,1.);if(f>3.)gl_Position=vec4(2.,2.,2.,0.);}`;
  const BOXF = `#version 300 es
precision highp float;precision highp int;in vec3 W,M,L,G;flat in vec3 K;out vec4 o;${AIR}
float h(vec2 p){return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);}
uniform highp sampler2D plan;float near(vec3 p){return smoothstep(.4,.75,texture(plan,p.xz/size.xz).r);}
void main(){vec3 n=normalize(M),c;vec2 q=abs(n.y)>.5?G.xz:abs(n.x)>.5?G.zy:G.xy;float t=K.y,glow=0.;vec2 a=max(fwidth(q),vec2(.002));
 if(K.x<.5){c=mix(vec3(.50,.43,.38),vec3(.56,.55,.52),fract(t*7.));c*=.8+.3*fract(t*13.);
  if(abs(n.y)<.5){vec2 r=vec2(1.7,3.),i=floor(q/r),f=fract(q/r);float m=smoothstep(.24,.24+a.x,f.x)*smoothstep(.76,.76-a.x,f.x)*smoothstep(.32,.32+a.y,f.y)*smoothstep(.8,.8-a.y,f.y);vec3 g=vec3(.13,.16,.2);float on=step(.72,h(i+t*50.+floor(year/9.)))*step(year-2026.,520.);c=mix(c,g,m);glow=m*on*.35;c*=.93+.07*step(.08,fract(q.y*3.));}else c*=.7;}
 else if(K.x<1.5){c=mix(vec3(.42,.45,.45),vec3(.33,.39,.36),t);c*=.8+.2*step(.5,fract(q.y*9.));vec2 d=abs(q-vec2(.72,.75));glow=(d.x<.045&&d.y<.045)?1.6:0.;}
 else if(K.x<2.5){c=mix(vec3(.36,.28,.2),vec3(.42,.42,.4),step(.6,t));c*=.75+.25*fract(t*9.);c*=.8+.2*step(.06,fract(q.x*4.));}
 else if(K.x>3.5){vec2 f=abs(fract(L.xz/2.)-.5);vec3 pave=vec3(.40,.38,.35)*(.86+.14*step(max(f.x,f.y),.485)),grass=mix(vec3(.27,.36,.17),vec3(.34,.40,.2),h(floor(L.xz*2.)));float age=smoothstep(130.,330.,year-2026.);
  c=t>.5?vec3(.13,.24,.29)+.05*sin(L.x*2.1+sin(L.z*1.3+year)+year):mix(abs(n.y)>.5?mix(grass,vec3(.25,.21,.17),age):vec3(.37,.35,.31)*(.8+.2*step(.12,fract(L.y*3.))),pave,near(L));}
 else{c=mix(vec3(.42,.27,.2),vec3(.25,.36,.38),fract(t*5.));c=mix(c,vec3(.5,.47,.36),step(.75,t));if(abs(n.y)<.5){c*=.82+.18*sin(q.x*24.);vec2 f=fract(q/vec2(1.9,3.));float m=step(.3,f.x)*step(f.x,.68)*step(.4,f.y)*step(f.y,.72);float on=step(.35,h(floor(q/vec2(1.9,3.))+t*31.));c=mix(c,vec3(.1),m);glow=m*on*.75;}}
 if(K.x>.5&&K.z>0.)glow=0.;vec3 r=shade(c,W,n,L);r+=glow*(K.x>.5&&K.x<1.5?vec3(.3,.9,.5):vec3(1.,.7,.34))*exp(-pow(length(W-eye),2.)*.0003);o=vec4(pow(min(r,1.),vec3(.75)),1.);}`;
  // A line: a flat strip that always faces you, shaded as if it were round.
  const LINEV = `#version 300 es
in vec2 v;in vec3 a,b;in vec3 k;uniform mat4 vp;uniform vec3 off,eye;uniform float year,ball,wide;out vec3 W,L;out float S;flat out vec3 A;out vec3 U;
void main(){float g=clamp((year-k.x)/(ball>.5?.2:.35),0.,1.),f=max(0.,year-k.y);vec3 p=mix(a,mix(a,b,g),v.x);if(ball>.5)p=normalize(p)*mix(length(p),1.,clamp(f/14.,0.,1.));else p.y-=f*f*6.;L=p;W=p+off;vec3 d=normalize(b-a),e=normalize(eye-W);vec3 s=normalize(cross(d,e));float t=max(k.z,length(eye-W)*wide);S=v.y;A=vec3(min(1.,k.z/t),k.z,f);U=normalize(cross(s,d));W+=s*v.y*t;gl_Position=vp*vec4(W,1.);if(f>(ball>.5?14.:3.))gl_Position=vec4(2.,2.,2.,0.);}`;
  const LINEF = `#version 300 es
precision highp float;in vec3 W,L,U;in float S;flat in vec3 A;out vec4 o;uniform float ball;uniform vec3 sun;${AIR}
void main(){float r=sqrt(max(0.,1.-S*S));if(ball>.5){vec3 n=normalize(W);float d=dot(n,sun);vec3 c=mix(vec3(.16,.15,.17),vec3(.62,.44,.27),fract(A.y*3571.));c=mix(c,vec3(.32,.5,.52),step(.82,fract(A.y*9173.)));float rim=length(W)-1.;c*=.45+rim*7.;c*=(.12+max(d,0.)*1.1)*(.35+.65*r);o=vec4(pow(min(c,1.),vec3(.8)),1.);return;}
 vec3 c=mix(vec3(.05),vec3(.17,.13,.1),fract(A.y*911.))*(.6+.6*r);o=vec4(pow(min(shade(c,W,vec3(0.,.3,0.),L),1.),vec3(.75)),A.x);}`;
  const EARTHV = `#version 300 es
in vec3 v;in float g;uniform mat4 vp;out vec3 N;out float G;void main(){N=v;G=g;gl_Position=vp*vec4(v,1.);}`;
  const EARTHF = `#version 300 es
precision highp float;in vec3 N;in float G;out vec4 o;uniform vec3 sun,spot,from;void main(){vec3 n=normalize(N);float l=smoothstep(.42,.58,G);vec3 c=mix(vec3(.05,.12,.24),vec3(.26,.36,.22),l);c=mix(c,vec3(.8,.84,.88),smoothstep(.9,.96,abs(n.z))*l);c*=.14+max(dot(n,sun),0.)*1.05;o=vec4(pow(c,vec3(.8)),1.);}`;
  root.STREET3D = canvas => {
    const g = canvas.getContext("webgl2", { antialias: true, alpha: false }); if (!g) return null;
    const make = (vs, fs, names) => { const sh = (t, s) => { const o = g.createShader(t); g.shaderSource(o, s); g.compileShader(o); if (!g.getShaderParameter(o, g.COMPILE_STATUS)) throw Error(g.getShaderInfoLog(o)); return o; }, P = g.createProgram(); g.attachShader(P, sh(g.VERTEX_SHADER, vs)); g.attachShader(P, sh(g.FRAGMENT_SHADER, fs)); names.forEach((x, i) => g.bindAttribLocation(P, i, x)); g.linkProgram(P); if (!g.getProgramParameter(P, g.LINK_STATUS)) throw Error(g.getProgramInfoLog(P)); const u = {}; for (let i = 0; i < g.getProgramParameter(P, g.ACTIVE_UNIFORMS); i++) { const x = g.getActiveUniform(P, i).name; u[x] = g.getUniformLocation(P, x); } return { P, u }; };
    const box = make(BOXV, BOXF, ["v", "n", "at", "big", "k"]), line = make(LINEV, LINEF, ["v", "a", "b", "k"]), globe = make(EARTHV, EARTHF, ["v", "g"]);
    // `parts`: the sizes of the attributes in one row; the first `each` belong to the shape, the rest to each copy of it.
    const array = (shape, sizes, rows, more, from = sizes.length) => { const v = g.createVertexArray(); g.bindVertexArray(v); const put = (data, sz, first, step) => { const b = g.createBuffer(); g.bindBuffer(g.ARRAY_BUFFER, b); g.bufferData(g.ARRAY_BUFFER, data, g.STATIC_DRAW); const w = sz.reduce((a, x) => a + x, 0) * 4; let o = 0; sz.forEach((n, i) => { g.enableVertexAttribArray(first + i); g.vertexAttribPointer(first + i, n, g.FLOAT, false, w, o); g.vertexAttribDivisor(first + i, step); o += n * 4; }); return b; }; const B = [put(shape, sizes, 0, 0)]; if (rows) B.push(put(rows, more, from, 1)); return { v, free: () => { g.deleteVertexArray(v); B.forEach(b => g.deleteBuffer(b)); } }; };
    const cube = []; for (const [ax, s] of [[0, 0], [0, 1], [1, 0], [1, 1], [2, 0], [2, 1]]) for (const [i, j] of [[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]]) { const p = [0, 0, 0], n = [0, 0, 0]; p[ax] = s; n[ax] = s ? 1 : -1; p[(ax + 1) % 3] = i; p[(ax + 2) % 3] = j; cube.push(...p, ...n); }
    const strip = new Float32Array([0, -1, 1, -1, 1, 1, 0, -1, 1, 1, 0, 1]), CUBE = new Float32Array(cube), S = root.STREET;
    const strips = list => { const a = new Float32Array(list.length * 9); list.forEach((l, i) => a.set([...l.a, ...l.b, l.year, l.gone, l.thick], i * 9)); return array(strip, [2], a, [3, 3, 3]); };
    const lit = g.createTexture(); g.bindTexture(g.TEXTURE_3D, lit); for (const [k, v] of [[g.TEXTURE_MIN_FILTER, g.LINEAR], [g.TEXTURE_MAG_FILTER, g.LINEAR], [g.TEXTURE_WRAP_S, g.REPEAT], [g.TEXTURE_WRAP_T, g.CLAMP_TO_EDGE], [g.TEXTURE_WRAP_R, g.REPEAT]]) g.texParameteri(g.TEXTURE_3D, k, v); g.pixelStorei(g.UNPACK_ALIGNMENT, 1);
    const plan = g.createTexture(); let T = null, A = null, W = null, E = null;
    const town = t => { T = t; if (A) { A.box.free(); A.line.free(); } const list = T.parts, a = new Float32Array(list.length * 10); list.forEach((p, i) => a.set([p.x, p.y, p.z, p.a, p.b, p.c, p.kind, p.year, p.gone, p.tint], i * 10));  // Paving near the houses, and grass away from them.
      const N = S.N, near = new Uint8Array(N * N); for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) { let k = 0; for (let i = -7; i < 8; i += 2) for (let j = -7; j < 8; j += 2) if (t.built(x + i, z + j)) k++; near[x + N * z] = Math.min(255, k * 11); } g.bindTexture(g.TEXTURE_2D, plan); g.texImage2D(g.TEXTURE_2D, 0, g.R8, N, N, 0, g.RED, g.UNSIGNED_BYTE, near); for (const [k, v] of [[g.TEXTURE_MIN_FILTER, g.LINEAR], [g.TEXTURE_MAG_FILTER, g.LINEAR], [g.TEXTURE_WRAP_S, g.REPEAT], [g.TEXTURE_WRAP_T, g.REPEAT]]) g.texParameteri(g.TEXTURE_2D, k, v);
      A = { box: array(CUBE, [3, 3], a, [3, 3, 4]), line: strips(T.lines) }; };
    // The texture is laid out as x, z, height, so it is turned to x, height, z here.
    const turned = new Uint8Array(S.NC * S.NC * S.HC * 2), light = L => { for (let y = 0; y < S.HC; y++) for (let z = 0; z < S.NC; z++) for (let x = 0; x < S.NC; x++) { const i = 2 * (x + S.NC * (z + S.NC * y)), o = 2 * (x + S.NC * (y + S.HC * z)); turned[o] = L[i]; turned[o + 1] = L[i + 1]; } g.bindTexture(g.TEXTURE_3D, lit); g.texImage3D(g.TEXTURE_3D, 0, g.RG8, S.NC, S.HC, S.NC, 0, g.RG, g.UNSIGNED_BYTE, turned); };
    const balls = {}, world = (w, land) => { W = w; if (balls[w.way]) { E.line = balls[w.way]; return; } if (E) { E.line = balls[w.way] = strips(w.segs); return; } const n = 180, a = [], at = (i, j) => { const la = (i / n - .5) * Math.PI, lo = j / n * Math.PI, v = [Math.cos(la) * Math.cos(lo), Math.cos(la) * Math.sin(lo), Math.sin(la)]; return [...v, land(v)]; }; const rows = Array.from({ length: n + 1 }, (_, i) => Array.from({ length: 2 * n + 1 }, (_, j) => at(i, j))); for (let i = 0; i < n; i++) for (let j = 0; j < 2 * n; j++) a.push(...rows[i][j], ...rows[i][j + 1], ...rows[i + 1][j + 1], ...rows[i][j], ...rows[i + 1][j + 1], ...rows[i + 1][j]); E = { n: a.length / 4, mesh: array(new Float32Array(a), [3, 1]), line: balls[w.way] = strips(w.segs) }; };
    const fit = () => { const d = Math.min(2, root.devicePixelRatio || 1) * api.sharp, w = Math.max(1, Math.round(canvas.clientWidth * d)), h = Math.max(1, Math.round(canvas.clientHeight * d)); if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; } g.viewport(0, 0, w, h); return w / h; };
    function street(me, year, over = 1) {
      const asp = fit(), sky = [.60, .67, .74].map((c, i) => c * over + [.055, .045, .04][i] * (1 - over)), y = (me.eye ?? me.y) + S.EYE; g.clearColor(...sky, 1); g.clear(g.COLOR_BUFFER_BIT | g.DEPTH_BUFFER_BIT); g.enable(g.DEPTH_TEST); g.disable(g.CULL_FACE); const vp = mul(lens(1.2, asp, .08, 160), look(me.x, y, me.z, me.yaw, me.pitch)), N = S.N, f = [Math.sin(me.yaw), Math.cos(me.yaw)], offs = [];
      for (let i = -1; i < 2; i++) for (let k = -1; k < 2; k++) { const dx = Math.max(i * N - me.x, 0, me.x - i * N - N), dz = Math.max(k * N - me.z, 0, me.z - k * N - N); if (Math.hypot(dx, dz) < 88 && (Math.abs(me.pitch) > .7 || Math.max(...[0, N].flatMap(p => [0, N].map(q => (i * N + p - me.x) * f[0] + (k * N + q - me.z) * f[1]))) > -4)) offs.push([i * N, 0, k * N]); }
      const use = P => { g.useProgram(P.P); g.uniformMatrix4fv(P.u.vp, false, vp); g.uniform3f(P.u.eye, me.x, y, me.z); g.uniform3f(P.u.sky, ...sky); g.uniform1f(P.u.year, year); g.uniform1f(P.u.over, over); g.uniform3f(P.u.size, N, S.H, N); g.activeTexture(g.TEXTURE0); g.bindTexture(g.TEXTURE_3D, lit); g.uniform1i(P.u.lit, 0); };
      use(box); g.activeTexture(g.TEXTURE1); g.bindTexture(g.TEXTURE_2D, plan); g.uniform1i(box.u.plan, 1); g.activeTexture(g.TEXTURE0); g.bindVertexArray(A.box.v); const n = S.upto(T.parts, year); for (const o of offs) { g.uniform3f(box.u.off, ...o); g.drawArraysInstanced(g.TRIANGLES, 0, 36, n); }
      use(line); g.uniform1f(line.u.ball, 0); g.uniform1f(line.u.wide, 1.2 / canvas.height * .9); g.enable(g.BLEND); g.blendFunc(g.SRC_ALPHA, g.ONE_MINUS_SRC_ALPHA); g.bindVertexArray(A.line.v); const m = S.upto(T.lines, year); if (m) for (const o of offs) { g.uniform3f(line.u.off, ...o); g.drawArraysInstanced(g.TRIANGLES, 0, 6, m); } g.disable(g.BLEND);
    }
    // The ball. `turn` takes a point on it to [right, up, towards you].
    function ball(turn, year, away = 3.1) {
      const asp = fit(); g.clearColor(.012, .012, .02, 1); g.clear(g.COLOR_BUFFER_BIT | g.DEPTH_BUFFER_BIT); g.enable(g.DEPTH_TEST); const X = turn([1, 0, 0]), Y = turn([0, 1, 0]), Z = turn([0, 0, 1]), view = new Float32Array([...X, 0, ...Y, 0, ...Z, 0, 0, 0, -away, 1]), fov = 2 * Math.atan(Math.tan(.42) * Math.max(1, 1 / asp)), vp = mul(lens(fov, asp, .5, 9), view), back = v => [X[0] * v[0] + X[1] * v[1] + X[2] * v[2], Y[0] * v[0] + Y[1] * v[1] + Y[2] * v[2], Z[0] * v[0] + Z[1] * v[1] + Z[2] * v[2]], sun = back([-.5, .45, .74]), eye = back([0, 0, away]); api.vp = vp; api.eye = eye;
      g.useProgram(globe.P); g.uniformMatrix4fv(globe.u.vp, false, vp); g.uniform3f(globe.u.sun, ...sun); g.bindVertexArray(E.mesh.v); g.drawArrays(g.TRIANGLES, 0, E.n);
      const u = line.u, m = S.upto(W.segs, year); if (!m) return; g.useProgram(line.P); g.uniformMatrix4fv(u.vp, false, vp); g.uniform3f(u.eye, ...eye); g.uniform3f(u.sun, ...sun); g.uniform3f(u.off, 0, 0, 0); g.uniform1f(u.year, year); g.uniform1f(u.ball, 1); g.uniform1f(u.wide, .0006); g.activeTexture(g.TEXTURE0); g.bindTexture(g.TEXTURE_3D, lit); g.uniform1i(u.lit, 0); g.bindVertexArray(E.line.v); g.drawArraysInstanced(g.TRIANGLES, 0, 6, m);
    }
    const api = { town, light, world, street, ball, sharp: 1, g }; return api;
  };
})(window);
