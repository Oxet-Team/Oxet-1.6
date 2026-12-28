/* Every full screen and panel. Each function returns HTML; app.js wires up the actions. */
'use strict';

const wordmark = () => `<div class="wm" aria-label="Oxet 1.6"><svg viewBox="-50 -50 100 100" aria-hidden="true"><circle r="36" fill="none" stroke="currentColor" stroke-width="13"/><path d="M-3.500-50h7v31h-7zM-3.500 19h7v31h-7zM-50-3.500h31v7h-31zM19-3.500h31v7H19z" class="tick"/></svg><span>xet</span><em>1.6</em></div>`;
const winHead = (title, extra = '') => `<header><h2>${title}</h2>${extra}<button class="x" data-act="back" aria-label="Close">×</button></header>`;

const UI = { q: '', tab: 'all', map: '', maxPing: 0, hasPlayers: false, notFull: false, noLock: false, sort: 'ping', dir: 1, sel: null, shown: SERVERS.length, favs: store.get('favs', [0, 3]), history: store.get('history', [0, 9, 14]),
  cat: 'crosshair', setq: '', mode: store.get('mode', 'simple'), buyCat: null, buyHover: null, radio: null, newMap: 'de_dust2', newMax: 12, newFF: false, newRound: 5, newMoney: 800 };

const Screens = {
  menu(behind) {
    const items = G.in
      ? [['Resume game', 'go', 'match'], ['Choose team', 'go', 'team'], ['Find servers', 'go', 'servers'], ['Settings', 'go', 'settings'], ['Edit HUD', 'go', 'hudedit'], ['Disconnect', 'disconnect'], ['Quit', 'quit']]
      : [['Find servers', 'go', 'servers'], ['New game', 'go', 'newgame'], ['Settings', 'go', 'settings'], ['Edit HUD', 'go', 'hudedit'], ['Quit', 'quit']];
    const last = SERVERS[UI.history[0]] || SERVERS[0];
    return `<div class="menu ${G.in ? 'paused' : ''}">${wordmark()}
      <nav aria-label="Main menu">${items.map((i, n) => `<button data-act="${i[1]}" data-v="${i[2] || ''}" ${n || behind ? '' : 'autofocus'}>${i[0]}</button>`).join('')}</nav>
      ${G.in ? `<aside class="last"><p>Playing on</p><strong>${esc(G.server.name)}</strong><p>${G.server.map}, ${G.server.players} of ${G.server.max} players</p></aside>`
        : `<aside class="last"><p>Last played</p><strong>${esc(last.name)}</strong><p>${last.map}, ${last.players} of ${last.max} players, ${last.ping} ms</p><button class="btn primary" data-act="join" data-v="${last.id}">Join again</button></aside>`}
    </div>`;
  },

  servers() {
    const tabs = [['all', 'Internet'], ['favs', 'Favourites'], ['history', 'History'], ['lan', 'LAN']];
    return `<section class="win browser" aria-label="Find servers">${winHead('Find servers', `<div class="tabs" role="tablist">${tabs.map(([k, n]) => `<button role="tab" aria-selected="${UI.tab === k}" data-act="sv-tab" data-v="${k}">${n}</button>`).join('')}</div>`)}
      <div class="filters">
        <input type="search" id="sv-q" placeholder="Search by name, map or mode" aria-label="Search servers" value="${esc(UI.q)}">
        <label>Ping <select id="sv-ping"><option value="0">Any</option>${[25, 50, 100].map(p => `<option value="${p}" ${UI.maxPing === p ? 'selected' : ''}>Under ${p}</option>`).join('')}</select></label>
        ${[['hasPlayers', 'Has players'], ['notFull', 'Not full'], ['noLock', 'No password']].map(([k, n]) => `<label class="chk"><input type="checkbox" data-filter="${k}" ${UI[k] ? 'checked' : ''}>${n}</label>`).join('')}
        <button class="btn" data-act="sv-refresh">Refresh</button>
      </div>
      <div class="svbody"><div class="tablewrap" id="sv-table"></div><aside id="sv-detail"></aside></div></section>`;
  },
  serverRows() {
    let l = SERVERS.slice(0, UI.shown).filter(v => (UI.tab === 'all' || (UI.tab === 'favs' && UI.favs.includes(v.id)) || (UI.tab === 'history' && UI.history.includes(v.id)))
      && (!UI.q || (v.name + v.map + v.mode).toLowerCase().includes(UI.q.toLowerCase())) && (!UI.maxPing || v.ping < UI.maxPing) && (!UI.hasPlayers || v.players) && (!UI.notFull || v.players < v.max) && (!UI.noLock || !v.locked));
    l.sort((a, b) => (typeof a[UI.sort] === 'string' ? a[UI.sort].localeCompare(b[UI.sort]) : a[UI.sort] - b[UI.sort]) * UI.dir);
    if (!l.length) {
      const why = UI.tab === 'lan' ? ['No games on your network', 'Start one with New game and others on your network will see it here.'] : UI.tab === 'favs' && !UI.favs.length ? ['No favourites yet', 'Select a server and choose Add to favourites.'] : ['No servers match', 'Clear the search or turn off a filter.'];
      return `<div class="empty"><strong>${why[0]}</strong><p>${why[1]}</p>${UI.tab === 'lan' ? '<button class="btn" data-act="go" data-v="newgame">New game</button>' : why[0] === 'No servers match' ? '<button class="btn" data-act="sv-clear">Clear filters</button>' : ''}</div>`;
    }
    const cols = [['name', 'Server'], ['mode', 'Mode'], ['map', 'Map'], ['players', 'Players'], ['ping', 'Ping']];
    return `<table><thead><tr>${cols.map(([k, n]) => `<th class="c-${k}" aria-sort="${UI.sort === k ? (UI.dir > 0 ? 'ascending' : 'descending') : 'none'}"><button data-act="sv-sort" data-v="${k}">${n}${UI.sort === k ? `<i class="${UI.dir > 0 ? 'up' : 'down'}"></i>` : ''}</button></th>`).join('')}</tr></thead><tbody>
      ${l.map(v => `<tr data-server="${v.id}" tabindex="0" class="${UI.sel === v.id ? 'sel' : ''}" aria-selected="${UI.sel === v.id}"><td class="c-name">${UI.favs.includes(v.id) ? icon('star', 'fav') : ''}<span>${esc(v.name)}</span>${v.locked ? icon('lock') : ''}</td><td class="c-mode">${v.mode}</td><td class="c-map">${v.map}</td><td class="c-players ${v.players >= v.max ? 'full' : ''}">${v.players}/${v.max}</td><td class="c-ping ${v.ping > 45 ? 'slow' : ''}">${v.ping}</td></tr>`).join('')}</tbody></table>`;
  },
  serverDetail() {
    const v = SERVERS[UI.sel]; if (!v) return `<div class="empty"><strong>Select a server</strong><p>You'll see who is playing before you join.</p></div>`;
    const who = PLAYERS.slice(0, Math.min(v.players, 8));
    return `<h3>${esc(v.name)}</h3><dl><dt>Map</dt><dd>${v.map}</dd><dt>Players</dt><dd>${v.players} of ${v.max}</dd><dt>Ping</dt><dd>${v.ping} ms</dd><dt>Address</dt><dd>${v.addr}</dd><dt>VAC</dt><dd>${v.vac ? 'On' : 'Off'}</dd></dl>
      <div class="who">${who.length ? `<table><thead><tr><th>Player</th><th>Score</th></tr></thead><tbody>${who.map(p => `<tr><td>${esc(p.n === ME ? 'grzybek' : p.n)}</td><td>${p.k}</td></tr>`).join('')}</tbody></table>${v.players > who.length ? `<p>and ${v.players - who.length} more</p>` : ''}` : '<p>Nobody is playing here right now.</p>'}</div>
      <footer><button class="btn primary" data-act="join" data-v="${v.id}">Join</button><button class="btn" data-act="sv-fav" data-v="${v.id}">${UI.favs.includes(v.id) ? 'Remove from favourites' : 'Add to favourites'}</button></footer>`;
  },

  newgame() {
    return `<section class="win newgame" aria-label="New game">${winHead('New game')}
      <div class="ngbody"><div class="maps" role="group" aria-label="Map">${MAPS.map(m => `<button data-act="ng-map" data-v="${m}" aria-pressed="${UI.newMap === m}" class="${UI.newMap === m ? 'on' : ''}">${m}</button>`).join('')}</div>
      <div class="ngopts">
        ${[['newMax', 'Players', 2, 32, 1, ''], ['newRound', 'Round length', 1, 9, .5, ' min'], ['newMoney', 'Starting money', 800, 16000, 100, '']].map(o => `<div class="row"><label for="${o[0]}">${o[1]}</label><span class="ctl"><input type="range" id="${o[0]}" data-ng="${o[0]}" min="${o[2]}" max="${o[3]}" step="${o[4]}" value="${UI[o[0]]}"><output>${o[0] === 'newMoney' ? '$' : ''}${UI[o[0]]}${o[5]}</output></span></div>`).join('')}
        <div class="row"><label for="newFF">Friendly fire</label><input type="checkbox" class="sw" id="newFF" ${UI.newFF ? 'checked' : ''}></div>
        <p class="hint">Friends with the normal game can join too.</p></div></div>
      <footer><button class="btn" data-act="back">Cancel</button><button class="btn primary" data-act="ng-start">Start ${UI.newMap}</button></footer></section>`;
  },

  settings() {
    return `<section class="win settings" aria-label="Settings">${winHead('Settings', `<span class="seg" role="group" aria-label="How much to show">${[['simple', 'Simple'], ['advanced', 'Advanced']].map(([k, n]) => `<button data-act="set-mode" data-v="${k}" aria-pressed="${UI.mode === k}">${n}</button>`).join('')}</span><input type="search" id="set-q" placeholder="Search settings" aria-label="Search settings" value="${esc(UI.setq)}">`)}
      <nav class="settabs" aria-label="Settings sections">${Object.entries(SETTINGS).map(([k, v]) => `<button data-act="set-cat" data-v="${k}" ${UI.cat === k && !UI.setq ? 'aria-current="page"' : ''}>${v.name}</button>`).join('')}</nav>
      <div class="setbody"><div class="rows" id="set-rows">${Screens.settingRows()}</div><aside id="set-pv" aria-label="Preview"></aside></div>
      <footer id="set-foot"><span class="cvar"></span><button class="btn" data-act="set-reset">Reset ${UI.setq ? 'these results' : 'this section'}</button><button class="btn primary" data-act="back">Done</button></footer></section>`;
  },
  settingRows() {
    const q = UI.setq.toLowerCase().trim();
    const all = SETTINGS[UI.cat].rows, rows = q ? Object.values(ROWS).filter(x => (x.label + ' ' + x.group + ' ' + (x.cvar || '') + ' ' + SETTINGS[x.cat].name + (x.type === 'colour' ? ' colour color' : '')).toLowerCase().includes(q)) : all.filter(x => !x.adv || UI.mode === 'advanced'), hidden = q ? 0 : all.length - rows.length;
    if (q && !rows.length) return `<div class="empty"><strong>Nothing called "${esc(UI.setq)}"</strong><p>Try a shorter word, or a console name such as viewmodel_fov.</p></div>`;
    let html = '', group = null;
    if (!q && UI.cat === 'hud') html += `<div class="callout"><p>Move and resize each part directly on screen.</p><button class="btn primary" data-act="go" data-v="hudedit">Edit HUD layout</button></div>`;
    if (!q && UI.cat === 'colours') html += `<div class="callout"><p>Each part also has its own colours under its tab.</p><button class="btn" data-act="set-find" data-v="colour">List every colour</button></div>`;
    for (const x of rows) {
      const g = q ? SETTINGS[x.cat].name + (SETTINGS[x.cat].rows.some(k => k.group !== x.group) && x.group !== SETTINGS[x.cat].name ? ', ' + x.group.toLowerCase() : '') : x.group;
      if (g !== group) { html += `<h3>${g}</h3>`; group = g; }
      html += Screens.row(x);
    }
    if (!q && UI.cat === 'buy') html += `<div class="btns"><button class="btn" data-act="go" data-v="buy">Try it in a match</button></div>`;
    if (!q && UI.cat === 'crosshair') html += `<h3>Share</h3><div class="row share"><input type="text" id="x-code" aria-label="Crosshair code" value="${xhairCode()}" spellcheck="false"><button class="btn" data-act="x-copy">Copy code</button><button class="btn" data-act="x-apply">Use code</button></div>`;
    if (!q && UI.cat === 'controls') html += `<h3>Keys</h3>${KEYS.map((k, i) => `<div class="row"><span>${k[0]}</span><button class="key" data-act="bind" data-v="${i}" aria-label="Change key for ${k[0]}, now ${k[1]}">${esc(k[1])}</button></div>`).join('')}`;
    if (!q && UI.cat === 'profiles') html += `<h3>Profiles</h3>${PROFILES.map((p, i) => `<div class="row prof"><span><strong>${p.name}</strong><small>${p.about}</small></span><button class="btn" data-act="prof" data-v="${i}">Use</button></div>`).join('')}${UI.mode === 'advanced' ? `
      <h3>Your setup</h3><p class="hint">Everything you changed, including the HUD layout, in one text you can send to a friend.</p><textarea id="p-code" aria-label="Profile code" rows="4" spellcheck="false">${esc(profileCode())}</textarea><div class="btns"><button class="btn" data-act="p-copy">Copy profile</button><button class="btn" data-act="p-apply">Use profile</button></div>` : '<p class="hint">Switch to Advanced to copy your setup or use one from a friend.</p>'}`;
    if (hidden) html += `<p class="more">${hidden} more in <button data-act="set-mode" data-v="advanced">Advanced</button></p>`;
    return html;
  },
  row(x) {
    const v = S[x.id], changed = v !== x.def, id = 'f-' + x.id; let ctl;
    if (x.type === 'pick') return `<div class="picks" role="group" aria-label="${x.label}" data-row="${x.id}">${Object.keys(x.options).map(k => `<button data-act="set-opt" data-id="${x.id}" data-v="${k}" aria-pressed="${v === k}"><svg viewBox="0 0 160 90" aria-hidden="true">${Buy.thumb[k]}</svg><strong>${BUY[k].name}</strong><small>${BUY[k].about}</small></button>`).join('')}</div>`;
    if (x.type === 'range') ctl = `<input type="range" id="${id}" data-set="${x.id}" min="${x.min}" max="${x.max}" step="${x.step}" value="${v}"><span class="num"><input type="number" data-set="${x.id}" min="${x.min}" max="${x.max}" step="${x.step}" value="${v}" aria-label="${x.label}, exact value"><i>${x.unit || ''}</i></span>`;
    if (x.type === 'toggle') ctl = `<input type="checkbox" class="sw" id="${id}" data-set="${x.id}" ${v ? 'checked' : ''}>`;
    if (x.type === 'select') { const o = Object.entries(x.options); ctl = o.length > 4 ? `<select id="${id}" data-set="${x.id}">${o.map(([k, n]) => `<option value="${k}" ${String(v) === k ? 'selected' : ''}>${n}</option>`).join('')}</select>` : `<span class="seg" role="group" aria-label="${x.label}">${o.map(([k, n]) => `<button data-act="set-opt" data-id="${x.id}" data-v="${k}" aria-pressed="${String(v) === k}">${n}</button>`).join('')}</span>`; }
    if (x.type === 'colour') ctl = `<span class="sws">${x.follow || x.theme ? `<small class="same ${v ? 'gone' : ''}">${x.theme ? 'From theme' : 'Same as ' + (ROWS[x.follow].cat === x.cat ? ROWS[x.follow].label : x.follow === 'hColour' ? 'HUD' : 'team').toLowerCase().replace('hud', 'HUD')}</small>` : ''}<input type="color" id="${id}" data-set="${x.id}" value="${col(x.id)}"><input type="text" class="hex" data-set="${x.id}" value="${col(x.id)}" maxlength="7" spellcheck="false" aria-label="${x.label}, colour code"></span>`;
    return `<div class="row" data-row="${x.id}"><label for="${id}">${x.label}${x.note ? `<small>${x.note}</small>` : ''}</label><span class="ctl">${ctl}<button class="undo ${changed ? '' : 'gone'}" data-act="set-undo" data-v="${x.id}" aria-label="Reset ${x.label}" title="Reset">↺</button></span></div>`;
  },

  loading() {
    return `<section class="loading" aria-label="Loading">${wordmark()}<div class="ldbox"><h2>${esc(G.server.name)}</h2><p id="ld-step">Connecting</p><div class="ldbar"><i id="ld-bar"></i></div><p id="ld-info">&nbsp;</p></div><button class="btn" data-act="cancel-load">Cancel</button></section>`;
  },

  team() {
    const count = k => PLAYERS.filter(p => p.team === k).length;
    return `<section class="win pick" aria-label="Choose team">${winHead('Choose team')}<div class="opts">
      ${[['1', 'T', 'Terrorists', `${count('T')} players`], ['2', 'CT', 'Counter-Terrorists', `${count('CT') - 1} players`], ['5', 'auto', 'Auto-select', 'Join the smaller team'], ['6', 'spec', 'Spectate', 'Watch without playing']].map(o => `<button class="opt ${TEAM[o[1]] ? o[1] : ''}" data-act="team" data-v="${o[1]}" data-key="${o[0]}"><kbd>${o[0]}</kbd><span>${o[2]}<small>${o[3]}</small></span></button>`).join('')}</div>
      <div class="brief"><h3>${G.server.map}</h3><p>Terrorists: plant the bomb at site A or B, or eliminate the other team.</p><p>Counter-Terrorists: stop the bomb, defuse it, or eliminate the other team.</p></div></section>`;
  },
  class() {
    return `<section class="win pick" aria-label="Choose character">${winHead(TEAM[G.team])}<div class="opts">${CLASSES[G.team].map((n, i) => `<button class="opt ${G.team}" data-act="class" data-v="${i}" data-key="${i+1}"><kbd>${i+1}</kbd><span>${n}</span></button>`).join('')}<button class="opt" data-act="class" data-v="auto" data-key="5"><kbd>5</kbd><span>Auto-select</span></button></div>
      <p class="hint">This only changes how you look. Everyone moves and shoots the same.</p></section>`;
  },

  match: () => `<div class="talking" aria-label="Talking now">${icon('mic')}<span class="CT">kefir</span></div>`,

  buy: () => Buy.html(),

  score() {
    const tb = k => { const l = PLAYERS.filter(p => p.team === k).sort((a, b) => b.k - a.k);
      return `<table class="${k}"><thead><tr><th>${TEAM[k]}<b>${k === 'CT' ? G.ct : G.t}</b></th><th></th><th>Kills</th><th>Deaths</th><th>Ping</th></tr></thead><tbody>${l.map(p => `<tr class="${p.n === ME ? 'me' : ''} ${p.dead ? 'dead' : ''}"><td>${esc(p.n)}</td><td>${p.dead ? 'Dead' : p.bomb && G.team === 'T' ? 'Bomb' : ''}</td><td>${p.k}</td><td>${p.d}</td><td>${p.p}</td></tr>`).join('')}</tbody></table>`; };
    return `<section class="win sb" aria-label="Scoreboard"><header><h2>${esc(G.server.name)}</h2><span>${G.server.map}, round ${G.ct + G.t + 1}</span></header>${tb('CT')}${tb('T')}</section>`;
  },

  roundend: () => `<div class="roundend CT" role="status"><h2>Counter-Terrorists win</h2><p>The bomb has been defused</p><div class="tally"><b class="ct">${G.ct + 1}</b><b class="t">${G.t}</b></div></div>`,

  spectate() {
    return `<div class="spec top"><span class="CT">Counter-Terrorists <b>${G.ct}</b></span><span>${G.server.map}</span><span class="T"><b>${G.t}</b> Terrorists</span></div>
      <div class="spec bottom"><div class="seg" role="group" aria-label="Camera">${['First person', 'Chase', 'Free look', 'Map'].map((n, i) => `<button data-act="spec-mode" aria-pressed="${!i}">${n}</button>`).join('')}</div>
      <div class="who"><button class="btn" data-act="spec-prev" aria-label="Previous player">‹</button><strong class="${G.watch.team}">${esc(G.watch.n)}</strong><button class="btn" data-act="spec-next" aria-label="Next player">›</button></div>
      <button class="btn" data-act="go" data-v="team">Choose team</button></div>`;
  },

  radio() {
    const m = RADIO[UI.radio || 'Z'];
    return `<section class="win radio" aria-label="${m[0]}"><h2>${m[0]}</h2>${m[1].map((x, i) => `<button data-act="radio-say" data-v="${esc(x)}" data-key="${i+1}"><kbd>${i+1}</kbd><span>${x}</span></button>`).join('')}<button data-act="back" data-key="0"><kbd>0</kbd><span>Close</span></button></section>`;
  },
  hudedit: () => '',
};
