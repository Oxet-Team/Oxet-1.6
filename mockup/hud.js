/* In-match HUD, crosshair, radar and the drag-and-drop HUD editor. */
'use strict';
const $ = (q, el = document) => el.querySelector(q);
const $$ = (q, el = document) => [...el.querySelectorAll(q)];
const esc = v => String(v).replace(/[&<>"]/g, m => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[m]));
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));

// ---------- saved state ----------
const store = {
  get(k, d) { try { return JSON.parse(localStorage.getItem('oxet.' + k)) ?? d; } catch { return d; } },
  set(k, v) { try { localStorage.setItem('oxet.' + k, JSON.stringify(v)); } catch { /* private mode: settings last until reload */ } },
};
const S = {};
const Look = {
  now: 'modern',
  key: k => Look.now === 'original' ? k + '.original' : k,
  // Point the defaults at this look, then load what the player changed in it.
  load(name) {
    Look.now = name; store.set('look', name);
    for (const id in ROWS) DEFAULTS[id] = ROWS[id].def = LOOKS[name].set[id] ?? ROWS[id].base;
    DEFAULTS.look = ROWS.look.def = name;
    Object.assign(S, DEFAULTS, Object.fromEntries(Object.entries(store.get(Look.key('settings'), {})).filter(([k]) => k in DEFAULTS && k !== 'look')));
    layout = store.get(Look.key('layout'), null) || copy(LAYOUTS.classic);
  },
  // Volume, mouse and screen settings are the same in both looks.
  use(name) {
    if (!LOOKS[name] || name === Look.now) return;
    const keep = Object.fromEntries(SHARED.flatMap(c => SETTINGS[c].rows).map(x => [x.id, S[x.id]]));
    Look.load(name); Object.assign(S, keep); saveSettings();
  },
};
const isOld = () => Look.now === 'original';

// The colour a setting really uses: the player's own choice, the colour it copies, or the menu theme's.
const col = id => S[id] || (ROWS[id].follow ? col(ROWS[id].follow) : getComputedStyle(document.documentElement).getPropertyValue(ROWS[id].theme).trim());
const fade = (hex, a) => { const n = parseInt(hex.slice(1), 16); return `rgba(${n >> 16},${n >> 8 & 255},${n & 255},${a/100})`; };

// ---------- HUD layout ----------
// x and y are fractions of the screen; ax and ay say which corner of the element sits there.
const ELEMENTS = { health: 'Health', armor: 'Armour', clock: 'Round clock', money: 'Money', ammo: 'Ammo', radar: 'Radar', status: 'Status icons', kills: 'Killfeed', chat: 'Chat', score: 'Score' };
const L = (x, y, ax, ay) => ({ x, y, ax, ay, s: 1, a: 1, on: true });
const LAYOUTS = {
  classic: { health: L(.012,.982,0,1), armor: L(.135,.982,0,1), clock: L(.5,.982,.5,1), money: L(.988,.905,1,1), ammo: L(.988,.982,1,1), radar: L(.012,.022,0,0), status: L(.012,.5,0,.5), kills: L(.988,.03,1,0), chat: L(.012,.87,0,1), score: L(.5,.018,.5,0) },
  centred: { health: L(.4,.86,1,1), armor: L(.4,.925,1,1), clock: L(.5,.1,.5,0), money: L(.6,.925,0,1), ammo: L(.6,.86,0,1), radar: L(.012,.022,0,0), status: L(.5,.93,.5,1), kills: L(.988,.03,1,0), chat: L(.012,.97,0,1), score: L(.5,.018,.5,0) },
  minimal: { health: L(.012,.982,0,1), armor: { ...L(.125,.982,0,1), on: false }, clock: L(.5,.018,.5,0), money: L(.988,.022,1,0), ammo: L(.988,.982,1,1), radar: { ...L(.012,.022,0,0), on: false }, status: L(.012,.5,0,.5), kills: L(.988,.09,1,0), chat: L(.012,.9,0,1), score: { ...L(.5,.018,.5,0), on: false } },
};
const copy = o => JSON.parse(JSON.stringify(o));
let layout; Look.load(store.get('look', 'modern') === 'original' ? 'original' : 'modern');

// ---------- pretend game ----------
const G = {
  in: false, team: 'CT', hp: 100, ap: 100, money: 3450, clip: 30, reserve: 90, time: 105, ct: 7, t: 5, server: SERVERS[0],
  kills: [], chat: [], reloading: 0, spread: 0, hurt: 0,
};
const say = (who, text, o = {}) => { G.chat.push({ who, text, at: performance.now(), ...o }); if (G.chat.length > 30) G.chat.shift(); };
const kill = (a, v, w, hs) => { G.kills.push({ a, v, w, hs, at: performance.now() }); if (G.kills.length > 12) G.kills.shift(); };
function seedGame() {
  G.kills = []; G.chat = [];
  kill('mortar', 'tabasco', 'rifle', true); kill(ME, 'zubr', 'rifle', false); kill('kefir', 'Sunday', 'sniper', false);
  say('kefir', 'two long, one tunnels'); say('Old Marek', 'Enemy spotted.', { radio: true }); say('mortar', 'nice shot'); say('nine lives', 'Need backup.', { radio: true });
}
const teamOf = n => (PLAYERS.find(p => p.n === n) || {}).team;

// ---------- HUD drawing ----------
const hud = $('#hud'), xhair = $('#xhair');
function buildHud() {
  hud.innerHTML = Object.keys(ELEMENTS).map(k => `<div class="he he-${k}" data-el="${k}"></div>`).join('');
  $('.he-radar').innerHTML = '<canvas width="320" height="320"></canvas>';
  placeHud(); drawHud(true);
}
function placeHud() {
  // Shrink the HUD when there is little room, so parts never overlap in a small window or beside the settings panel.
  const room = hud.clientWidth ? Math.min(1, hud.clientWidth / (74 * parseFloat(getComputedStyle(document.documentElement).fontSize))) : 1;
  for (const k in layout) {
    const e = $('.he-' + k), p = layout[k], sc = p.s * (['kills', 'chat'].includes(k) ? clamp(room * 1.3, .75, 1) : room * S.hScale / 100);
    e.style.left = p.x*100 + '%'; e.style.top = p.y*100 + '%';
    e.style.transformOrigin = `${p.ax*100}% ${p.ay*100}%`;
    e.style.transform = `translate(${-p.ax*100}%, ${-p.ay*100}%) scale(${sc})`;
    e.style.opacity = p.a;
    e.classList.toggle('right', p.ax === 1); e.classList.toggle('mid', p.ax === .5);
    const hiddenBySetting = (k === 'radar' && !S.rShow) || (k === 'score' && !S.hAlive);
    e.classList.toggle('off', !p.on || hiddenBySetting);
  }
  hud.classList.toggle('back', S.hBack);
}
const cache = {};
function put(k, html) { if (cache[k] !== html) { cache[k] = html; $('.he-' + k).innerHTML = html; } }
const stat = (ic, n, max, low) => `<div class="stat ${low && S.hLow ? 'low' : ''}">${icon(ic)}<b>${n}</b>${S.hBars && max ? `<i class="bar"><u style="width:${clamp(n/max*100, 0, 100)}%"></u></i>` : ''}</div>`;
function drawHud(force) {
  if (force) for (const k in cache) delete cache[k];
  const now = performance.now(), mm = Math.max(0, Math.ceil(G.time)), editing = App.screen === 'hudedit';
  put('health', stat('health', G.hp, 100, G.hp <= 25)); put('armor', stat('armor', G.ap, 100, false));
  put('clock', `<div class="stat ${mm <= 10 && S.hLow ? 'low' : ''}">${icon('clock')}<b>${Math.floor(mm/60)}:${String(mm % 60).padStart(2, '0')}</b></div>`);
  put('money', `<div class="stat money"><b>$${G.money}</b></div>`);
  put('ammo', `<div class="stat ${G.clip <= 6 && S.hLow ? 'low' : ''}"><b>${G.clip}</b><small>${G.reserve}</small>${icon('ammo')}${S.hBars ? `<i class="bar"><u style="width:${G.clip/30*100}%"></u></i>` : ''}</div>`);
  put('status', `<div class="sicons">${icon('cart')}${G.team === 'T' ? icon('bomb') : ''}</div>`);
  const alive = t => PLAYERS.filter(p => p.team === t && !p.dead).length;
  put('score', `<div class="score"><span class="ct">${alive('CT')} alive</span><b class="ct">${G.ct}</b><b class="t">${G.t}</b><span class="t">${alive('T')} alive</span></div>`);
  const list = G.kills.filter(k => editing || now - k.at < S.kTime*1000).slice(-S.kMax);
  put('kills', `<div class="kills ${S.kStyle}">${list.map(k => `<p class="${S.kOwn && k.a === ME ? 'own' : ''}"><span class="${teamOf(k.a)}">${esc(k.a)}</span>${icon(k.w)}${k.hs ? icon('head', 'hs') : ''}<span class="${teamOf(k.v)}">${esc(k.v)}</span></p>`).join('')}</div>`);
  const lines = G.chat.filter(l => (S.cRadio || !l.radio) && (!S.hChatFade || editing || now - l.at < 9000)).slice(-S.cLines);
  put('chat', `<div class="chat">${lines.map(l => l.sys ? `<p class="sys">${esc(l.text)}</p>` : `<p class="${l.radio ? 'rad' : ''}"><span class="${teamOf(l.who)}">${esc(l.who)}</span>${l.radio ? ' (RADIO)' : ''}: ${esc(l.text)}</p>`).join('')}</div>`);
}

// ---------- crosshair ----------
function crosshairSvg(spread = 0, cfg = S) {
  const { xStyle, xSize, xGap, xThick, xOutline: o, xDot, xColour, xAlpha } = cfg, g = xGap + spread, th = xThick, parts = [];
  const rect = (x, y, w, h, k = xColour) => parts.push([x, y, w, h, k]);
  if (xStyle === 'cross' || xStyle === 't') {
    rect(-g - xSize, -th/2, xSize, th); rect(g, -th/2, xSize, th); rect(-th/2, g, th, xSize);
    if (xStyle === 'cross') rect(-th/2, -g - xSize, th, xSize);
  }
  if (xDot || xStyle === 'dot') { const d = xStyle === 'dot' ? Math.max(2, xSize/2) : th; rect(-d/2, -d/2, d, d, xStyle === 'dot' ? xColour : col('xDotColour')); }
  const ring = xStyle === 'circle' ? r => `<circle r="${xSize + g}" fill="none" stroke="${r.c}" stroke-width="${r.w}"/>` : () => '';
  const out = o ? ring({ c: cfg.xOutColour, w: th + o*2 }) + parts.map(p => `<rect x="${p[0]-o}" y="${p[1]-o}" width="${p[2]+o*2}" height="${p[3]+o*2}" fill="${cfg.xOutColour}"/>`).join('') : '';
  return `<g opacity="${xAlpha/100}">${out}${ring({ c: xColour, w: th })}${parts.map(p => `<rect x="${p[0]}" y="${p[1]}" width="${p[2]}" height="${p[3]}" fill="${p[4]}"/>`).join('')}</g>`;
}
let lastX = '';
function drawCrosshair() {
  const svg = crosshairSvg(S.xDynamic ? Math.round(G.spread*2)/2 : 0);
  if (svg !== lastX) { lastX = svg; xhair.innerHTML = svg; }
}
const xhairCode = () => ['OX1', Object.keys(SETTINGS.crosshair.rows[0].options).indexOf(S.xStyle), S.xSize, S.xGap, S.xThick, +S.xDot, S.xAlpha, S.xOutline, +S.xDynamic, S.xColour.slice(1)].join('-');
function readXhairCode(code) {
  const p = code.trim().split('-'), styles = Object.keys(SETTINGS.crosshair.rows[0].options);
  if (p.length !== 10 || p[0] !== 'OX1' || !styles[p[1]] || !/^[0-9a-f]{6}$/i.test(p[9]) || p.slice(1, 9).some(v => v === '' || isNaN(v))) return null;
  const row = id => SETTINGS.crosshair.rows.find(x => x.id === id), lim = (id, v) => clamp(+v, row(id).min, row(id).max);
  return { xStyle: styles[p[1]], xSize: lim('xSize', p[2]), xGap: lim('xGap', p[3]), xThick: lim('xThick', p[4]), xDot: p[5] === '1', xAlpha: lim('xAlpha', p[6]), xOutline: lim('xOutline', p[7]), xDynamic: p[8] === '1', xColour: '#' + p[9].toLowerCase() };
}

// ---------- radar ----------
const MATES = [[-1.7, -6.2, 'kefir'], [-9, 5, 'Old Marek'], [5, 9, 'nine lives']];
function drawRadar() {
  const cv = $('.he-radar canvas'); if (cv && !$('.he-radar').classList.contains('off')) radarInto(cv, Scene.cam);
}
function radarInto(cv, cam) {
  const g = cv.getContext('2d'), R = 160, k = 8.5*S.rZoom/100;
  g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, 320, 320); g.save();
  g.beginPath(); S.rShape === 'round' ? g.arc(R, R, 154, 0, 7) : g.rect(4, 4, 312, 312); g.clip();
  g.fillStyle = fade(S.rBg, S.rAlpha); g.fillRect(0, 0, 320, 320);
  g.translate(R, R); if (S.rRotate) g.rotate(cam.yaw); g.scale(k, k); g.translate(-cam.x, -cam.z);
  if (S.rMap) {
    g.fillStyle = fade(S.rFloor, 34); g.fillRect(-12, -14, 24, 28.5); g.fillRect(-3, -27, 6, 13); g.fillRect(-10, -33, 20, 6);
    g.fillStyle = fade(S.rWall, 85); for (const w of Scene.map.walls) g.fillRect(w[0]-w[2]/2, w[1]-w[3]/2, w[2], w[3]);
    g.fillStyle = 'rgba(150,112,62,.95)'; for (const b of Scene.map.boxes) g.fillRect(b[0]-b[2]/2, b[1]-b[3]/2, b[2], b[3]);
  }
  g.restore(); g.save(); g.translate(R, R);
  const turn = S.rRotate ? cam.yaw : 0, lim = 142, q = S.rIcon/100, mate = col('rMate');
  g.font = '22px Tahoma, sans-serif'; g.textAlign = 'center';
  for (const [x, z, n] of MATES) {
    let dx = (x - cam.x)*k, dy = (z - cam.z)*k; [dx, dy] = [dx*Math.cos(turn) - dy*Math.sin(turn), dx*Math.sin(turn) + dy*Math.cos(turn)];
    const d = Math.hypot(dx, dy), f = S.rShape === 'round' ? (d > lim ? lim/d : 1) : Math.min(1, lim/Math.max(Math.abs(dx), Math.abs(dy), 1)); dx *= f; dy *= f;
    g.fillStyle = '#000'; g.beginPath(); g.arc(dx, dy, 9*q, 0, 7); g.fill(); g.fillStyle = mate; g.beginPath(); g.arc(dx, dy, 7*q, 0, 7); g.fill();
    if (S.rNames) { g.lineWidth = 4; g.strokeStyle = 'rgba(0,0,0,.8)'; g.strokeText(n, dx, dy - 14); g.fillStyle = '#fff'; g.fillText(n, dx, dy - 14); }
  }
  if (!S.rMap) {
    // The old dish: rings, cross lines and a dot for me.
    g.strokeStyle = fade(col('rEdge'), 55); g.lineWidth = 2; for (const c of [50, 102]) { g.beginPath(); g.arc(0, 0, c, 0, 7); g.stroke(); }
    g.beginPath(); g.moveTo(-154, 0); g.lineTo(154, 0); g.moveTo(0, -154); g.lineTo(0, 154); g.stroke();
    g.fillStyle = S.rMe; g.fillRect(-5*q, -5*q, 10*q, 10*q);
  } else {
  g.rotate(S.rRotate ? 0 : -cam.yaw);
  g.fillStyle = 'rgba(255,255,255,.16)'; g.beginPath(); g.moveTo(0, 0); g.lineTo(-95, -118); g.lineTo(95, -118); g.fill();
  g.scale(q, q); g.fillStyle = S.rMe; g.strokeStyle = '#000'; g.lineWidth = 3; g.beginPath(); g.moveTo(0, -13); g.lineTo(9, 10); g.lineTo(0, 5); g.lineTo(-9, 10); g.closePath(); g.stroke(); g.fill();
  }
  g.restore();
  g.lineWidth = 4; g.strokeStyle = col('rEdge'); g.globalAlpha = .75; g.beginPath(); S.rShape === 'round' ? g.arc(R, R, 156, 0, 7) : g.rect(3, 3, 314, 314); g.stroke(); g.globalAlpha = 1;
}

// ---------- small flat previews for the settings window ----------
const Preview = {
  crosshair: () => `<div class="pv split">${[25, 75].map(x => `<svg class="pvx" style="left:${x}%" aria-hidden="true">${crosshairSvg()}</svg>`).join('')}</div>`,
  hud() {
    const txt = { health: '100', armor: '100', clock: '1:45', money: '$3450', ammo: '30', score: '7  5', status: '', radar: '', kills: '', chat: '' };
    return `<div class="pv mini ${S.hBack ? 'back' : ''}" >${Object.entries(layout).filter(([k, p]) => p.on && !(k === 'radar' && !S.rShow) && !(k === 'score' && !S.hAlive)).map(([k, p]) => `<span class="m-${k}" style="left:${p.x*100}%;top:${p.y*100}%;opacity:${p.a};transform-origin:${p.ax*100}% ${p.ay*100}%;transform:translate(${-p.ax*100}%,${-p.ay*100}%) scale(${p.s*(['kills', 'chat'].includes(k) ? 1 : S.hScale/100)})">${txt[k]}${S.hBars && ['health', 'armor', 'ammo'].includes(k) ? '<i></i>' : ''}</span>`).join('')}</div>`;
  },
  weapon() {
    const k = Math.tan(74*Math.PI/360) / Math.tan(S.gFov*Math.PI/360) * (1 - S.gZ*.03);
    return `<div class="pv"><svg viewBox="0 0 160 90" aria-hidden="true"><g transform="${S.gHand === 'left' ? 'translate(160 0) scale(-1 1) ' : ''}translate(${S.gX*3} ${-S.gY*3}) translate(80 45) scale(${k}) translate(-80 -45)">
      <path fill="#50658a" d="M79 104l5-24 13 2 1 22z"/><path fill="#45483a" d="M84 81l4-13 9 1-1 14z"/><path fill="#1d2021" d="M99 74l9 6-1 24H96z"/>
      <path fill="#2c3032" d="M89.500 51h1.800v7h-1.800zM87.500 55l7 2 2 6-6-1z"/><path fill="#a4502a" d="M91 60l5-3.500 5 2-3 14z"/>
      <path fill="#34393b" d="M97 63l5-4.500L124 75l3 9v20h-19V88L97 73z"/><path fill="#4a5153" d="M97 63l5-4.500L124 75l-8 4z"/><path fill="#a4502a" d="M117 83l9-2 14 23h-23z"/></g>
      <path stroke="${S.xColour}" d="M80 41v2.500M80 46.500V49M76 45h2.500M81.500 45H84"/></svg></div>`;
  },
  radar: () => '<div class="pv flat"><canvas width="320" height="320" aria-hidden="true"></canvas></div>',
  killfeed: () => `<div class="pv flat feed"><div class="kills ${S.kStyle}">${[['mortar', 'tabasco', 'rifle', 1], [ME, 'zubr', 'rifle', 0], ['kefir', 'Sunday', 'sniper', 0]].slice(-S.kMax).map(k => `<p class="${S.kOwn && k[0] === ME ? 'own' : ''}"><span class="${teamOf(k[0])}">${k[0]}</span>${icon(k[2])}${k[3] ? icon('head', 'hs') : ''}<span class="${teamOf(k[1])}">${k[1]}</span></p>`).join('')}</div>
      <div class="chat"><p><span class="CT">kefir</span>: two long</p>${S.cRadio ? '<p class="rad"><span class="CT">Old Marek</span> (RADIO): Enemy spotted.</p>' : ''}<p class="sys">zubr is joining</p></div></div>`,
  note: { crosshair: 'Actual size, on light and dark', weapon: 'Walking and sway show in a match' },
  draw() {
    const el = $('#set-pv'); if (!el) return;
    const on = !UI.setq && SETTINGS[UI.cat].preview; el.hidden = !on; if (!on) return;
    el.innerHTML = Preview[UI.cat]() + (Preview.note[UI.cat] ? `<p>${Preview.note[UI.cat]}</p>` : '');
    if (UI.cat === 'radar') { const cv = $('canvas', el); cv.style.opacity = S.rShow ? 1 : .15; radarInto(cv, { x: 0, z: -1, yaw: .35 }); }
  },
};

// ---------- HUD editor ----------
const Editor = {
  sel: null, drag: null,
  open() { hud.classList.add('editing'); this.pick('health'); },
  close() { hud.classList.remove('editing'); $('#editor').innerHTML = ''; $$('.he.sel').forEach(e => e.classList.remove('sel')); this.sel = null; },
  save() { store.set(Look.key('layout'), layout); },
  pick(k) {
    this.sel = k; $$('.he').forEach(e => e.classList.toggle('sel', e.dataset.el === k));
    const p = layout[k];
    $('#editor').innerHTML = `<div class="guides"><i class="v"></i><i class="h"></i></div>
      <section class="win edbox" aria-label="HUD editor"><header><h2>Edit HUD</h2><button class="btn primary" data-act="ed-done">Done</button></header>
      <div class="edbody"><div class="chips" role="group" aria-label="Element">${Object.entries(ELEMENTS).map(([id, n]) => `<button class="chip ${id === k ? 'on' : ''} ${layout[id].on ? '' : 'dim'}" data-act="ed-pick" data-v="${id}" aria-pressed="${id === k}">${n}</button>`).join('')}</div>
      <div class="row"><label for="ed-on">Show ${ELEMENTS[k].toLowerCase()}</label><input type="checkbox" class="sw" id="ed-on" ${p.on ? 'checked' : ''}></div>
      <div class="row"><label for="ed-s">Size</label><span class="ctl"><input type="range" id="ed-s" min="50" max="200" step="5" value="${Math.round(p.s*100)}"><output>${Math.round(p.s*100)}%</output></span></div>
      <div class="row"><label for="ed-a">Opacity</label><span class="ctl"><input type="range" id="ed-a" min="20" max="100" step="5" value="${Math.round(p.a*100)}"><output>${Math.round(p.a*100)}%</output></span></div>
      <div class="row"><span>Start from</span><span class="ctl">${[['classic', 'Classic'], ['centred', 'Centred'], ['minimal', 'Minimal']].map(([v, n]) => `<button class="btn" data-act="ed-preset" data-v="${v}">${n}</button>`).join('')}</span></div>
      <p class="hint">Drag anything on screen to move it. Arrow keys nudge it. It snaps to the middle and the edges.</p></div></section>`;
    $('#ed-on').onchange = e => { p.on = e.target.checked; this.done(); };
    for (const [id, key] of [['#ed-s', 's'], ['#ed-a', 'a']]) $(id).oninput = e => { p[key] = e.target.value/100; e.target.nextElementSibling.textContent = e.target.value + '%'; paintRange(e.target); placeHud(); this.save(); };
    $$('#editor input[type=range]').forEach(paintRange); Win.settle();
  },
  done() { placeHud(); this.save(); this.pick(this.sel); },
  // Choose the anchor from where the element sits, so it stays put on other resolutions.
  anchor(k, left, top, w, h, W, H, snap) {
    const p = layout[k], cx = (left + w/2)/W, cy = (top + h/2)/H, near = 10;
    if (snap) {
      if (Math.abs(left + w/2 - W/2) < near) left = W/2 - w/2; else if (Math.abs(left - W*.012) < near) left = W*.012; else if (Math.abs(left + w - W*.988) < near) left = W*.988 - w;
      if (Math.abs(top + h/2 - H/2) < near) top = H/2 - h/2; else if (Math.abs(top - H*.022) < near) top = H*.022; else if (Math.abs(top + h - H*.982) < near) top = H*.982 - h;
    }
    left = clamp(left, 0, W - w); top = clamp(top, 0, H - h);
    p.ax = cx < .38 ? 0 : cx > .62 ? 1 : .5; p.ay = cy < .38 ? 0 : cy > .62 ? 1 : .5;
    p.x = (left + w*p.ax)/W; p.y = (top + h*p.ay)/H;
    $('.guides .v').classList.toggle('on', Math.abs(left + w/2 - W/2) < 1); $('.guides .h').classList.toggle('on', Math.abs(top + h/2 - H/2) < 1);
    placeHud();
  },
};
hud.addEventListener('pointerdown', e => {
  if (App.screen !== 'hudedit') return;
  const el = e.target.closest('.he'); if (!el) return;
  e.preventDefault(); Editor.pick(el.dataset.el);
  const b = el.getBoundingClientRect(); Editor.drag = { k: el.dataset.el, dx: e.clientX - b.left, dy: e.clientY - b.top, w: b.width, h: b.height };
  hud.setPointerCapture(e.pointerId);
});
hud.addEventListener('pointermove', e => {
  const d = Editor.drag; if (!d) return;
  const h = hud.getBoundingClientRect(); Editor.anchor(d.k, e.clientX - h.left - d.dx, e.clientY - h.top - d.dy, d.w, d.h, h.width, h.height, true);
});
const endDrag = () => { if (Editor.drag) { Editor.drag = null; Editor.save(); $$('.guides i').forEach(i => i.classList.remove('on')); } };
hud.addEventListener('pointerup', endDrag); hud.addEventListener('pointercancel', endDrag);
