/* A small original 3D scene that stands in for the game, so settings have something real to change.
   Everything here (geometry and textures) is generated. No Valve assets. */
(function () {
  'use strict';

  // ---------- matrices (column-major) ----------
  const M = {
    id: () => [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1],
    mul(a, b) {
      const o = new Array(16);
      for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++)
        o[c*4+r] = a[r]*b[c*4] + a[4+r]*b[c*4+1] + a[8+r]*b[c*4+2] + a[12+r]*b[c*4+3];
      return o;
    },
    t: (x, y, z) => [1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,z,1],
    s: (x, y, z) => [x,0,0,0, 0,y,0,0, 0,0,z,0, 0,0,0,1],
    rx(a) { const c = Math.cos(a), s = Math.sin(a); return [1,0,0,0, 0,c,s,0, 0,-s,c,0, 0,0,0,1]; },
    ry(a) { const c = Math.cos(a), s = Math.sin(a); return [c,0,-s,0, 0,1,0,0, s,0,c,0, 0,0,0,1]; },
    rz(a) { const c = Math.cos(a), s = Math.sin(a); return [c,s,0,0, -s,c,0,0, 0,0,1,0, 0,0,0,1]; },
    persp(vfov, asp, n, f) {
      const k = 1 / Math.tan(vfov / 2);
      return [k/asp,0,0,0, 0,k,0,0, 0,0,(f+n)/(n-f),-1, 0,0,2*f*n/(n-f),0];
    },
    chain: (...m) => m.reduce((a, b) => M.mul(a, b)),
  };

  // ---------- textures ----------
  let seed = 7;
  const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  function tex(base, amount, paint) {
    const c = document.createElement('canvas'); c.width = c.height = 128;
    const g = c.getContext('2d');
    g.fillStyle = base; g.fillRect(0, 0, 128, 128);
    if (paint) paint(g);
    const d = g.getImageData(0, 0, 128, 128);
    for (let i = 0; i < d.data.length; i += 4) {
      const n = (rnd() - .5) * amount;
      d.data[i] += n; d.data[i+1] += n; d.data[i+2] += n;
    }
    g.putImageData(d, 0, 0);
    return c;
  }
  const TEX = {
    brick: () => tex('#c6a878', 20, g => {
      for (let r = 0; r < 4; r++) for (let i = -1; i < 3; i++) {
        const x = i*64 + (r % 2 ? 32 : 0), y = r*32, v = Math.floor(rnd()*26) - 13;
        g.fillStyle = `rgb(${200+v},${171+v},${124+v})`; g.fillRect(x+1, y+1, 62, 30);
        g.fillStyle = 'rgba(255,240,205,.28)'; g.fillRect(x+1, y+1, 62, 2);
        g.fillStyle = 'rgba(80,55,25,.30)'; g.fillRect(x+1, y+29, 62, 3); g.fillRect(x+62, y+1, 2, 30);
      }
    }),
    plaster: () => tex('#d2b78a', 15, g => {
      for (let i = 0; i < 26; i++) { g.fillStyle = `rgba(110,80,40,${rnd()*.09})`; g.fillRect(rnd()*128, rnd()*128, 10+rnd()*44, 4+rnd()*22); }
    }),
    floor: () => tex('#b99c6c', 26, g => {
      for (let y = 0; y < 2; y++) for (let x = 0; x < 2; x++) {
        const v = Math.floor(rnd()*18) - 9;
        g.fillStyle = `rgb(${186+v},${158+v},${111+v})`; g.fillRect(x*64+1, y*64+1, 62, 62);
      }
      for (let i = 0; i < 20; i++) { g.fillStyle = `rgba(90,65,30,${rnd()*.12})`; g.beginPath(); g.arc(rnd()*128, rnd()*128, 3+rnd()*13, 0, 7); g.fill(); }
    }),
    crate: () => tex('#8d6a3c', 16, g => {
      for (let i = 0; i < 6; i++) { const v = Math.floor(rnd()*22)-11; g.fillStyle = `rgb(${146+v},${110+v},${64+v})`; g.fillRect(i*21.4, 0, 20, 128); }
      g.save(); g.translate(64, 64); g.rotate(Math.PI/4); g.fillStyle = '#77562d'; g.fillRect(-84, -9, 168, 18); g.restore();
      g.lineWidth = 16; g.strokeStyle = '#a27c49'; g.strokeRect(8, 8, 112, 112);
      g.lineWidth = 2; g.strokeStyle = 'rgba(40,25,5,.55)'; g.strokeRect(16, 16, 96, 96); g.strokeRect(1, 1, 126, 126);
      g.fillStyle = '#3e2f18'; [[8,8],[120,8],[8,120],[120,120]].forEach(p => g.fillRect(p[0]-2, p[1]-2, 4, 4));
    }),
    wood: () => tex('#8a4f28', 12, g => {
      for (let i = 0; i < 24; i++) { g.fillStyle = `rgba(${rnd() > .5 ? '45,20,5' : '200,130,80'},${rnd()*.22})`; g.fillRect(0, rnd()*128, 128, 1+rnd()*4); }
    }),
    door: () => tex('#6e5a3a', 14, g => {
      for (let i = 0; i < 5; i++) { g.fillStyle = 'rgba(30,20,5,.45)'; g.fillRect(i*25.6, 0, 2, 128); }
      g.fillStyle = '#4b4638'; g.fillRect(0, 18, 128, 10); g.fillRect(0, 100, 128, 10);
    }),
    metal: () => tex('#4a4c4b', 10, g => { g.fillStyle = 'rgba(255,255,255,.07)'; g.fillRect(0, 0, 128, 18); }),
    cloth: () => tex('#a8a49a', 22, g => {
      for (let i = 0; i < 26; i++) { g.fillStyle = `rgba(35,35,25,${rnd()*.28})`; g.beginPath(); g.ellipse(rnd()*128, rnd()*128, 6+rnd()*16, 4+rnd()*9, rnd()*3, 0, 7); g.fill(); }
    }),
    dark: () => tex('#2a251c', 8),
  };

  // ---------- geometry ----------
  // One unit cube, transformed at build time. t = world units per texture repeat, 0 = fit each face once.
  const FACES = [
    [[0,0,1],[1,0,0],[0,1,0]], [[0,0,-1],[-1,0,0],[0,1,0]],
    [[1,0,0],[0,0,-1],[0,1,0]], [[-1,0,0],[0,0,1],[0,1,0]],
    [[0,1,0],[1,0,0],[0,0,-1]], [[0,-1,0],[1,0,0],[0,0,1]],
  ];
  function box(out, texName, x, y, z, w, h, d, o = {}) {
    const rot = M.chain(M.ry(o.ry || 0), M.rx(o.rx || 0), M.rz(o.rz || 0));
    const parent = o.m || M.id(), tint = o.tint || [1, 1, 1], t = o.t === undefined ? 2 : o.t;
    const full = M.chain(parent, M.t(x, y, z), rot);
    const pt = (v, wv) => [0,1,2].map(i => full[i]*v[0] + full[4+i]*v[1] + full[8+i]*v[2] + full[12+i]*wv);
    const buf = out[texName] = out[texName] || [];
    const size = [w, h, d];
    for (const [n, u, v] of FACES) {
      const nn = pt(n, 0);
      const len = a => Math.abs(a[0]*size[0] + a[1]*size[1] + a[2]*size[2]);
      const su = t ? len(u)/t : 1, sv = t ? len(v)/t : 1;
      const corner = (a, b) => {
        const p = pt([0,1,2].map(i => (n[i] + u[i]*a + v[i]*b) * size[i] / 2), 1);
        return [...p, ...nn, (a+1)/2*su, (1-b)/2*sv, ...tint];
      };
      const A = corner(-1,-1), B = corner(1,-1), C = corner(1,1), D = corner(-1,1);
      buf.push(...A, ...B, ...C, ...A, ...C, ...D);
    }
  }

  function buildWorld() {
    const w = {}, b = (...a) => box(w, ...a);
    b('floor', 0, -.5, 0, 70, 1, 70, { t: 4 });
    // back wall with a passage through it
    b('brick', -8.4, 3.4, -14.5, 10.8, 6.8, 1.4, { t: 3 });
    b('brick', 8.4, 3.4, -14.5, 10.8, 6.8, 1.4, { t: 3 });
    b('brick', 0, 5.6, -14.5, 6.1, 2.4, 1.4, { t: 3, tint: [.93,.93,.93] });
    b('plaster', 0, 7, -14.5, 28, .5, 2, { t: 3 });
    b('plaster', -3.2, 2.2, -13.9, .7, 4.4, .7, { t: 3 }); b('plaster', 3.2, 2.2, -13.9, .7, 4.4, .7, { t: 3 });
    b('plaster', 0, 4.55, -13.9, 7.1, .6, .7, { t: 3 });
    b('brick', -3.4, 2.4, -21, .8, 5, 12, { t: 3, tint: [.62,.58,.55] }); b('brick', 3.4, 2.4, -21, .8, 5, 12, { t: 3, tint: [.62,.58,.55] });
    b('brick', 0, 4.8, -19.5, 7, .6, 9, { t: 3, tint: [.45,.42,.4] });
    b('plaster', 0, 3, -33, 20, 9, 1, { t: 3, tint: [1.08,1.06,1] });
    b('floor', 0, .012, -19.5, 6, .02, 9, { t: 4, tint: [.55,.53,.52] });
    // left side
    b('plaster', -12.5, 2.9, 0, 1, 5.8, 30, { t: 3 }); b('brick', -12.5, 5.9, 0, 1.6, .5, 30, { t: 3 });
    b('door', -11.95, 1.7, -4.5, .25, 3.4, 3.2, { t: 0 }); b('brick', -11.95, 3.6, -4.5, .5, .5, 4, { t: 3 });
    b('brick', -17, 6, -9, 8, 12, 9, { t: 3, tint: [.95,.95,.98] });
    b('dark', -12.95, 8.5, -7.6, .1, 1.7, 1.1, { t: 0 }); b('dark', -12.95, 8.5, -10.4, .1, 1.7, 1.1, { t: 0 });
    // right side
    b('brick', 12.5, 4, -3, 1, 8, 24, { t: 3 }); b('plaster', 12.5, 8.1, -3, 1.6, .5, 24, { t: 3 });
    for (const z of [-10, -6, -2]) { b('dark', 11.98, 5.2, z, .1, 1.6, 1.1, { t: 0 }); b('plaster', 11.9, 4.3, z, .4, .18, 1.5, { t: 3 }); }
    b('plaster', 17, 5, -12, 7, 14, 7, { t: 3, tint: [1.04,1.02,.98] });
    b('cloth', 10.9, 3.5, -6, 2.6, .08, 5, { rz: .3, tint: [.86,.42,.3], t: 2 });
    b('brick', 0, 3, 15, 30, 6, 1, { t: 3 });
    // crates, with painted-on shadows
    const sh = (x, z, sx, sz) => b('floor', x+.55, .008, z+.35, sx, .02, sz, { t: 4, tint: [.62,.58,.56] });
    sh(-6.6, -7, 2.5, 2.4); sh(-4.4, -8, 2.5, 2.4); sh(7.3, -4, 3, 3); sh(8.9, -1.4, 2, 2);
    b('crate', -6.6, 1, -7, 2, 2, 2, { t: 0 }); b('crate', -4.4, 1, -8, 2, 2, 2, { t: 0, tint: [.92,.92,.92] });
    b('crate', -5.9, 2.75, -7.3, 1.5, 1.5, 1.5, { t: 0, ry: .25, tint: [1.06,1.04,1] });
    b('crate', 7.3, 1.3, -4, 2.6, 2.6, 2.6, { t: 0, ry: -.08 }); b('crate', 8.9, .75, -1.4, 1.5, 1.5, 1.5, { t: 0, ry: .4 });
    sh(-8.8, 1, 1.2, 1.2); b('metal', -8.8, .6, 1, .9, 1.2, .9, { t: 1.4, tint: [.75,1.05,.8] });
    figure(w, 1.7, -10.2, .25, 'T'); figure(w, -1.7, -6.2, Math.PI + .5, 'CT'); figure(w, 4.4, -12.2, -.5, 'T');
    return w;
  }

  function figure(out, x, z, yaw, team, scale = 1) {
    const m = M.chain(M.t(x, 0, z), M.ry(yaw), M.s(scale, scale, scale));
    const body = team === 'T' ? [.78,.64,.44] : [.42,.52,.68], vest = team === 'T' ? [.38,.36,.25] : [.2,.25,.33];
    const skin = [.95,.74,.56], b = (tx, x, y, z, w, h, d, o) => box(out, tx, x, y, z, w, h, d, { m, t: 1, ...o });
    b('floor', .06, .011 / scale, .03, .7, .02, .5, { t: 4, tint: [.6,.56,.54] });
    b('cloth', -.13, .42, 0, .19, .84, .22, { tint: body, rx: .08 }); b('cloth', .13, .42, .04, .19, .84, .22, { tint: body, rx: -.1 });
    b('dark', -.13, .06, .05, .2, .12, .32, {}); b('dark', .13, .06, .08, .2, .12, .32, {});
    b('cloth', 0, 1.13, 0, .46, .6, .27, { tint: body }); b('cloth', 0, 1.15, .02, .49, .44, .33, { tint: vest });
    b('cloth', 0, 1.46, 0, .13, .12, .14, { tint: skin }); b('cloth', 0, 1.6, .02, .2, .25, .22, { tint: skin });
    b('cloth', 0, team === 'T' ? 1.62 : 1.71, 0, .25, team === 'T' ? .24 : .13, .27, { tint: team === 'T' ? [.32,.3,.28] : [.25,.31,.42] });
    b('cloth', 0, 1.62, .14, .16, .06, .03, { tint: team === 'T' ? skin : [.1,.12,.15] });
    b('cloth', -.27, 1.2, .16, .13, .14, .44, { tint: body, ry: .4 }); b('cloth', .27, 1.16, .12, .13, .14, .36, { tint: body, ry: -.3 });
    b('metal', .05, 1.17, .42, .06, .09, .72, { t: .5 }); b('wood', .05, 1.15, .5, .07, .07, .2, { t: .5 }); b('metal', .05, 1.06, .36, .05, .2, .08, { rx: -.3, t: .5 });
  }

  function buildGun() {
    const g = {}, b = (tx, x, y, z, w, h, d, o) => box(g, tx, x, y, z, w, h, d, { t: .3, ...o });
    const met = [.72,.74,.76], dk = [.5,.52,.54], wd = [1.05,.95,.85];
    b('metal', 0, 0, 0, .05, .072, .33, { tint: met }); b('metal', 0, .044, .01, .04, .026, .3, { tint: [.9,.92,.94] });
    b('metal', 0, .064, -.145, .028, .022, .05, { tint: dk }); b('metal', .027, .012, .05, .006, .02, .12, { tint: dk });
    b('metal', .034, .026, .03, .03, .012, .018, { tint: [1,1,1] });
    b('wood', 0, -.008, -.275, .056, .052, .21, { tint: wd }); b('wood', 0, .04, -.265, .038, .03, .18, { tint: wd });
    b('metal', 0, .01, -.5, .02, .02, .28, { tint: met }); b('metal', 0, .036, -.4, .022, .02, .09, { tint: dk });
    b('metal', 0, .024, -.44, .03, .05, .035, { tint: dk }); b('metal', 0, .048, -.6, .012, .062, .018, { tint: dk }); b('metal', 0, .01, -.645, .03, .03, .05, { tint: dk });
    b('metal', 0, -.075, -.075, .036, .09, .074, { rx: .16, tint: dk }); b('metal', 0, -.143, -.098, .036, .08, .073, { rx: .36, tint: dk }); b('metal', 0, -.2, -.133, .036, .07, .071, { rx: .58, tint: dk });
    b('metal', 0, -.052, .035, .012, .008, .09, { tint: dk });
    b('wood', 0, -.085, .115, .034, .115, .046, { rx: -.3, tint: wd });
    b('wood', 0, -.026, .3, .038, .075, .28, { rx: .1, tint: wd }); b('metal', 0, -.044, .44, .04, .11, .012, { tint: dk });
    // gloves and sleeves
    const gl = [.36,.36,.32], sl = [.46,.55,.7];
    b('cloth', -.012, -.045, -.285, .082, .036, .1, { tint: gl }); b('cloth', -.046, -.014, -.285, .02, .062, .1, { tint: gl });
    for (let i = 0; i < 4; i++) b('cloth', .036, -.01, -.322 + i*.025, .018, .05, .021, { tint: [.4,.4,.355] });
    b('cloth', -.075, -.115, -.2, .082, .082, .2, { rx: .62, ry: -.45, tint: gl }); b('cloth', -.15, -.235, -.02, .115, .115, .32, { rx: .62, ry: -.45, tint: sl });
    b('cloth', .008, -.085, .125, .07, .085, .075, { rx: -.3, tint: gl }); b('cloth', .02, -.05, .062, .02, .02, .07, { tint: gl });
    b('cloth', .045, -.17, .27, .1, .1, .3, { rx: .5, ry: .22, tint: sl });
    return g;
  }

  // ---------- renderer ----------
  const canvas = document.getElementById('scene');
  const gl = canvas.getContext('webgl', { antialias: true, alpha: true, preserveDrawingBuffer: true });
  const Scene = window.Scene = {
    ok: !!gl, cam: { x: 0, y: 1.7, z: 6, yaw: 0, pitch: 0 }, aspect: 16/9,
    view: { fov: 90, horplus: true, gun: false, gunFov: 74, ox: 0, oy: 0, oz: 0, left: false, sway: 1, bob: 1, bobStyle: 'modern', walking: false, fallback: false },
    showcase: null, kick: 0, flash: 0, map: null,
  };
  // Outline used by the radar: [x, z, width, depth]
  Scene.map = { walls: [[-8.4,-14.5,10.8,1.4],[8.4,-14.5,10.8,1.4],[-12.5,0,1,30],[12.5,-3,1,24],[0,15,30,1],[-3.4,-21,.8,12],[3.4,-21,.8,12]], boxes: [[-6.6,-7,2,2],[-4.4,-8,2,2],[7.3,-4,2.6,2.6],[8.9,-1.4,1.5,1.5]] };
  if (!gl) { document.documentElement.classList.add('no-webgl'); Scene.frame = () => {}; return; }

  const sh = (type, src) => { const s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s); if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s)); return s; };
  const prog = gl.createProgram();
  gl.attachShader(prog, sh(gl.VERTEX_SHADER, `
    attribute vec3 p, n, c; attribute vec2 uv; uniform mat4 P, V; uniform vec3 L; varying vec3 vc; varying vec2 vuv; varying float vd;
    void main(){ vec4 e = V*vec4(p,1.); gl_Position = P*e; vuv = uv; vd = length(e.xyz);
      vc = c*(.60 + .50*max(dot(n,L),0.) + .10*n.y); }`));
  gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, `
    precision mediump float; varying vec3 vc; varying vec2 vuv; varying float vd; uniform sampler2D T; uniform float F, B;
    void main(){ vec3 col = texture2D(T,vuv).rgb*vc + vec3(1.,.72,.35)*B;
      gl_FragColor = vec4(mix(col, vec3(.86,.83,.74), clamp((vd-14.)*F,0.,.62)), 1.); }`));
  gl.linkProgram(prog); gl.useProgram(prog);
  const at = n => gl.getAttribLocation(prog, n), un = n => gl.getUniformLocation(prog, n);
  const A = { p: at('p'), n: at('n'), uv: at('uv'), c: at('c') }, U = { P: un('P'), V: un('V'), L: un('L'), F: un('F'), B: un('B') };
  Object.values(A).forEach(a => gl.enableVertexAttribArray(a));
  gl.enable(gl.DEPTH_TEST); gl.clearColor(0, 0, 0, 0);

  const textures = {};
  for (const k in TEX) {
    const t = textures[k] = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, gl.RGB, gl.UNSIGNED_BYTE, TEX[k]());
    gl.generateMipmap(gl.TEXTURE_2D);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  }
  const upload = g => Object.entries(g).map(([k, a]) => { const b = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(a), gl.STATIC_DRAW); return { t: textures[k], b, n: a.length / 11 }; });
  const show = team => { const g = {}; figure(g, 0, 0, 0, team); return upload(g); };
  const world = upload(buildWorld()), gun = upload(buildGun()), models = { T: show('T'), CT: show('CT') };
  function draw(batches) {
    for (const m of batches) {
      gl.bindTexture(gl.TEXTURE_2D, m.t); gl.bindBuffer(gl.ARRAY_BUFFER, m.b);
      gl.vertexAttribPointer(A.p, 3, gl.FLOAT, false, 44, 0); gl.vertexAttribPointer(A.n, 3, gl.FLOAT, false, 44, 12);
      gl.vertexAttribPointer(A.uv, 2, gl.FLOAT, false, 44, 24); gl.vertexAttribPointer(A.c, 3, gl.FLOAT, false, 44, 32);
      gl.drawArrays(gl.TRIANGLES, 0, m.n);
    }
  }

  let lagX = 0, lagY = 0, py = 0, pp = 0, walk = 0, amp = 0;
  Scene.frame = function (dt, time) {
    const dpr = Math.min(window.devicePixelRatio || 1, 1.5), W = Math.round(canvas.clientWidth*dpr), H = Math.round(canvas.clientHeight*dpr);
    if (!W || !H) return;
    if (canvas.width !== W || canvas.height !== H) { canvas.width = W; canvas.height = H; }
    gl.viewport(0, 0, W, H); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    const v = Scene.view, c = Scene.cam, asp = W/H, rad = Math.PI/180;
    // FOV is horizontal at 4:3. With the widescreen fix the height stays the same and the sides open up.
    const vert = f => { const h = Math.tan(f*rad/2); return 2*Math.atan(v.horplus ? h*.75 : h/asp); };

    amp += ((v.walking ? 1 : 0) - amp) * Math.min(1, dt*8); walk += dt*9.5;
    const camBob = Math.abs(Math.sin(walk/1)) * .035 * amp * (v.bobStyle === 'off' ? 0 : 1);
    const V = M.chain(M.rx(-c.pitch - Scene.kick*.03), M.ry(-c.yaw), M.t(-c.x, -c.y - camBob, -c.z));
    gl.uniformMatrix4fv(U.P, false, M.persp(vert(v.fov), asp, .1, 120)); gl.uniformMatrix4fv(U.V, false, V);
    gl.uniform3f(U.L, .48, .72, .5); gl.uniform1f(U.F, .022); gl.uniform1f(U.B, Scene.flash*.05); draw(world);
    if (Scene.showcase) {
      const m = M.chain(V, M.t(c.x + 1.05, 0, c.z - 2.9), M.ry(-.35));
      gl.uniformMatrix4fv(U.V, false, m); gl.uniform1f(U.F, 0); draw(models[Scene.showcase]);
    }

    const dy = c.yaw - py, dp = c.pitch - pp; py = c.yaw; pp = c.pitch;
    lagX += (Math.max(-.6, Math.min(.6, dy*9)) - lagX)*Math.min(1, dt*7); lagY += (Math.max(-.6, Math.min(.6, dp*9)) - lagY)*Math.min(1, dt*7);
    if (v.gun) {
      gl.clear(gl.DEPTH_BUFFER_BIT);
      const k = amp*v.bob, modern = v.bobStyle === 'modern', on = v.bobStyle !== 'off';
      const bx = on && modern ? Math.sin(walk)*.012*k : 0, by = on && modern ? -Math.abs(Math.cos(walk))*.012*k : 0, bz = on && !modern ? Math.sin(walk*2)*.02*k : 0;
      const G = M.chain(
        M.s(v.left ? -1 : 1, 1, 1),
        M.t(.19 + v.ox*.02 + bx + lagX*.05*v.sway*(v.left ? -1 : 1), -.2 + v.oy*.02 + by - lagY*.04*v.sway, -.56 - v.oz*.02 + bz + Scene.kick*.045),
        M.ry(.07 + lagX*.1*v.sway*(v.left ? -1 : 1)), M.rx(.035 + lagY*.09*v.sway + Scene.kick*.03 + Math.sin(time*1.3)*.003));
      gl.uniformMatrix4fv(U.P, false, M.persp(vert(v.gunFov), asp, .02, 10)); gl.uniformMatrix4fv(U.V, false, G);
      gl.uniform1f(U.F, 0); gl.uniform1f(U.B, Scene.flash*.18); draw(gun);
    }
    Scene.kick *= Math.pow(.0004, dt); Scene.flash *= Math.pow(.0000001, dt);
  };
})();
