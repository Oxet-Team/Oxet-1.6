/* All content shown in the mockup: settings, servers, players, weapons. */
'use strict';

// ---------- settings ----------
// Every row is one real option in the mod. cvar = the console name that will also control it.
const r = (id, group, label, def, min, max, step, cvar, extra) => ({ id, group, label, type: 'range', def, min, max, step, cvar, ...extra });
const t = (id, group, label, def, cvar, extra) => ({ id, group, label, type: 'toggle', def, cvar, ...extra });
const s = (id, group, label, def, options, cvar, extra) => ({ id, group, label, type: 'select', def, options, cvar, ...extra });
const c = (id, group, label, def, cvar, extra) => ({ id, group, label, type: 'colour', def, cvar, ...extra });

// Rows wrapped in A() only show in Advanced. A colour with "follow" copies another colour until the player picks one.
const A = x => ({ ...x, adv: true });
const f = (id, group, label, follow, cvar) => A(c(id, group, label, '', cvar, { follow }));

const SETTINGS = {
  colours: { name: 'Look', rows: [
    { id: 'look', group: 'Look', label: 'Look', type: 'pick', def: 'modern', options: { modern: 1, original: 1 }, cvar: 'ox_look' },
    c('t', 'Teams', 'Terrorists', '#ff7a66', 'ox_team_t_color'), c('ct', 'Teams', 'Counter-Terrorists', '#9accff', 'ox_team_ct_color'),
    s('theme', 'Menus', 'Theme', 'olive', { olive: 'Olive', dust: 'Dust', night: 'Night', steam: 'Steam 2003' }, 'ox_theme'),
    A(c('mPanel', 'Menus', 'Windows', '', 'ox_ui_window_color', { theme: '--panel' })), A(c('mRaise', 'Menus', 'Buttons', '', 'ox_ui_button_color', { theme: '--raise' })), A(c('mDeep', 'Menus', 'Lists', '', 'ox_ui_list_color', { theme: '--deep' })),
    A(c('mText', 'Menus', 'Text', '', 'ox_ui_text_color', { theme: '--text' })), A(c('mHi', 'Menus', 'Highlight', '', 'ox_ui_highlight_color', { theme: '--brass' })),
  ] },
  crosshair: { name: 'Crosshair', preview: true, rows: [
    s('xStyle', 'Shape', 'Style', 'cross', { cross: 'Cross', t: 'T-shape', circle: 'Circle', dot: 'Dot only' }, 'ox_xhair_style'),
    r('xSize', 'Shape', 'Length', 7, 1, 30, 1, 'ox_xhair_size'),
    r('xGap', 'Shape', 'Gap', 4, 0, 20, 1, 'ox_xhair_gap'),
    r('xThick', 'Shape', 'Thickness', 2, 1, 8, 1, 'ox_xhair_thickness'),
    A(t('xDot', 'Shape', 'Centre dot', false, 'ox_xhair_dot')),
    c('xColour', 'Colours', 'Crosshair', '#50e650', 'ox_xhair_color'),
    f('xDotColour', 'Colours', 'Centre dot', 'xColour', 'ox_xhair_dot_color'),
    A(c('xOutColour', 'Colours', 'Outline', '#000000', 'ox_xhair_outline_color')),
    A(r('xOutline', 'Look', 'Outline thickness', 1, 0, 4, 1, 'ox_xhair_outline')),
    A(r('xAlpha', 'Look', 'Opacity', 100, 10, 100, 5, 'ox_xhair_alpha', { unit: '%' })),
    A(t('xDynamic', 'Behaviour', 'Expand when moving and shooting', true, 'ox_xhair_dynamic')),
  ] },
  hud: { name: 'HUD', preview: true, rows: [
    r('hScale', 'Look', 'Overall size', 100, 60, 160, 5, 'ox_hud_scale', { unit: '%' }),
    t('hBack', 'Look', 'Dark background behind text', true, 'ox_hud_background'),
    t('hBars', 'Look', 'Bars under health and armour', true, 'ox_hud_bars'),
    A(s('hFont', 'Look', 'Number style', 'narrow', { narrow: 'Narrow', wide: 'Wide', plain: 'Plain' }, 'ox_hud_font')),
    A(r('hAlpha', 'Look', 'Number opacity', 95, 20, 100, 5, 'ox_hud_alpha', { unit: '%' })),
    A(r('hBackA', 'Look', 'Background opacity', 65, 0, 100, 5, 'ox_hud_background_alpha', { unit: '%' })),
    c('hColour', 'Colours', 'Whole HUD', '#ffb01f', 'ox_hud_color'),
    f('hHealth', 'Colours', 'Health', 'hColour', 'ox_hud_health_color'), f('hArmor', 'Colours', 'Armour', 'hColour', 'ox_hud_armor_color'),
    f('hClock', 'Colours', 'Round clock', 'hColour', 'ox_hud_clock_color'), f('hMoney', 'Colours', 'Money', 'hColour', 'ox_hud_money_color'), f('hAmmo', 'Colours', 'Ammo', 'hColour', 'ox_hud_ammo_color'),
    A(c('hLowC', 'Colours', 'Low health and ammo', '#ff5a45', 'ox_hud_low_color')), A(c('hZone', 'Colours', 'Status icons', '#6fe06a', 'ox_hud_status_color')), A(c('hBg', 'Colours', 'Background', '#1d2118', 'ox_hud_background_color')),
    A(t('hLow', 'Behaviour', 'Change colour on low health and ammo', true, 'ox_hud_lowcolor')),
    t('hAlive', 'Behaviour', 'Show score at the top', true, 'ox_hud_score'),
  ] },
  weapon: { name: 'Weapon', preview: true, rows: [
    s('gHand', 'Position', 'Hand', 'right', { right: 'Right', left: 'Left' }, 'cl_righthand'),
    r('gFov', 'Position', 'Weapon field of view', 74, 54, 100, 1, 'viewmodel_fov', { unit: '°' }),
    A(r('gX', 'Position', 'Left or right', 0, -5, 5, .5, 'viewmodel_offset_x')),
    A(r('gY', 'Position', 'Up or down', 0, -5, 5, .5, 'viewmodel_offset_y')),
    A(r('gZ', 'Position', 'Forward or back', 0, -5, 5, .5, 'viewmodel_offset_z')),
    s('gBobStyle', 'Movement', 'Walking style', 'modern', { classic: 'Classic', modern: 'Modern', off: 'Off' }, 'cl_bobstyle'),
    A(r('gBob', 'Movement', 'Walking amount', 100, 0, 200, 10, 'ox_bob_scale', { unit: '%' })),
    A(r('gSway', 'Movement', 'Sway when turning', 100, 0, 200, 10, 'viewmodel_lag_scale', { unit: '%' })),
  ] },
  radar: { name: 'Radar', preview: true, rows: [
    t('rShow', 'Radar', 'Show radar', true, 'ox_radar'),
    s('rShape', 'Radar', 'Shape', 'round', { round: 'Round', square: 'Square' }, 'ox_radar_shape'),
    r('rZoom', 'Radar', 'Zoom', 100, 50, 200, 10, 'ox_radar_zoom', { unit: '%' }),
    A(r('rAlpha', 'Radar', 'Background opacity', 60, 0, 100, 5, 'ox_radar_alpha', { unit: '%' })),
    A(r('rIcon', 'Radar', 'Player dot size', 100, 60, 200, 10, 'ox_radar_icon_scale', { unit: '%' })),
    A(t('rRotate', 'Radar', 'Turn with the view', true, 'ox_radar_rotate')),
    A(t('rMap', 'Radar', 'Draw the map', true, 'ox_radar_map', { note: 'The original radar is a plain dish with dots' })),
    t('rNames', 'Radar', 'Teammate names', false, 'ox_radar_names', { note: 'Shows teammates and the bomb carrier only, like the original radar' }),
    f('rMate', 'Colours', 'Teammates', 'ct', 'ox_radar_mate_color'), A(c('rMe', 'Colours', 'Me', '#ffffff', 'ox_radar_self_color')),
    A(c('rWall', 'Colours', 'Walls', '#f0e1be', 'ox_radar_wall_color')), A(c('rFloor', 'Colours', 'Floor', '#d6be8c', 'ox_radar_floor_color')), A(c('rBg', 'Colours', 'Background', '#1c2118', 'ox_radar_background_color')), f('rEdge', 'Colours', 'Border', 'hColour', 'ox_radar_border_color'),
  ] },
  killfeed: { name: 'Kills and chat', preview: true, rows: [
    s('kStyle', 'Killfeed', 'Style', 'oxet', { oxet: 'Boxes', classic: 'Classic' }, 'ox_kill_style'),
    r('kMax', 'Killfeed', 'Lines', 5, 1, 10, 1, 'ox_kill_max'),
    A(r('kTime', 'Killfeed', 'Time on screen', 6, 2, 15, 1, 'hud_deathnotice_time', { unit: ' s' })),
    A(r('kSize', 'Killfeed', 'Text size', 100, 70, 160, 5, 'ox_kill_scale', { unit: '%' })),
    A(t('kOwn', 'Killfeed', 'Mark my own kills', true, 'ox_kill_highlight')),
    A(r('kBgA', 'Killfeed', 'Background opacity', 80, 0, 100, 5, 'ox_kill_background_alpha', { unit: '%' })),
    c('kIcon', 'Killfeed colours', 'Weapon', '#ffffff', 'ox_kill_weapon_color'), f('kT', 'Killfeed colours', 'Terrorist names', 't', 'ox_kill_t_color'), f('kCT', 'Killfeed colours', 'Counter-Terrorist names', 'ct', 'ox_kill_ct_color'),
    A(c('kHead', 'Killfeed colours', 'Headshot', '#ff7a66', 'ox_kill_headshot_color')), A(c('kMine', 'Killfeed colours', 'My kills', '#dcc563', 'ox_kill_highlight_color')), A(c('kBg', 'Killfeed colours', 'Background', '#1d2118', 'ox_kill_background_color')),
    r('cLines', 'Chat', 'Lines', 5, 1, 10, 1, 'ox_chat_lines'),
    A(r('cSize', 'Chat', 'Text size', 100, 70, 160, 5, 'ox_chat_scale', { unit: '%' })),
    A(t('cRadio', 'Chat', 'Show radio messages', true, 'ox_chat_radio')), A(t('hChatFade', 'Chat', 'Fade out old chat', false, 'ox_chat_fade')),
    A(r('cBgA', 'Chat', 'Background opacity', 65, 0, 100, 5, 'ox_chat_background_alpha', { unit: '%' })),
    c('cText', 'Chat colours', 'Messages', '#ffd78a', 'ox_chat_color'), f('cRad', 'Chat colours', 'Radio messages', 'cText', 'ox_chat_radio_color'), f('cSys', 'Chat colours', 'Server messages', 'cText', 'ox_chat_server_color'),
    f('cT', 'Chat colours', 'Terrorist names', 't', 'ox_chat_t_color'), f('cCT', 'Chat colours', 'Counter-Terrorist names', 'ct', 'ox_chat_ct_color'), A(c('cBg', 'Chat colours', 'Background', '#1d2118', 'ox_chat_background_color')),
  ] },
  buy: { name: 'Buy menu', rows: [
    { id: 'buyStyle', group: 'Style', label: 'Style', type: 'pick', def: 'classic', options: { classic: 1, text: 1, wheel: 1, grid: 1 }, cvar: 'ox_buy_style' },
    f('bText', 'Colours', 'Text', 'hColour', 'ox_buy_color'), f('bHi', 'Colours', 'Highlight', 'hColour', 'ox_buy_highlight_color'), A(c('bNo', 'Colours', "Can't afford", '#ff7a66', 'ox_buy_poor_color')), A(c('bBg', 'Colours', 'Background', '#1d2118', 'ox_buy_background_color')),
    A(r('bAlpha', 'Look', 'Background opacity', 85, 20, 100, 5, 'ox_buy_alpha', { unit: '%' })),
  ] },
  video: { name: 'Video', rows: [
    s('res', 'Display', 'Resolution', '1080', { 768: '1024 × 768', 960: '1280 × 960', 1080: '1920 × 1080', 1440: '2560 × 1440', 2160: '3840 × 2160' }, null),
    s('win', 'Display', 'Mode', 'border', { full: 'Full screen', border: 'Borderless', window: 'Window' }, null),
    r('bright', 'Display', 'Brightness', 100, 60, 160, 5, 'brightness', { unit: '%' }),
    A(r('fps', 'Display', 'Frame limit', 100, 60, 500, 5, 'fps_max')),
    A(r('uiScale', 'Display', 'Menu size', 100, 80, 140, 5, 'ox_ui_scale', { unit: '%' })),
    A(t('wide', 'Display', 'Correct widescreen view', true, 'fov_horplus', { note: 'Off crops the top and bottom, as the older game does' })),
  ] },
  audio: { name: 'Audio', rows: [
    r('vol', 'Volume', 'Game', 60, 0, 100, 1, 'volume', { unit: '%' }),
    r('voice', 'Volume', 'Voice chat', 80, 0, 100, 1, 'voice_scale', { unit: '%' }),
    A(r('music', 'Volume', 'Menu music', 0, 0, 100, 1, 'MP3Volume', { unit: '%' })),
    t('voiceOn', 'Voice', 'Hear other players', true, 'voice_enable'),
    A(s('hit', 'Hit sound', 'When I hit someone', 'off', { off: 'Off', tick: 'Tick', thud: 'Thud' }, 'ox_hitsound', { note: 'Planned for version 2. Only works on servers that send hit messages' })),
  ] },
  controls: { name: 'Controls', rows: [
    r('sens', 'Mouse', 'Sensitivity', 2.4, .1, 10, .1, 'sensitivity'),
    t('invert', 'Mouse', 'Invert up and down', false, null),
    A(r('zoomSens', 'Mouse', 'Sensitivity when zoomed', 1.2, .1, 3, .1, 'zoom_sensitivity_ratio')),
    A(t('raw', 'Mouse', 'Raw input', true, 'm_rawinput')),
  ] },
  profiles: { name: 'Profiles', rows: [] },
};

// The two looks. Each keeps its own settings and HUD layout, so switching never loses anything.
// Original starts from what the 2003 game does. In the real mod it mostly means "leave the game's own drawing alone".
const LOOKS = {
  modern: { name: 'Modern', about: 'The Oxet design. Everything can be changed', set: {} },
  original: { name: 'Original', about: 'CS 1.6 the way it used to be', set: {
    theme: 'steam', t: '#ff4040', ct: '#99ccff',
    xSize: 9, xGap: 5, xThick: 1, xColour: '#32fa32', xOutline: 0, xDynamic: true,
    hColour: '#ffb41e', hBack: false, hBars: false, hAlive: false, hFont: 'wide', hAlpha: 95, hLowC: '#ff2a12', hZone: '#32c832',
    gFov: 90, gBobStyle: 'classic',
    rMap: false, rBg: '#1f4a24', rAlpha: 45, rEdge: '#58a05c', rMate: '#7dff7d', rMe: '#c8ffc8',
    kStyle: 'classic', kMax: 4, kOwn: false, kBgA: 0, kIcon: '#ff5000', kHead: '#ff5000',
    cText: '#ffb41e', cBgA: 0, buyStyle: 'classic', bBg: '#000000', bAlpha: 70, bNo: '#a08a5a',
  } },
};
const SHARED = ['video', 'audio', 'controls'];

const DEFAULTS = {};
const ROWS = {};
for (const k in SETTINGS) for (const row of SETTINGS[k].rows) { row.cat = k; row.base = row.def; DEFAULTS[row.id] = row.def; ROWS[row.id] = row; }

const PROFILES = [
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
  kit: ['0 0 24 24', 'M5 2l3 1 4 7 4-7 3-1-5 11 6 7-2 3-6-7-6 7-2-3 6-7z'],
  goggles: ['0 0 24 24', 'M2 8h20v7l-2 3h-5l-2-4h-2l-2 4H4l-2-3zm4 2v5h3l1-5zm8 0l1 5h3v-5z'],
  shieldgear: ['0 0 24 24', 'M5 1h14v20l-3 2H8l-3-2zm3 4v5h8V5z'],
  grenade: ['0 0 24 24', 'M9 1h6v3h4l1 6-2 1-1-4h-2a7 8 0 11-6 0z'],
};
const icon = (n, cls = '') => `<svg class="i ${cls}" viewBox="${ICON[n][0]}" aria-hidden="true"><path fill-rule="evenodd" d="${ICON[n][1]}"/></svg>`;
