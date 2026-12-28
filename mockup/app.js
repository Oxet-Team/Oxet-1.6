/* Navigation, input and the pretend match. */
'use strict';
const screenEl = $('#screen'), stage = $('#stage'), root = document.documentElement;

const App = {
  screen: 'menu', previewing: false, from: null,
  go(name, opt = {}) {
    const prev = this.screen;
    if (['match', 'buy', 'score', 'radio', 'roundend', 'spectate', 'team', 'class'].includes(name) && !G.in) startGame();
    if (prev === 'hudedit' && name !== 'hudedit') Editor.close();
    if (name === 'settings' || name === 'hudedit') { if (prev !== 'settings' && prev !== 'hudedit') this.from = prev; }
    clearTimeout(this.timer); this.screen = name; stage.dataset.screen = name;
    if (name === 'buy') { UI.buyCat = opt.cat ?? null; UI.buyHover = null; }
    this.render();
    if (name === 'hudedit') Editor.open();
    if (name === 'loading') runLoading();
    if (name === 'roundend') this.timer = setTimeout(() => { if (App.screen === 'roundend') { G.ct++; newRound(); App.go('match'); } }, 4200);
    $$('#jump [data-jump]').forEach(b => b.classList.toggle('on', b.dataset.jump === name));
  },
  render() {
    screenEl.innerHTML = Screens[this.screen]();
    if (this.screen === 'servers') this.servers();
    if (this.screen === 'settings') this.settingsReady();
    if (this.screen === 'newgame') $$('input[type=range]', screenEl).forEach(paintRange);
    this.hudState();
    const f = $('[autofocus]', screenEl) || $('.win button:not(.x), .win input', screenEl); if (f && this.screen !== 'settings') f.focus({ preventScroll: true });
  },
  hudState() {
    const s = this.screen, prev = s === 'settings' && (UI.setq || SETTINGS[UI.cat].preview);
    this.previewing = !!prev;
    const showHud = prev || ['match', 'buy', 'radio', 'hudedit', 'roundend', 'score'].includes(s);
    hud.classList.toggle('show', !!showHud); hud.classList.toggle('dim', s === 'score');
    xhair.classList.toggle('show', !!prev || ['match', 'radio'].includes(s));
    Scene.view.gun = !!prev || ['match', 'buy', 'radio', 'hudedit', 'score', 'roundend', 'spectate'].includes(s);
    Scene.showcase = s === 'team' ? 'CT' : s === 'class' ? G.team : null;
    // While settings are open the HUD moves into the visible part of the screen, so nothing hides behind the panel.
    const p = $('.settings'); hud.style.left = p && prev ? (p.getBoundingClientRect().right - stage.getBoundingClientRect().left) + 'px' : 0;
    placeHud(); drawHud(true);
  },
  servers() { $('#sv-table').innerHTML = Screens.serverRows(); $('#sv-detail').innerHTML = Screens.serverDetail(); },
  settingsReady() { $$('.settings input[type=range]').forEach(paintRange); },
  settingsRows() { $('#set-rows').innerHTML = Screens.settingRows(); $('#set-rows').scrollTop = 0; $$('.settings nav button').forEach(b => { if (b.dataset.v === UI.cat && !UI.setq) b.setAttribute('aria-current', 'page'); else b.removeAttribute('aria-current'); }); $('#set-foot .btn').textContent = 'Reset ' + (UI.setq ? 'these results' : 'this section'); $('#set-foot .cvar').textContent = ''; this.settingsReady(); this.hudState(); },
  back() {
    const s = this.screen;
    if (s === 'match' || s === 'spectate') return this.go('menu');
    if (s === 'menu') return G.in ? this.go('match') : null;
    if (s === 'loading') return acts['cancel-load']();
    if (s === 'settings' || s === 'hudedit') return this.go(this.from && this.from !== 'loading' ? this.from : 'menu');
    if (s === 'servers' || s === 'newgame') return this.go('menu');
    this.go(G.in ? 'match' : 'menu');
  },
};

// ---------- settings ----------
function applySettings() {
  const v = Scene.view;
  Object.assign(v, { fov: S.fov, horplus: S.wide, gunFov: S.gFov, ox: S.gX, oy: S.gY, oz: S.gZ, left: S.gHand === 'left', sway: S.gSway/100, bob: S.gBob/100, bobStyle: S.gBobStyle });
  root.dataset.theme = S.theme; root.style.setProperty('--xhair', S.xColour); root.style.setProperty('--ui', S.uiScale/100);
  $('#scene').style.filter = S.bright === 100 ? '' : `brightness(${S.bright/100})`;
  placeHud(); drawHud(true);
}
function setValue(id, val, from) {
  const row = Object.values(SETTINGS).flatMap(k => k.rows).find(x => x.id === id);
  if (row.type === 'range') { val = Number(val); if (Number.isNaN(val)) return; val = clamp(val, row.min, row.max); }
  S[id] = val; saveSettings(); applySettings();
  const el = $(`[data-row="${id}"]`); if (!el) return;
  $$('[data-set]', el).forEach(i => { if (i === from && i.type !== 'range') return; if (i.type === 'checkbox') i.checked = val; else i.value = val; if (i.type === 'range') paintRange(i); });
  $$('[data-act=set-opt]', el).forEach(b => b.setAttribute('aria-pressed', String(val) === b.dataset.v));
  $('.undo', el).classList.toggle('gone', val === row.def);
  const code = $('#x-code'); if (code && row.cat === 'crosshair') code.value = xhairCode();
  if (id === 'uiScale') App.hudState();
}
function saveSettings() { const diff = {}; for (const k in S) if (S[k] !== DEFAULTS[k]) diff[k] = S[k]; store.set('settings', diff); }
function paintRange(i) { i.style.setProperty('--p', (i.value - i.min)/(i.max - i.min)*100 + '%'); }
const profileCode = () => { const d = {}; for (const k in S) if (S[k] !== DEFAULTS[k]) d[k] = S[k]; return JSON.stringify({ oxet: 1, settings: d, layout: Object.fromEntries(Object.entries(layout).map(([k, p]) => [k, [+p.x.toFixed(3), +p.y.toFixed(3), p.ax, p.ay, p.s, p.a, +p.on]])) }); };
function readProfile(txt) {
  const o = JSON.parse(txt); if (o.oxet !== 1) throw 0;
  const rows = Object.values(SETTINGS).flatMap(k => k.rows), next = { ...DEFAULTS };
  for (const x of rows) { const v = (o.settings || {})[x.id]; if (v === undefined) continue;
    if (x.type === 'range' && typeof v === 'number') next[x.id] = clamp(v, x.min, x.max);
    if (x.type === 'toggle' && typeof v === 'boolean') next[x.id] = v;
    if (x.type === 'select' && Object.hasOwn(x.options, v)) next[x.id] = v;
    if (x.type === 'colour' && /^#[0-9a-f]{6}$/i.test(v)) next[x.id] = v; }
  const lay = copy(LAYOUTS.classic);
  for (const k in lay) { const p = (o.layout || {})[k]; if (Array.isArray(p) && p.length === 7 && p.every(Number.isFinite)) lay[k] = { x: clamp(p[0], 0, 1), y: clamp(p[1], 0, 1), ax: clamp(p[2], 0, 1), ay: clamp(p[3], 0, 1), s: clamp(p[4], .5, 2), a: clamp(p[5], .2, 1), on: !!p[6] }; }
  Object.assign(S, next); layout = lay;
}
async function copyText(t, field) { try { await navigator.clipboard.writeText(t); } catch { if (field) { field.select(); document.execCommand('copy'); } } toast('Copied'); }

// ---------- messages ----------
let toastT; function toast(m) { const e = $('#toast'); e.textContent = m; e.classList.add('on'); clearTimeout(toastT); toastT = setTimeout(() => e.classList.remove('on'), 2200); }
let dlgBack = null;
function dialog({ title, body, buttons }) {
  dlgBack = document.activeElement;
  $('#dialog').innerHTML = `<div class="shade"></div><section class="win dlg" role="dialog" aria-modal="true" aria-label="${title}"><h2>${title}</h2>${body}<footer>${buttons.map((b, i) => `<button class="btn ${b.primary ? 'primary' : ''}" data-b="${i}">${b.label}</button>`).join('')}</footer></section>`;
  $$('#dialog [data-b]').forEach(b => b.onclick = () => { const f = buttons[b.dataset.b].run; const keep = f && f() === false; if (!keep) closeDialog(); });
  ($('#dialog input') || $('#dialog .primary') || $('#dialog button')).focus();
}
function closeDialog() { $('#dialog').innerHTML = ''; if (dlgBack && dlgBack.isConnected) dlgBack.focus(); }

// ---------- joining ----------
function join(id, step = 0) {
  const v = SERVERS[id];
  if (step < 1 && v.locked) return dialog({ title: 'This server has a password', body: `<p>${esc(v.name)}</p><input type="password" id="pw" aria-label="Server password" autocomplete="off"><p class="err" id="pw-e"></p>`, buttons: [{ label: 'Join', primary: true, run: () => { if (!$('#pw').value) { $('#pw-e').textContent = 'Type the password first. In this mockup, anything works.'; $('#pw').focus(); return false; } setTimeout(() => join(id, 1)); } }, { label: 'Cancel' }] });
  if (step < 2 && v.players >= v.max) return dialog({ title: 'Server is full', body: `<p>${esc(v.name)} has ${v.players} of ${v.max} players. Oxet can wait and join when someone leaves.</p>`, buttons: [{ label: 'Wait for a slot', primary: true, run: () => { toast('Waiting for a slot'); setTimeout(() => { if (App.screen === 'servers') join(id, 2); }, 2500); } }, { label: 'Cancel' }] });
  if (v.vac && !store.get('vacOk', false)) return dialog({ title: 'This server uses VAC', body: `<p>Oxet replaces one of the game's files. It gives you no advantage, but nobody can promise that VAC will never act on it. VAC bans are permanent.</p><label class="chk"><input type="checkbox" id="vac-no">Don't ask again</label>`, buttons: [{ label: 'Join anyway', run: () => { if ($('#vac-no').checked) store.set('vacOk', true); setTimeout(() => load(id)); } }, { label: "Don't join", primary: true }] });
  load(id);
}
function load(id) { G.in = false; G.server = SERVERS[id]; UI.history = [id, ...UI.history.filter(x => x !== id)].slice(0, 6); store.set('history', UI.history); App.go('loading'); }
function runLoading() {
  const t0 = performance.now(), files = 14, mb = 23.6;
  (function tick() {
    if (App.screen !== 'loading') return;
    const p = (performance.now() - t0)/5200, bar = $('#ld-bar'); if (!bar) return;
    if (p < .15) { $('#ld-step').textContent = 'Connecting'; bar.style.width = p*60 + '%'; }
    else if (p < .8) { const q = (p - .15)/.65; $('#ld-step').textContent = 'Downloading files this server needs'; $('#ld-info').textContent = `${Math.max(1, Math.ceil(files*(1 - q)))} files left, ${(mb*q).toFixed(1)} of ${mb} MB, 6.9 MB/s`; bar.style.width = 9 + q*76 + '%'; }
    else if (p < 1) { $('#ld-step').textContent = 'Loading ' + G.server.map; $('#ld-info').innerHTML = '&nbsp;'; bar.style.width = 85 + (p - .8)*75 + '%'; }
    else { startGame(); return App.go('team'); }
    setTimeout(tick, 60);
  })();
}
function startGame() { G.in = true; G.watch = PLAYERS[1]; seedGame(); newRound(); }
function newRound() { Object.assign(G, { hp: 100, ap: 100, clip: 30, reserve: 90, time: 105, reloading: 0 }); }

// ---------- actions ----------
const acts = {
  go: v => App.go(v), back: () => App.back(),
  disconnect: () => dialog({ title: 'Leave this server?', body: `<p>${esc(G.server.name)}</p>`, buttons: [{ label: 'Disconnect', primary: true, run: () => { G.in = false; App.go('menu'); } }, { label: 'Stay' }] }),
  quit: () => dialog({ title: 'Quit Oxet?', body: '<p>Your settings are already saved.</p>', buttons: [{ label: 'Quit', primary: true, run: () => { toast('The game would close here'); } }, { label: 'Stay' }] }),
  join: v => join(+v),
  'sv-tab': v => { UI.tab = v; UI.sel = null; App.render(); $(`[data-act=sv-tab][data-v=${v}]`).focus(); },
  'sv-sort': v => { if (UI.sort === v) UI.dir *= -1; else { UI.sort = v; UI.dir = v === 'players' ? -1 : 1; } App.servers(); $(`[data-act=sv-sort][data-v=${v}]`).focus(); },
  'sv-refresh': () => { UI.shown = 0; (function more() { UI.shown = Math.min(SERVERS.length, UI.shown + 3); if (App.screen !== 'servers') { UI.shown = SERVERS.length; return; } App.servers(); if (UI.shown < SERVERS.length) setTimeout(more, 90); else toast(SERVERS.length + ' servers found'); })(); },
  'sv-clear': () => { Object.assign(UI, { q: '', maxPing: 0, hasPlayers: false, notFull: false, noLock: false }); App.render(); },
  'sv-fav': v => { v = +v; UI.favs = UI.favs.includes(v) ? UI.favs.filter(x => x !== v) : [...UI.favs, v]; store.set('favs', UI.favs); App.servers(); $('[data-act=sv-fav]')?.focus(); },
  'ng-map': v => { UI.newMap = v; const s = $('.maps').scrollTop; App.render(); $('.maps').scrollTop = s; $(`[data-v="${v}"]`).focus({ preventScroll: true }); },
  'ng-start': () => { G.server = { ...SERVERS[0], name: ME + "'s game", map: UI.newMap, players: 1, max: UI.newMax, ping: 5 }; G.in = false; App.go('loading'); },
  'set-cat': v => { UI.cat = v; UI.setq = ''; $('#set-q').value = ''; App.settingsRows(); },
  'set-opt': (v, b) => setValue(b.dataset.id, v),
  'set-undo': v => setValue(v, DEFAULTS[v]),
  'set-reset': () => { if (UI.cat === 'controls' && !UI.setq) KEYS.forEach((k, i) => { k[1] = KEYS0[i]; }); $$('#set-rows [data-row]').forEach(r => { S[r.dataset.row] = DEFAULTS[r.dataset.row]; }); saveSettings(); applySettings(); App.settingsRows(); toast('Back to defaults'); },
  'x-copy': () => copyText(xhairCode(), $('#x-code')),
  'x-apply': () => { const c = readXhairCode($('#x-code').value); if (!c) return toast("That isn't an Oxet crosshair code"); Object.assign(S, c); saveSettings(); applySettings(); App.settingsRows(); toast('Crosshair changed'); },
  'p-copy': () => copyText($('#p-code').value, $('#p-code')),
  'p-apply': () => { try { readProfile($('#p-code').value); } catch { return toast("That isn't an Oxet profile"); } saveSettings(); store.set('layout', layout); applySettings(); App.settingsRows(); toast('Profile in use'); },
  prof: v => { const p = PROFILES[v], theme = S.theme; Object.assign(S, DEFAULTS, p.set, { theme }); layout = copy(LAYOUTS[p.layout]); saveSettings(); store.set('layout', layout); applySettings(); App.settingsRows(); toast(p.name + ' in use'); },
  bind: (v, b) => { b.textContent = 'Press a key'; b.classList.add('wait'); binding = { i: +v, b }; },
  'cancel-load': () => { G.in = false; App.go('servers'); },
  team: v => { if (v === 'spec') return App.go('spectate'); G.team = v === 'auto' ? 'T' : v; PLAYERS[0].team = G.team; App.go('class'); },
  class: () => { newRound(); say('', `${ME} is joining the ${TEAM[G.team]}`, { sys: true }); App.go('match'); },
  'buy-cat': v => { UI.buyCat = +v; UI.buyHover = null; App.render(); $(`[data-act=buy-cat][data-v="${v}"]`)?.focus(); },
  'buy-item': v => { const i = SHOP[UI.buyCat].items[v]; if (i[1] > G.money) return toast(`You need $${i[1] - G.money} more`); G.money -= i[1]; toast('Bought ' + i[0]); App.go('match'); },
  'buy-again': () => buyKit("Bought last round's kit"), 'buy-auto': () => buyKit('Bought rifle, vest and helmet'),
  'radio-say': v => { say(ME, v + '.', { radio: true }); App.go('match'); },
  'spec-mode': (v, b) => $$('[data-act=spec-mode]').forEach(x => x.setAttribute('aria-pressed', x === b)),
  'spec-next': () => spec(1), 'spec-prev': () => spec(-1),
  'ed-pick': v => { Editor.pick(v); $(`.chip[data-v=${v}]`).focus(); }, 'ed-done': () => App.back(),
  'ed-preset': v => { layout = copy(LAYOUTS[v]); Editor.done(); },
};
function buyKit(m) { const cost = 3400; if (G.money < cost) return toast(`You need $${cost - G.money} more`); G.money -= cost; toast(m); App.go('match'); }
function spec(d) { const l = PLAYERS.filter(p => !p.dead && p.n !== ME); G.watch = l[(l.indexOf(G.watch) + d + l.length) % l.length]; App.render(); $(`[data-act=spec-${d > 0 ? 'next' : 'prev'}]`).focus(); }

stage.addEventListener('click', e => { const b = e.target.closest('[data-act]'); if (b) acts[b.dataset.act]?.(b.dataset.v, b); });
const pickServer = id => { UI.sel = id; $$('[data-server]').forEach(r => { const on = +r.dataset.server === id; r.classList.toggle('sel', on); r.setAttribute('aria-selected', on); }); $('#sv-detail').innerHTML = Screens.serverDetail(); };
screenEl.addEventListener('click', e => { const r = e.target.closest('[data-server]'); if (r) pickServer(+r.dataset.server); });
screenEl.addEventListener('dblclick', e => { const r = e.target.closest('[data-server]'); if (r) join(+r.dataset.server); });
screenEl.addEventListener('input', e => {
  const i = e.target;
  if (i.dataset.set) return setValue(i.dataset.set, i.type === 'checkbox' ? i.checked : i.value, i);
  if (i.id === 'set-q') { UI.setq = i.value; return App.settingsRows(); }
  if (i.id === 'sv-q') { UI.q = i.value; return App.servers(); }
  if (i.id === 'sv-ping') { UI.maxPing = +i.value; return App.servers(); }
  if (i.dataset.filter) { UI[i.dataset.filter] = i.checked; return App.servers(); }
  if (i.dataset.ng) { UI[i.dataset.ng] = +i.value; paintRange(i); i.nextElementSibling.textContent = (i.dataset.ng === 'newMoney' ? '$' : '') + i.value + (i.dataset.ng === 'newRound' ? ' min' : ''); }
  if (i.id === 'newFF') UI.newFF = i.checked;
});
const hint = e => { const r = e.target.closest?.('[data-row]'), c = $('#set-foot .cvar'); if (r && c) { const x = Object.values(SETTINGS).flatMap(k => k.rows).find(k => k.id === r.dataset.row); c.textContent = x.cvar ? `Console: ${x.cvar}` : ''; } const b = e.target.closest?.('[data-act=buy-item]'); if (b && UI.buyHover !== +b.dataset.v) { UI.buyHover = +b.dataset.v; const tmp = document.createElement('div'); tmp.innerHTML = Screens.buy(); $('.buy .info').innerHTML = $('.info', tmp).innerHTML; } };
screenEl.addEventListener('mouseover', hint); screenEl.addEventListener('focusin', hint);

// ---------- console ----------
const Con = {
  open: false, log: ['Oxet 1.6 interface mockup', 'Type help to see what works here.'],
  toggle() { this.open = !this.open; this.draw(); if (this.open) $('#con-in').focus(); else $('#console').innerHTML = ''; $$('#jump [data-jump=console]').forEach(b => b.classList.toggle('on', this.open)); },
  draw() { if (!this.open) return; $('#console').innerHTML = `<section class="win con" aria-label="Console"><header><h2>Console</h2><button class="x" aria-label="Close">×</button></header><div class="log">${this.log.map(l => `<p>${esc(l)}</p>`).join('')}</div><form><input id="con-in" aria-label="Command" autocomplete="off" spellcheck="false" list="con-l"><datalist id="con-l">${Object.values(SETTINGS).flatMap(k => k.rows).filter(x => x.cvar).map(x => `<option value="${x.cvar}">`).join('')}</datalist><button class="btn">Run</button></form></section>`;
    $('.con .log').scrollTop = 1e6; $('.con .x').onclick = () => this.toggle(); $('.con form').onsubmit = e => { e.preventDefault(); this.run($('#con-in').value.trim()); }; },
  run(t) {
    if (!t) return; this.log.push('] ' + t); const [cmd, ...rest] = t.split(/\s+/), arg = rest.join(' ').replace(/"/g, ''), all = Object.values(SETTINGS).flatMap(k => k.rows), x = all.find(k => k.cvar === cmd.toLowerCase());
    if (cmd === 'help') this.log.push('Any setting name works, for example: ox_xhair_size 12', 'Also: list, disconnect, clear');
    else if (cmd === 'list') all.filter(k => k.cvar).forEach(k => this.log.push(`${k.cvar} = ${S[k.id]}`));
    else if (cmd === 'clear') this.log = [];
    else if (cmd === 'disconnect') { G.in = false; App.go('menu'); this.log.push('Disconnected'); }
    else if (x && !arg) this.log.push(`${x.cvar} is ${S[x.id]} (default ${x.def})`);
    else if (x) {
      const bad = x.type === 'range' ? isNaN(arg) : x.type === 'toggle' ? !['0', '1'].includes(arg) : x.type === 'select' ? !Object.hasOwn(x.options, arg) : !/^#[0-9a-f]{6}$/i.test(arg);
      if (bad) this.log.push(`${x.cvar} takes ${x.type === 'range' ? `a number from ${x.min} to ${x.max}` : x.type === 'toggle' ? '0 or 1' : x.type === 'select' ? Object.keys(x.options).join(', ') : 'a colour such as #50e650'}`);
      else { setValue(x.id, x.type === 'toggle' ? arg === '1' : arg); this.log.push(`${x.cvar} is now ${S[x.id]}`); }
    } else this.log.push(`Unknown command: ${cmd}`);
    this.draw(); $('#con-in').focus();
  },
};

// ---------- keyboard and mouse ----------
let binding = null; const held = new Set(); let mx = 0, my = 0, firing = false, tapped = false; const KEYS0 = KEYS.map(k => k[1]);
const typing = () => { const a = document.activeElement; return a && (a.tagName === 'TEXTAREA' || a.tagName === 'SELECT' || (a.tagName === 'INPUT' && !['checkbox', 'range', 'color'].includes(a.type))); };
const keyName = e => e.key === ' ' ? 'Space' : e.key === 'Control' ? 'Ctrl' : e.key.length === 1 ? e.key.toUpperCase() : e.key;
function setKey(name) { const other = KEYS.findIndex((k, i) => k[1] === name && i !== binding.i); if (other >= 0) KEYS[other][1] = 'Not set'; KEYS[binding.i][1] = name; const n = KEYS[binding.i][0], i = binding.i; binding = null; const st = $('#set-rows').scrollTop; App.settingsRows(); $('#set-rows').scrollTop = st; $(`[data-act=bind][data-v="${i}"]`)?.focus({ preventScroll: true }); toast(other >= 0 ? `${n} is now ${name}. ${KEYS[other][0]} has no key` : `${n} is now ${name}`); }
addEventListener('keydown', e => {
  if (binding) { e.preventDefault(); if (e.key === 'Escape') { binding = null; App.settingsRows(); } else setKey(keyName(e)); return; }
  if (e.key === '`') { e.preventDefault(); return Con.toggle(); }
  if (e.key === 'Escape') { e.preventDefault(); if ($('#dialog .dlg')) return closeDialog(); if (Con.open) return Con.toggle(); if ($('#chat-in')) return closeChat(); return App.back(); }
  if ($('#dialog .dlg')) { if (e.key === 'Enter' && e.target.id === 'pw') $('#dialog .primary').click(); if (e.key === 'Tab') { const f = $$('#dialog button, #dialog input'), i = f.indexOf(document.activeElement); e.preventDefault(); f[(i + (e.shiftKey ? -1 : 1) + f.length) % f.length].focus(); } return; }
  if (typing() || e.ctrlKey || e.metaKey || e.altKey) return;
  const s = App.screen, k = e.key.toLowerCase();
  if (e.key === 'Insert') { e.preventDefault(); return s === 'settings' ? App.back() : App.go('settings'); }
  if (s === 'servers' && e.key === 'Enter' && e.target.dataset?.server) { pickServer(+e.target.dataset.server); return join(+e.target.dataset.server); }
  if (s === 'menu' && ['ArrowDown', 'ArrowUp'].includes(e.key)) { const l = $$('.menu nav button'), i = l.indexOf(document.activeElement); e.preventDefault(); return l[(i + (e.key === 'ArrowDown' ? 1 : -1) + l.length) % l.length].focus(); }
  if (s === 'servers' && ['ArrowDown', 'ArrowUp'].includes(e.key)) { const l = $$('[data-server]'); if (!l.length) return; e.preventDefault(); const i = l.findIndex(r => +r.dataset.server === UI.sel), n = l[clamp(i + (e.key === 'ArrowDown' ? 1 : -1), 0, l.length - 1)]; pickServer(+n.dataset.server); return n.focus(); }
  if (s === 'hudedit' && e.key.startsWith('Arrow') && document.activeElement.type !== 'range') { e.preventDefault(); const el = $('.he-' + Editor.sel).getBoundingClientRect(), h = hud.getBoundingClientRect(), d = e.shiftKey ? 10 : 2; Editor.anchor(Editor.sel, el.left - h.left + (e.key === 'ArrowRight') * d - (e.key === 'ArrowLeft') * d, el.top - h.top + (e.key === 'ArrowDown') * d - (e.key === 'ArrowUp') * d, el.width, el.height, h.width, h.height, false); return Editor.save(); }
  if (/^[0-9]$/.test(k)) {
    if (s === 'buy') { const b = UI.buyCat == null ? $$('.buy .col:first-child button')[k - 1] : $$('.buy .items button')[k === '0' ? 9 : k - 1]; return b?.click(); }
    return $(`#screen [data-key="${k}"]`)?.click();
  }
  if (!['match', 'buy', 'score', 'radio'].includes(s)) return;
  if (e.key === 'Tab') { e.preventDefault(); if (s === 'match') App.go('score'); return; }
  if (k === 'b') return App.go(s === 'buy' ? 'match' : 'buy');
  if (k === 'm') return App.go('team');
  if ('zxc'.includes(k)) { UI.radio = k.toUpperCase(); return App.go('radio'); }
  if (s === 'match') { if (k === 'y' || k === 'u') { e.preventDefault(); return openChat(k === 'u'); } if (k === 'r') return reload(); held.add(k); }
});
addEventListener('keyup', e => { held.delete(e.key.toLowerCase()); if (e.key === 'Tab' && App.screen === 'score') App.go('match'); });
addEventListener('blur', () => { held.clear(); firing = false; });
stage.addEventListener('pointermove', e => { const b = stage.getBoundingClientRect(); mx = (e.clientX - b.left)/b.width*2 - 1; my = (e.clientY - b.top)/b.height*2 - 1; });
stage.addEventListener('pointerdown', e => {
  if (binding) { if (!e.target.closest('.wait')) { e.preventDefault(); setKey('Mouse ' + [1, 3, 2][e.button]); } return; }
  if (App.screen === 'match' && e.button === 0 && !e.target.closest('button, input')) firing = tapped = true;
});
addEventListener('pointerup', () => firing = false);
function reload() { if (!G.reloading && G.clip < 30 && G.reserve) G.reloading = 2; }
function openChat(team) { if ($('#chat-in')) return; screenEl.insertAdjacentHTML('beforeend', `<form class="chatin"><label for="chat-in">${team ? 'Team' : 'Everyone'}</label><input id="chat-in" maxlength="100" autocomplete="off"></form>`); $('.chatin').onsubmit = e => { e.preventDefault(); const v = $('#chat-in').value.trim(); if (v) say(ME, v); closeChat(); }; $('#chat-in').focus(); held.clear(); }
function closeChat() { $('.chatin')?.remove(); }

// ---------- main loop ----------
const EVENTS = [['kefir', 'left.click', 'rifle', 0], ['PAPERCUT', 'Old Marek', 'smg', 0], [ME, 'mortar', 'rifle', 1], ['mortar', 'nine lives', 'sniper', 0], ['Old Marek', 'PAPERCUT', 'shotgun', 1], ['left.click', 'kefir', 'pistol', 1], ['nine lives', 'left.click', 'grenade', 0], ['kefir', 'zubr', 'knife', 0]];
let last = 0, shot = 0, next = 3, ev = 0;
function frame(ms) {
  requestAnimationFrame(frame);
  const dt = Math.min(.05, (ms - last)/1000 || .016), time = ms/1000, s = App.screen, cam = Scene.cam; last = ms;
  const playing = s === 'match', calm = matchMedia('(prefers-reduced-motion: reduce)').matches;
  let tx, ty;
  if (['match', 'buy', 'radio', 'score', 'roundend'].includes(s)) { tx = playing ? -mx*.42 : cam.tx || 0; ty = playing ? -my*.2 : cam.ty || 0; cam.tx = tx; cam.ty = ty; }
  else if (s === 'spectate') { tx = calm ? .2 : Math.sin(time*.4)*.25; ty = 0; }
  else if (App.previewing) { const turn = S.gWalk && UI.cat === 'weapon'; tx = turn ? Math.sin(time*1.5)*.35 : 0; ty = 0; }
  else { tx = calm || s === 'hudedit' ? .05 : Math.sin(time*.12)*.14; ty = .035; }
  cam.yaw += (tx - cam.yaw)*Math.min(1, dt*10); cam.pitch += (ty - cam.pitch)*Math.min(1, dt*10);

  const f = playing ? (held.has('w') - held.has('s')) : 0, r = playing ? (held.has('d') - held.has('a')) : 0, moving = !!(f || r);
  if (moving) { const sp = 4.2*dt; cam.x = clamp(cam.x + (-Math.sin(cam.yaw)*f + Math.cos(cam.yaw)*r)*sp, -3.4, 4.8); cam.z = clamp(cam.z + (-Math.cos(cam.yaw)*f - Math.sin(cam.yaw)*r)*sp, -4.5, 11); }
  Scene.view.walking = moving || (App.previewing && UI.cat === 'weapon' && S.gWalk);
  if ((firing || tapped) && playing && !G.reloading && time - shot > .1) { tapped = false; if (G.clip) { shot = time; G.clip--; Scene.kick = Math.min(1.4, Scene.kick + .55); Scene.flash = 1; G.spread = Math.min(16, G.spread + 3.2); } else reload(); }
  if (G.reloading) { G.reloading -= dt; if (G.reloading <= 0) { const n = Math.min(30 - G.clip, G.reserve); G.clip += n; G.reserve -= n; G.reloading = 0; } }
  G.spread += ((moving ? 6 : 0) - G.spread)*Math.min(1, dt*7);

  if (G.in && playing) {
    G.time -= dt; next -= dt;
    if (next <= 0) { next = 4 + (ev % 3)*1.5; const e = EVENTS[ev++ % EVENTS.length]; kill(e[0], e[1], e[2], e[3]); if (ev % 4 === 0) { G.hp = Math.max(18, G.hp - 23); G.ap = Math.max(0, G.ap - 11); $('#flash').classList.remove('go'); void $('#flash').offsetWidth; $('#flash').classList.add('go'); } }
    if (G.time <= 0) App.go('roundend');
  }
  Scene.frame(dt, time);
  if (hud.classList.contains('show')) { if (!App.dt || ms - App.dt > 100) { App.dt = ms; drawHud(); } drawRadar(); }
  if (xhair.classList.contains('show')) drawCrosshair();
}

// ---------- mockup bar ----------
const JUMP = [['menu', 'Main menu'], ['servers', 'Find servers'], ['newgame', 'New game'], ['settings', 'Settings'], ['loading', 'Loading'], ['team', 'Team'], ['class', 'Character'], ['match', 'Match'], ['buy', 'Buy'], ['radio', 'Radio'], ['score', 'Scoreboard'], ['roundend', 'Round end'], ['spectate', 'Spectating'], ['hudedit', 'Edit HUD'], ['console', 'Console']];
$('#jump').innerHTML = `<span>Mockup screens</span><div>${JUMP.map(j => `<button data-jump="${j[0]}">${j[1]}</button>`).join('')}</div><button id="ratio" aria-pressed="false">4:3</button>`;
$('#jump').addEventListener('click', e => { const j = e.target.dataset.jump; if (j) { if ($('#dialog .dlg')) closeDialog(); if (j === 'console') Con.toggle(); else { if (j === 'loading') { G.in = false; } App.go(j); } } if (e.target.id === 'ratio') { const on = stage.classList.toggle('r43'); e.target.setAttribute('aria-pressed', on); fit(); } });
function fit() { const b = stage.getBoundingClientRect(); root.style.fontSize = clamp(Math.min(b.width/100, b.height/54), 10.5, 26) + 'px'; App.hudState(); }
addEventListener('resize', fit);

seedGame(); G.watch = PLAYERS[1]; buildHud(); applySettings(); App.go(location.hash.slice(1) in Screens ? location.hash.slice(1) : 'menu'); fit();
requestAnimationFrame(frame);
