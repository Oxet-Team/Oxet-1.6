/* Four buy menu styles over the same items, prices and number keys. */
'use strict';

const SHORT = { 'Ingram MAC-10': 'MAC-10', 'K&M UMP45': 'UMP45', 'Krieg 550 Commando': 'SG550', '.40 Dual Elites': 'Dual Elites', 'ES Five-Seven': 'Five-Seven', 'Kevlar vest and helmet': 'Vest + helmet' };
const GEAR_ICON = { Flashbang: 'grenade', 'HE grenade': 'grenade', 'Smoke grenade': 'grenade', 'Defuse kit': 'kit', 'Night vision': 'goggles', 'Tactical shield': 'shieldgear' };
const ITEMS = SHOP.flatMap((cat, ci) => cat.items.map(x => ({
  name: x[0], price: x[1], side: x[2], clip: x[3], spare: x[4], cal: x[5], cat: ci,
  short: ci === 5 ? (x[0] === 'Fill up' ? 'Primary ammo' : '') : ci === 6 ? (x[0] === 'Fill up' ? 'Pistol ammo' : '') : SHORT[x[0]] || (x[0].match(/\((.+)\)/) || [])[1] || x[0],
  icon: GEAR_ICON[x[0]] || (/Scout|AWP|G3SG1|550/.test(x[0]) ? 'sniper' : cat.icon),
}))).map((x, i) => ({ ...x, i }));

const isNade = x => x.icon === 'grenade';
const from = (...cats) => x => cats.includes(x.cat);
const BUY = {
  classic: { name: 'CS 1.6', about: 'The window, with mouse or keys', groups: SHOP.map((k, i) => [k.name, from(i)]) },
  text: { name: 'CS 1.6 text', about: 'A list on the left. Number keys only', groups: SHOP.map((k, i) => [k.name, from(i)]) },
  wheel: { name: 'CS:GO', about: 'A wheel in the middle', groups: [['Pistols', from(0)], ['Heavy', from(1, 4)], ['SMGs', from(2)], ['Rifles', from(3)], ['Gear', x => x.cat === 7 && !isNade(x)], ['Grenades', isNade]] },
  grid: { name: 'CS2', about: 'Everything at once, in columns', groups: [['Equipment', x => (x.cat === 7 && !isNade(x)) || (x.cat > 4 && x.cat < 7 && x.short)], ['Pistols', from(0)], ['Mid-tier', from(2, 1, 4)], ['Rifles', from(3)], ['Grenades', isNade]] },
};
const buyItems = (style, g) => ITEMS.filter(x => (!x.side || x.side === G.team) && BUY[style].groups[g][1](x));
const poor = x => x.price > G.money;

const Buy = {
  html() { return Buy[S.buyStyle](); },
  info(x) {
    if (S.buyStyle === 'grid') return x ? `<strong>${x.name}</strong><span>${x.clip ? `${x.clip} in the magazine, ${x.spare} spare, ${x.cal}` : ''}</span><span class="${poor(x) ? 'no' : ''}">${poor(x) ? `$${x.price - G.money} short` : `$${G.money - x.price} left after buying`}</span>` : '<span>Press a column number, then an item number. Or click.</span>';
    if (S.buyStyle === 'wheel') return x ? `<b>${x.short || x.name}</b><i class="${poor(x) ? 'no' : ''}">$${x.price}</i><small>${poor(x) ? `$${x.price - G.money} short` : `$${G.money - x.price} left`}</small>` : `<b>$${G.money}</b><small>${UI.buyCat == null ? 'Choose a type' : BUY.wheel.groups[UI.buyCat][0]}</small>`;
    return x ? `${icon(x.icon, 'gun')}<h3>${x.name}</h3><dl><dt>Price</dt><dd class="${poor(x) ? 'no' : ''}">$${x.price}</dd>${x.clip ? `<dt>Calibre</dt><dd>${x.cal}</dd><dt>Magazine</dt><dd>${x.clip}</dd><dt>Spare rounds</dt><dd>${x.spare}</dd>` : ''}</dl>` : '';
  },

  // The original window: one list at a time on the left, details on the right.
  classic() {
    const c = UI.buyCat, list = c == null ? BUY.classic.groups.map((g, i) => `<button data-act="buy-cat" data-v="${i}" data-key="${i+1}"><kbd>${i+1}</kbd><span>${g[0]}</span></button>`)
      : buyItems('classic', c).map((x, n) => `<button data-act="buy-item" data-v="${x.i}" data-key="${(n+1) % 10}" class="${poor(x) ? 'poor' : ''}"><kbd>${(n+1) % 10}</kbd><span>${x.name}</span></button>`);
    return `<section class="buy16" aria-label="Buy menu"><header><h2>${c == null ? 'Shop by category' : 'Buy ' + BUY.classic.groups[c][0].toLowerCase()}</h2><strong>$${G.money}</strong></header>
      <div class="b16"><div class="b16l">${list.join('')}<button class="zero" data-act="buy-zero" data-key="0"><kbd>0</kbd><span>${c == null ? 'Cancel' : 'Back'}</span></button></div><div id="buy-info"></div>
      <div class="b16x"><button data-act="buy-auto">Auto-buy</button><button data-act="buy-again">Buy previous</button></div></div></section>`;
  },

  // The older text list. Nothing to click: the match keeps running and you can still move, look and shoot.
  text() {
    const c = UI.buyCat;
    const rows = c == null ? BUY.text.groups.map((g, i) => `<li data-act="buy-cat" data-v="${i}" data-key="${i+1}"><b>${i+1}.</b> ${g[0]}</li>`)
      : buyItems('text', c).map((x, n) => `<li data-act="buy-item" data-v="${x.i}" data-key="${(n+1) % 10}" class="${poor(x) ? 'poor' : ''}"><b>${(n+1) % 10}.</b> ${x.name}<span>$${x.price}</span></li>`);
    return `<div class="buytext" aria-label="Buy menu, number keys only"><h2>${c == null ? 'Buy item' : 'Buy ' + BUY.text.groups[c][0].toLowerCase()}</h2><ul>${rows.join('')}</ul><ul><li data-act="buy-zero" data-key="0"><b>0.</b> ${c == null ? 'Exit' : 'Back'}</li></ul></div>`;
  },

  wheel() {
    const c = UI.buyCat, list = c == null ? BUY.wheel.groups.map((g, i) => ({ act: 'buy-cat', v: i, t: g[0], ic: buyItems('wheel', i)[0].icon })) : buyItems('wheel', c).map(x => ({ act: 'buy-item', v: x.i, t: x.short, p: x.price, ic: x.icon, no: poor(x) }));
    const n = Math.max(list.length, 3), R = 250, r = 112, pt = (a, q) => [Math.sin(a)*q, -Math.cos(a)*q].map(k => k.toFixed(1)).join(' ');
    const seg = i => { const w = Math.PI*2/n, a = (i - .5)*w + .014, b = (i + .5)*w - .014, big = b - a > Math.PI ? 1 : 0; return `M${pt(a, r)}L${pt(a, R)}A${R} ${R} 0 ${big} 1 ${pt(b, R)}L${pt(b, r)}A${r} ${r} 0 ${big} 0 ${pt(a, r)}z`; };
    return `<section class="buywheel" aria-label="Buy menu"><svg viewBox="-256 -256 512 512"><circle r="106" class="sg"/>${list.map((k, i) => { const a = i*Math.PI*2/n, [x, y] = pt(a, 184).split(' ').map(Number), [kx, ky] = pt(a, 130).split(' '), vb = ICON[k.ic][0].split(' '), sq = vb[2] === '20' || vb[2] === '24', w = sq ? 32 : 82, h = sq ? 32 : 33;
      return `<g role="button" tabindex="0" data-act="${k.act}" data-v="${k.v}" data-key="${i+1}" class="${k.no ? 'poor' : ''}" aria-label="${k.t}${k.p ? ', $' + k.p : ''}"><path class="sg" d="${seg(i)}"/><svg x="${x - w/2}" y="${y - 32}" width="${w}" height="${h}" viewBox="${ICON[k.ic][0]}"><path fill-rule="evenodd" d="${ICON[k.ic][1]}"/></svg><text x="${x}" y="${y + 20}">${k.t}</text>${k.p ? `<text class="pr" x="${x}" y="${y + 38}">$${k.p}</text>` : ''}<text class="nr" x="${kx}" y="${+ky + 5}">${i+1}</text></g>`; }).join('')}
      ${Array.from({ length: n - list.length }, (_, i) => `<path class="sg none" d="${seg(list.length + i)}"/>`).join('')}</svg>
      <div id="buy-info">${Buy.info()}</div>
      <footer>${ITEMS.filter(x => (x.cat === 5 || x.cat === 6) && x.short).map((x, n) => `<button data-act="buy-item" data-v="${x.i}" data-key="${n+8}"><kbd>${n+8}</kbd> ${x.short} $${x.price}</button>`).join('')}<button data-act="buy-zero" data-key="0"><kbd>0</kbd> ${c == null ? 'Close' : 'Back'}</button></footer></section>`;
  },

  grid() {
    const c = UI.buyCat;
    return `<section class="buygrid" aria-label="Buy menu"><header><strong>$${G.money}</strong><button data-act="buy-zero" data-key="0"><kbd>0</kbd> ${c == null ? 'Close' : 'Back'}</button></header>
      <div class="bg">${BUY.grid.groups.map((g, i) => `<div class="bgc ${c === i ? 'on' : c == null ? '' : 'rest'}"><button class="bgh" data-act="buy-cat" data-v="${i}" ${c == null ? `data-key="${i+1}"` : ''}><kbd>${i+1}</kbd>${g[0]}</button>${buyItems('grid', i).sort((a, b) => i === 2 ? 0 : a.price - b.price).map((x, n) => `<button class="card ${poor(x) ? 'poor' : ''}" data-act="buy-item" data-v="${x.i}" ${c === i ? `data-key="${n+1}"` : ''}><kbd>${n+1}</kbd>${icon(x.icon)}<span>${x.short}</span><b>$${x.price}</b></button>`).join('')}</div>`).join('')}</div>
      <div id="buy-info">${Buy.info()}</div></section>`;
  },

  // Tiny drawings for the style picker in settings.
  thumb: {
    classic: '<path d="M8 8h144v74H8z" class="a"/><path d="M15 22h50v7H15zM15 32h50v7H15zM15 42h50v7H15zM15 52h50v7H15zM15 66h50v7H15zM15 12h40v5H15z" class="b"/><path d="M80 36l12-3h44v5h-18v5h-14l-4 9h-6l2-9-16 3z" class="b"/>',
    text: '<path d="M8 26h38v4H8zM8 35h28v3H8zM8 41h33v3H8zM8 47h25v3H8zM8 53h31v3H8zM8 59h28v3H8zM8 69h16v3H8z" class="b"/><path d="M80 41v3M80 46v3M76 45h3M81 45h3" class="c"/>',
    wheel: '<circle cx="80" cy="45" r="27" class="d"/><path d="M80 5v26M80 59v26M45 25l23 13M115 25L92 38M45 65l23-13M115 65L92 52" class="c"/><path d="M71 43h18v4H71z" class="b"/>',
    grid: '<path d="M8 12h144v68H8z" class="a"/><path d="M13 17h23v5H13zM41 17h23v5H41zM69 17h23v5H69zM97 17h23v5H97zM125 17h23v5h-23z" class="b"/><path d="M13 26h23v9H13zM13 38h23v9H13zM13 50h23v9H13zM41 26h23v9H41zM41 38h23v9H41zM41 50h23v9H41zM41 62h23v9H41zM69 26h23v9H69zM69 38h23v9H69zM69 50h23v9H69zM69 62h23v9H69zM97 26h23v9H97zM97 38h23v9H97zM97 50h23v9H97zM125 26h23v9h-23zM125 38h23v9h-23z" class="e"/>',
  },
};
