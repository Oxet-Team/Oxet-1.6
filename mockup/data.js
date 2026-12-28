/* All content shown in the mockup: settings, servers, players, weapons. */
'use strict';

// ---------- settings ----------
// Every row is one real option in the mod. cvar = the console name that will also control it.
const r = (id, group, label, def, min, max, step, cvar, extra) => ({ id, group, label, type: 'range', def, min, max, step, cvar, ...extra });
const t = (id, group, label, def, cvar, extra) => ({ id, group, label, type: 'toggle', def, cvar, ...extra });
const s = (id, group, label, def, options, cvar, extra) => ({ id, group, label, type: 'select', def, options, cvar, ...extra });
const c = (id, group, label, def, cvar, extra) => ({ id, group, label, type: 'colour', def, cvar, ...extra });

const SETTINGS = {
  crosshair: { name: 'Crosshair', preview: true, rows: [
    s('xStyle', 'Shape', 'Style', 'cross', { cross: 'Cross', t: 'T-shape', circle: 'Circle', dot: 'Dot only' }, 'ox_xhair_style'),
    r('xSize', 'Shape', 'Length', 7, 1, 30, 1, 'ox_xhair_size'),
    r('xGap', 'Shape', 'Gap', 4, 0, 20, 1, 'ox_xhair_gap'),
    r('xThick', 'Shape', 'Thickness', 2, 1, 8, 1, 'ox_xhair_thickness'),
    t('xDot', 'Shape', 'Centre dot', false, 'ox_xhair_dot'),
    c('xColour', 'Look', 'Colour', '#50e650', 'ox_xhair_color'),
    r('xAlpha', 'Look', 'Opacity', 100, 10, 100, 5, 'ox_xhair_alpha', { unit: '%' }),
    r('xOutline', 'Look', 'Outline', 1, 0, 4, 1, 'ox_xhair_outline'),
    t('xDynamic', 'Behaviour', 'Expand when moving and shooting', true, 'ox_xhair_dynamic'),
  ] },
  hud: { name: 'HUD', preview: true, rows: [
    c('hColour', 'Look', 'Colour', '#ffb01f', 'ox_hud_color'),
    r('hAlpha', 'Look', 'Opacity', 95, 20, 100, 5, 'ox_hud_alpha', { unit: '%' }),
    r('hScale', 'Look', 'Overall size', 100, 60, 160, 5, 'ox_hud_scale', { unit: '%' }),
    t('hBack', 'Look', 'Dark background behind text', true, 'ox_hud_background'),
    t('hBars', 'Look', 'Show bars under health and armour', true, 'ox_hud_bars'),
    t('hLow', 'Behaviour', 'Turn red on low health and ammo', true, 'ox_hud_lowcolor'),
    t('hAlive', 'Behaviour', 'Show score at the top', true, 'ox_hud_score'),
    t('hChatFade', 'Behaviour', 'Fade out old chat', false, 'ox_chat_fade'),
  ] },
  weapon: { name: 'Weapon view', preview: true, rows: [
    r('gFov', 'Position', 'Weapon field of view', 74, 54, 100, 1, 'viewmodel_fov', { unit: '°' }),
    r('gX', 'Position', 'Left or right', 0, -5, 5, .5, 'viewmodel_offset_x'),
    r('gY', 'Position', 'Up or down', 0, -5, 5, .5, 'viewmodel_offset_y'),
    r('gZ', 'Position', 'Forward or back', 0, -5, 5, .5, 'viewmodel_offset_z'),
    s('gHand', 'Position', 'Hand', 'right', { right: 'Right', left: 'Left' }, 'cl_righthand'),
    s('gBobStyle', 'Movement', 'Walking style', 'modern', { classic: 'Classic', modern: 'Modern', off: 'Off' }, 'cl_bobstyle'),
    r('gBob', 'Movement', 'Walking amount', 100, 0, 200, 10, 'ox_bob_scale', { unit: '%' }),
    r('gSway', 'Movement', 'Sway when turning', 100, 0, 200, 10, 'viewmodel_lag_scale', { unit: '%' }),
    t('gWalk', 'Movement', 'Walk in the preview', false, null, { note: 'Only affects this preview' }),
  ] },
  radar: { name: 'Radar', preview: true, rows: [
    t('rShow', 'Radar', 'Show radar', true, 'ox_radar'),
    s('rShape', 'Radar', 'Shape', 'round', { round: 'Round', square: 'Square' }, 'ox_radar_shape'),
    r('rZoom', 'Radar', 'Zoom', 100, 50, 200, 10, 'ox_radar_zoom', { unit: '%' }),
    r('rAlpha', 'Radar', 'Background opacity', 60, 0, 100, 5, 'ox_radar_alpha', { unit: '%' }),
    t('rRotate', 'Radar', 'Turn with the view', true, 'ox_radar_rotate'),
    t('rNames', 'Radar', 'Teammate names', false, 'ox_radar_names', { note: 'Shows teammates and the bomb carrier only, like the original radar' }),
  ] },
  killfeed: { name: 'Killfeed and chat', preview: true, rows: [
    s('kStyle', 'Killfeed', 'Style', 'oxet', { oxet: 'Oxet', classic: 'Classic' }, 'ox_kill_style'),
    r('kMax', 'Killfeed', 'Lines', 5, 1, 10, 1, 'ox_kill_max'),
    r('kTime', 'Killfeed', 'Time on screen', 6, 2, 15, 1, 'hud_deathnotice_time', { unit: ' s' }),
    t('kOwn', 'Killfeed', 'Outline my own kills', true, 'ox_kill_highlight'),
    r('cLines', 'Chat', 'Lines', 5, 1, 10, 1, 'ox_chat_lines'),
    t('cRadio', 'Chat', 'Show radio messages', true, 'ox_chat_radio'),
  ] },
  video: { name: 'Video', preview: true, rows: [
    r('fov', 'View', 'Field of view', 90, 75, 100, 1, 'ox_fov', { unit: '°' }),
    t('wide', 'View', 'Correct widescreen view', true, 'fov_horplus', { note: 'Off crops the top and bottom, as the older game does' }),
    s('res', 'Display', 'Resolution', '1080', { 768: '1024 × 768', 960: '1280 × 960', 1080: '1920 × 1080', 1440: '2560 × 1440', 2160: '3840 × 2160' }, null),
    s('win', 'Display', 'Mode', 'border', { full: 'Full screen', border: 'Borderless', window: 'Window' }, null),
    r('fps', 'Display', 'Frame limit', 100, 60, 500, 5, 'fps_max'),
    r('uiScale', 'Display', 'Menu size', 100, 80, 140, 5, 'ox_ui_scale', { unit: '%' }),
    r('bright', 'Display', 'Brightness', 100, 60, 160, 5, 'brightness', { unit: '%' }),
  ] },
  audio: { name: 'Audio', rows: [
    r('vol', 'Volume', 'Game', 60, 0, 100, 1, 'volume', { unit: '%' }),
    r('music', 'Volume', 'Menu music', 0, 0, 100, 1, 'MP3Volume', { unit: '%' }),
    r('voice', 'Volume', 'Voice chat', 80, 0, 100, 1, 'voice_scale', { unit: '%' }),
    t('voiceOn', 'Voice', 'Hear other players', true, 'voice_enable'),
    s('hit', 'Hit sound', 'When I hit someone', 'off', { off: 'Off', tick: 'Tick', thud: 'Thud' }, 'ox_hitsound', { note: 'Planned for version 2. Only works on servers that send hit messages' }),
  ] },
  controls: { name: 'Mouse and keys', rows: [
    r('sens', 'Mouse', 'Sensitivity', 2.4, .1, 10, .1, 'sensitivity'),
    r('zoomSens', 'Mouse', 'Sensitivity when zoomed', 1.2, .1, 3, .1, 'zoom_sensitivity_ratio'),
    t('raw', 'Mouse', 'Raw input', true, 'm_rawinput'),
    t('invert', 'Mouse', 'Invert up and down', false, null),
  ], keys: true },
  profiles: { name: 'Themes and profiles', custom: 'profiles', rows: [
    s('theme', 'Theme', 'Menu theme', 'olive', { olive: 'Olive', dust: 'Dust', night: 'Night' }, 'ox_theme'),
  ] },
};

const DEFAULTS = {};
for (const k in SETTINGS) for (const row of SETTINGS[k].rows) { row.cat = k; DEFAULTS[row.id] = row.def; }

const PROFILES = [
  { name: 'Classic 1.6', about: 'The original look, with widescreen fixed', set: { hBars: false, hBack: false, hAlive: false, kStyle: 'classic', rShape: 'round', gBobStyle: 'classic', gFov: 90, xDynamic: true, xOutline: 0, hColour: '#ffb01f', xColour: '#50e650' }, layout: 'classic' },
  { name: 'Oxet default', about: 'Bars, score at the top, modern weapon movement', set: {}, layout: 'classic' },
  { name: 'Focus', about: 'Small HUD near the centre, still weapon', set: { xStyle: 'cross', xSize: 4, xGap: 2, xDynamic: false, xColour: '#00ffd5', hScale: 85, gBob: 0, gSway: 0, hColour: '#e8f0ff', hBars: false }, layout: 'centred' },
];

const KEYS = [
  ['Move forward', 'W'], ['Move back', 'S'], ['Move left', 'A'], ['Move right', 'D'], ['Jump', 'Space'], ['Duck', 'Ctrl'], ['Walk', 'Shift'],
  ['Fire', 'Mouse 1'], ['Zoom or silencer', 'Mouse 2'], ['Reload', 'R'], ['Drop weapon', 'G'], ['Use', 'E'],
  ['Buy menu', 'B'], ['Scoreboard', 'Tab'], ['Choose team', 'M'], ['Chat', 'Y'], ['Team chat', 'U'], ['Radio 1', 'Z'], ['Voice', 'K'],
  ['Oxet settings', 'Insert'], ['Console', '`'],
];

// ---------- servers (invented; addresses come from ranges reserved for documentation) ----------
const SERVERS = [
  ['Old Guard | Dust2 only', 'de_dust2', 27, 32, 14, 1, 0, 'Classic', '203.0.113.10:27015'],
  ['Publika Classic #1', 'de_inferno', 31, 32, 22, 1, 0, 'Classic', '203.0.113.21:27015'],
  ['Publika Classic #2', 'de_nuke', 32, 32, 22, 1, 0, 'Classic', '203.0.113.21:27016'],
  ['Night Shift 5v5 mix', 'de_train', 10, 12, 31, 1, 1, 'Mix', '198.51.100.7:27015'],
  ['Deathmatch, instant respawn', 'de_dust2', 24, 24, 18, 1, 0, 'Deathmatch', '198.51.100.40:27020'],
  ['Headshots only | aim maps', 'aim_headshot', 11, 16, 27, 1, 0, 'Aim', '203.0.113.88:27015'],
  ['Zombie Plague, last stand', 'zm_ice_attack', 29, 32, 46, 0, 0, 'Zombie', '198.51.100.112:27015'],
  ['Jailbreak with friends', 'jail_xmf', 18, 32, 39, 0, 0, 'Jailbreak', '203.0.113.140:27018'],
  ['Surf for beginners', 'surf_ski_2', 13, 24, 52, 1, 0, 'Surf', '198.51.100.66:27015'],
  ['Kreedz climbing, all levels', 'kz_longjumps2', 6, 20, 35, 1, 0, 'Climb', '203.0.113.63:27015'],
  ['GunGame, knife to win', 'gg_simpsons_vs_flanders', 15, 20, 29, 1, 0, 'GunGame', '198.51.100.91:27015'],
  ['Office hours', 'cs_office', 9, 20, 24, 1, 0, 'Classic', '203.0.113.77:27015'],
  ['Assault and Militia rotation', 'cs_assault', 21, 32, 33, 1, 0, 'Classic', '203.0.113.190:27015'],
  ['Hide and seek, icy maps', 'hns_floppytown', 8, 24, 58, 0, 0, 'Hide and seek', '198.51.100.201:27015'],
  ['fy_ maps, no buying', 'fy_iceworld', 19, 20, 16, 1, 0, 'Fun', '203.0.113.5:27017'],
  ['Clan practice, private', 'de_cbble', 0, 12, 12, 1, 1, 'Mix', '198.51.100.18:27015'],
  ['Empty Aztec', 'de_aztec', 0, 24, 20, 1, 0, 'Classic', '203.0.113.44:27015'],
  ['Warcraft levels saved', 'de_dust', 17, 32, 41, 0, 0, 'Warcraft', '198.51.100.155:27015'],
].map((a, i) => ({ id: i, name: a[0], map: a[1], players: a[2], max: a[3], ping: a[4], vac: !!a[5], locked: !!a[6], mode: a[7], addr: a[8] }));

const MAPS = ['de_dust2', 'de_inferno', 'de_nuke', 'de_train', 'de_aztec', 'de_cbble', 'de_dust', 'cs_office', 'cs_assault', 'cs_italy', 'cs_militia', 'fy_iceworld'];

// ---------- players ----------
const ME = 'Rook';
const PLAYERS = [
  { n: ME, team: 'CT', k: 11, d: 6, p: 14 }, { n: 'kefir', team: 'CT', k: 14, d: 7, p: 21 }, { n: 'Old Marek', team: 'CT', k: 9, d: 9, p: 33 }, { n: 'tabasco', team: 'CT', k: 6, d: 10, p: 18, dead: true }, { n: 'nine lives', team: 'CT', k: 3, d: 11, p: 47 },
  { n: 'mortar', team: 'T', k: 16, d: 8, p: 12, bomb: true }, { n: 'PAPERCUT', team: 'T', k: 12, d: 9, p: 25 }, { n: 'zubr', team: 'T', k: 8, d: 8, p: 29, dead: true }, { n: 'left.click', team: 'T', k: 7, d: 10, p: 16 }, { n: 'Sunday', team: 'T', k: 2, d: 12, p: 61, dead: true },
];
const TEAM = { T: 'Terrorists', CT: 'Counter-Terrorists' };
const CLASSES = {
  T: ['Phoenix Connexion', 'Elite Crew', 'Arctic Avengers', 'Guerilla Warfare'],
  CT: ['Seal Team 6', 'GSG-9', 'SAS', 'GIGN'],
};

// ---------- buy menu: [name, price, side, clip, reserve, calibre] ----------
const SHOP = [
  { name: 'Handguns', icon: 'pistol', items: [['9×19mm Sidearm (Glock)', 400, '', 20, 120, '9 mm'], ['K&M .45 Tactical (USP)', 500, '', 12, 100, '.45 ACP'], ['228 Compact (P228)', 600, '', 13, 52, '.357 SIG'], ['Night Hawk .50C (Deagle)', 650, '', 7, 35, '.50 AE'], ['ES Five-Seven', 750, 'CT', 20, 100, '5.7 mm'], ['.40 Dual Elites', 800, 'T', 30, 120, '9 mm']] },
  { name: 'Shotguns', icon: 'shotgun', items: [['Leone 12 Gauge (M3)', 1700, '', 8, 32, '12 gauge'], ['Leone YG1265 (XM1014)', 3000, '', 7, 32, '12 gauge']] },
  { name: 'Submachine guns', icon: 'smg', items: [['Schmidt Machine Pistol (TMP)', 1250, 'CT', 30, 120, '9 mm'], ['Ingram MAC-10', 1400, 'T', 30, 100, '.45 ACP'], ['K&M Sub-Machine Gun (MP5)', 1500, '', 30, 120, '9 mm'], ['K&M UMP45', 1700, '', 25, 100, '.45 ACP'], ['ES C90 (P90)', 2350, '', 50, 100, '5.7 mm']] },
  { name: 'Rifles', icon: 'rifle', items: [['IDF Defender (Galil)', 2000, 'T', 35, 90, '5.56 mm'], ['Clarion 5.56 (FAMAS)', 2250, 'CT', 25, 90, '5.56 mm'], ['CV-47 (AK-47)', 2500, 'T', 30, 90, '7.62 mm'], ['Schmidt Scout', 2750, '', 10, 90, '7.62 mm'], ['Maverick M4A1', 3100, 'CT', 30, 90, '5.56 mm'], ['Bullpup (AUG)', 3500, 'CT', 30, 90, '5.56 mm'], ['Krieg 552 (SG552)', 3500, 'T', 30, 90, '5.56 mm'], ['Krieg 550 Commando', 4200, 'CT', 30, 90, '5.56 mm'], ['Magnum Sniper Rifle (AWP)', 4750, '', 10, 30, '.338'], ['D3/AU-1 (G3SG1)', 5000, 'T', 20, 90, '7.62 mm']] },
  { name: 'Machine guns', icon: 'mg', items: [['M249', 5750, '', 100, 200, '5.56 mm']] },
  { name: 'Primary ammo', icon: 'ammo', items: [['One magazine', 60, ''], ['Fill up', 180, '']] },
  { name: 'Secondary ammo', icon: 'ammo', items: [['One magazine', 25, ''], ['Fill up', 100, '']] },
  { name: 'Equipment', icon: 'armor', items: [['Kevlar vest', 650, ''], ['Kevlar vest and helmet', 1000, ''], ['Flashbang', 200, ''], ['HE grenade', 300, ''], ['Smoke grenade', 300, ''], ['Defuse kit', 200, 'CT'], ['Night vision', 1250, ''], ['Tactical shield', 2200, 'CT']] },
];

const RADIO = {
  Z: ['Radio commands', ['Cover me', 'You take the point', 'Hold this position', 'Regroup team', 'Follow me', 'Taking fire, need assistance']],
  X: ['Group radio commands', ['Go go go', 'Team, fall back', 'Stick together, team', 'Get in position and wait for my go', 'Storm the front', 'Report in, team']],
  C: ['Radio responses', ['Affirmative', 'Enemy spotted', 'Need backup', 'Sector clear', "I'm in position", 'Reporting in', "Get out of there, it's gonna blow", 'Negative', 'Enemy down']],
};

// ---------- icons (simple original shapes) ----------
const ICON = {
  health: ['0 0 20 20', 'M7 1h6v6h6v6h-6v6H7v-6H1V7h6z'],
  armor: ['0 0 20 20', 'M10 1l8 3v6c0 5-4 8-8 9-4-1-8-4-8-9V4z'],
  clock: ['0 0 20 20', 'M10 1a9 9 0 100 18 9 9 0 000-18zm0 2.4a6.6 6.6 0 110 13.2 6.6 6.6 0 010-13.2zM9 5v6l4.4 2.6 1-1.7L11 9.9V5z'],
  ammo: ['0 0 20 20', 'M3 19V8c0-3 1-5 2-7 1 2 2 4 2 7v11zM9 19V8c0-3 1-5 2-7 1 2 2 4 2 7v11zM15 19V8c0-3 1-5 2-7 1 2 2 4 2 7v11z'],
  cart: ['0 0 20 20', 'M1 2h3l1 3h14l-2 8H6L3.300 4H1zM6 15a2 2 0 110 4 2 2 0 010-4zm9 0a2 2 0 110 4 2 2 0 010-4z'],
  bomb: ['0 0 20 20', 'M2 6h16v12H2zM5 9v4h6V9zM13 9v2h2V9zM13 13v2h2v-2zM6 2h2v4H6zM8 2h5v2H8z'],
  head: ['0 0 20 20', 'M10 1a7 7 0 017 7c0 3-1 4-2 5v3h-3v3H8v-3H5v-3C4 12 3 11 3 8a7 7 0 017-7zM7 7a1.800 1.800 0 100 3.600A1.800 1.800 0 007 7zm6 0a1.800 1.800 0 100 3.600A1.800 1.800 0 0013 7z'],
  lock: ['0 0 20 20', 'M4 9V6a6 6 0 0112 0v3h1v10H3V9zm3 0h6V6a3 3 0 00-6 0z'],
  shield: ['0 0 20 20', 'M10 1l8 3v6c0 5-4 8-8 9-4-1-8-4-8-9V4zM8.800 13.500l6-6-1.600-1.600-4.400 4.500-2-2-1.600 1.500z'],
  star: ['0 0 20 20', 'M10 1l2.800 6 6.400.8-4.700 4.500 1.200 6.500L10 15.600l-5.700 3.200 1.200-6.500L.8 7.800 7.200 7z'],
  mic: ['0 0 20 20', 'M7 3a3 3 0 016 0v6a3 3 0 01-6 0zM4 8h2v1a4 4 0 008 0V8h2v1a6 6 0 01-5 6v2h3v2H6v-2h3v-2a6 6 0 01-5-6z'],
  pistol: ['0 0 60 24', 'M6 4h42v7H28l-2 3h-6l-3 9H7l3-11H6z'],
  shotgun: ['0 0 60 24', 'M1 9l12-2h45v3H40v3H26v-2h-6l-6 4-13 3z'],
  smg: ['0 0 60 24', 'M4 6h34V4h4v3h10v3H42v2H33l-1 11h-6l1-10h-6l-2 7h-6l2-8H4z'],
  rifle: ['0 0 60 24', 'M1 8l13-2h26V3h3v3h16v3H43v3H31c0 4-2 8-4 10l-5-2c2-2 3-5 3-8h-4l-2 6h-5l2-6-13 4z'],
  sniper: ['0 0 60 24', 'M1 11l13-3h4V7h-2V3h18v4h-2v1h27v3H36v2H24l-2 5h-5l1-5-17 5z'],
  mg: ['0 0 60 24', 'M1 7l12-1h28V4h3v2h15v3H46l3 12h-3l-4-10-4 10h-3l3-12h-6v10H20V11h-4l-2 5H9l2-5-10 3z'],
  knife: ['0 0 60 24', 'M2 13h16v-3h3v2l35-6c-6 7-16 10-35 10v2h-3v-2H2z'],
  grenade: ['0 0 24 24', 'M9 1h6v3h4l1 6-2 1-1-4h-2a7 8 0 11-6 0z'],
};
const icon = (n, cls = '') => `<svg class="i ${cls}" viewBox="${ICON[n][0]}" aria-hidden="true"><path fill-rule="evenodd" d="${ICON[n][1]}"/></svg>`;
