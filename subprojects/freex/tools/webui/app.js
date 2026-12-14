// The settings UI: connection, editor, picture. Plain script (file:// works, no build, no libraries).
// Uses config.js (FxConfig), lights.js (FxLights), proto.js (FxProto), device.js (deviceSvg), i18n/ja.js (I18N_JA).
'use strict';

const C = FxConfig, L = FxLights, P = FxProto;

// ---- texts ----
const LANG_KEY = 'freex.lang', THEME_KEY = 'freex.theme';
const S = {
  lang: localStorage.getItem(LANG_KEY) || (navigator.language.startsWith('ja') ? 'ja' : 'en'),
  theme: localStorage.getItem(THEME_KEY) || 'auto',
  link: null, port: null, dev: null, connecting: false, connectError: null, lost: false,
  base: null, cfg: null,              // the device's config, the edited one (both normalised: decode(encode()))
  P: 0, K: 0,                         // selected profile / key
  devProfile: null, bright: null, battery: null, body: 0,
  rec: null,                          // the action path being recorded ("press", "press.steps.1.action")
  custom: new Set(),                  // "p.k": light mode "custom" picked
  busy: null, progress: 0, toast: null, hl: null, modal: null,
  offline: false, fileName: null, offlineModel: 'Free3',   // file editing without a device
  view: null, guide: null,            // 'guide': the page about the power button (location.hash), its pictures
};
const t = (s, v = {}) => ((S.lang === 'ja' && I18N_JA[s]) || s).replace(/\{(\w+)\}/g, (_, k) => v[k]);
const esc = s => String(s).replace(/[&<>"']/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'}[c]));
const clone = o => JSON.parse(JSON.stringify(o));
const nowMs = () => Math.floor(performance.now() / 10) * 10;

// ---- names and labels ----
const TRIGGER_LABEL = {press: 'Press', tap: 'Tap', double: 'Double tap', hold: 'Hold'};
const TRIGGER_HELP = {
  press: 'Follows the key: down while the key is down, without delay. Works together with the others.',
  tap: 'A short press: released before the hold time. Waits for the double-tap time if a double tap is set.',
  double: 'Two taps within the double-tap time.',
  hold: 'The key is held longer than the hold time. Without a hold action, a long press counts as a tap.',
};
const TYPE_LABEL = {
  none: 'Nothing', key: 'Keyboard key', consumer: 'Media key', mouse_button: 'Mouse button',
  mouse_move: 'Mouse move / scroll', profile: 'Switch profile', macro: 'Macro (sequence)',
  absolute: 'Click at a screen position', touch: 'Touch at a screen position', swipe: 'Swipe',
};
const BASIC_TYPES = ['none', 'key', 'consumer', 'mouse_button', 'mouse_move', 'profile', 'macro'];
const ADVANCED_TYPES = ['absolute', 'touch', 'swipe'];
const STEP_TYPES = ['key', 'consumer', 'mouse_button', 'mouse_move', 'absolute', 'touch'];
const MOD_LABEL = {lctrl: 'Ctrl', lshift: 'Shift', lalt: 'Alt/Opt', lgui: 'Win/Cmd',
                   rctrl: 'Right Ctrl', rshift: 'Right Shift', ralt: 'Right Alt', rgui: 'Right Win'};
const CONSUMER_LABEL = {
  volume_up: 'Volume up', volume_down: 'Volume down', mute: 'Mute', play_pause: 'Play / pause',
  next_track: 'Next track', prev_track: 'Previous track', stop: 'Stop', brightness_up: 'Screen brighter',
  brightness_down: 'Screen darker', ac_back: 'Back (browser)', ac_forward: 'Forward (browser)',
  ac_home: 'Home (browser)', ac_search: 'Search',
};
const BUTTONS = ['Left', 'Right', 'Middle', 'Back', 'Forward'];
const STEP_OP_LABEL = {tap: 'Tap', down: 'Press down', up: 'Release', delay: 'Wait'};
const MACRO_MODE_LABEL = {once: 'Play once', while_held: 'Repeat while held', toggle: 'Start / stop on each press'};
const PROFILE_OP_LABEL = {next: 'Next profile', set: 'Go to profile', momentary: 'Profile while held'};
const KEY_LABEL = {
  enter: 'Enter', esc: 'Esc', backspace: 'Backspace', tab: 'Tab', space: 'Space', minus: '-', equal: '=',
  lbracket: '[', rbracket: ']', backslash: '\\', semicolon: ';', quote: "'", grave: '`', comma: ',', dot: '.',
  slash: '/', capslock: 'Caps Lock', printscreen: 'Print Screen', scrolllock: 'Scroll Lock', pause: 'Pause',
  insert: 'Insert', home: 'Home', pageup: 'Page Up', delete: 'Delete', end: 'End', pagedown: 'Page Down',
  right: '→', left: '←', down: '↓', up: '↑', numlock: 'Num Lock', menu: 'Menu',
  lctrl: 'Left Ctrl', lshift: 'Left Shift', lalt: 'Left Alt', lgui: 'Left Win/Cmd',
  rctrl: 'Right Ctrl', rshift: 'Right Shift', ralt: 'Right Alt', rgui: 'Right Win/Cmd',
};
// keys without a name in fxconfig (stored as numbers)
const USAGE_LABEL = {0x32: 'Intl #', 0x54: 'Num /', 0x55: 'Num *', 0x56: 'Num -', 0x57: 'Num +', 0x58: 'Num Enter',
  0x62: 'Num 0', 0x63: 'Num .', 0x64: 'Intl \\', 0x66: 'Power', 0x67: 'Num =', 0x85: 'Num ,', 0x87: 'Ro (\\ _)',
  0x88: 'Kana', 0x89: 'Yen (¥)', 0x8a: 'Henkan', 0x8b: 'Muhenkan', 0x90: 'Lang1 (Kana / Han)', 0x91: 'Lang2 (Eisu / Hanja)'};
for (let i = 1; i <= 9; i++) USAGE_LABEL[0x58 + i] = `Num ${i}`;
// KeyboardEvent.code -> HID usage (the physical key, whatever the layout)
const CODE_USAGE = {
  Enter: 0x28, Escape: 0x29, Backspace: 0x2a, Tab: 0x2b, Space: 0x2c, Minus: 0x2d, Equal: 0x2e, BracketLeft: 0x2f,
  BracketRight: 0x30, Backslash: 0x31, IntlHash: 0x32, Semicolon: 0x33, Quote: 0x34, Backquote: 0x35, Comma: 0x36,
  Period: 0x37, Slash: 0x38, CapsLock: 0x39, PrintScreen: 0x46, ScrollLock: 0x47, Pause: 0x48, Insert: 0x49,
  Home: 0x4a, PageUp: 0x4b, Delete: 0x4c, End: 0x4d, PageDown: 0x4e, ArrowRight: 0x4f, ArrowLeft: 0x50,
  ArrowDown: 0x51, ArrowUp: 0x52, NumLock: 0x53, NumpadDivide: 0x54, NumpadMultiply: 0x55, NumpadSubtract: 0x56,
  NumpadAdd: 0x57, NumpadEnter: 0x58, Numpad0: 0x62, NumpadDecimal: 0x63, IntlBackslash: 0x64, ContextMenu: 0x65,
  Power: 0x66, NumpadEqual: 0x67, NumpadComma: 0x85, IntlRo: 0x87, KanaMode: 0x88, IntlYen: 0x89, Convert: 0x8a,
  NonConvert: 0x8b, Lang1: 0x90, Lang2: 0x91,
};
for (let i = 0; i < 26; i++) CODE_USAGE['Key' + String.fromCharCode(65 + i)] = 0x04 + i;
for (let i = 0; i < 10; i++) CODE_USAGE['Digit' + ((i + 1) % 10)] = 0x1e + i;
for (let i = 1; i <= 9; i++) CODE_USAGE['Numpad' + i] = 0x58 + i;
for (let i = 0; i < 24; i++) CODE_USAGE['F' + (i + 1)] = i < 12 ? 0x3a + i : 0x68 + i - 12;
const CODE_MOD = {ControlLeft: 'lctrl', ShiftLeft: 'lshift', AltLeft: 'lalt', MetaLeft: 'lgui',
                  ControlRight: 'rctrl', ShiftRight: 'rshift', AltRight: 'ralt', MetaRight: 'rgui'};

const usageNum = u => typeof u === 'number' ? u : C.USAGES[u] ?? 0;
const usageVal = n => C.USAGE_NAMES.get(n) ?? n;   // as fxconfig's decode writes it
function usageLabel(u) {
  const n = usageNum(u), nm = C.USAGE_NAMES.get(n);
  if (nm) return KEY_LABEL[nm] ? t(KEY_LABEL[nm]) : nm.toUpperCase();
  return USAGE_LABEL[n] || '0x' + n.toString(16).padStart(2, '0');
}
function keyLabel(a) {
  const parts = (a.mods || []).map(m => t(MOD_LABEL[m]));
  if (usageNum(a.usage)) parts.push(usageLabel(a.usage));
  return parts.join(' + ') || '—';
}
function describe(a) {
  if (!a) return '';
  switch (a.type) {
    case 'key': return keyLabel(a);
    case 'consumer': return CONSUMER_LABEL[a.usage] ? t(CONSUMER_LABEL[a.usage]) : t('Media key') + ' ' + a.usage;
    case 'mouse_button': return BUTTONS.filter((_, i) => a.buttons & (1 << i)).map(b => t(b)).join(' + ') + ' ' + t('click');
    case 'mouse_move': return a.wheel || a.pan ? t('Scroll') : t('Mouse move');
    case 'profile': return a.op === 'next' ? t('Next profile') :
      t(a.op === 'momentary' ? 'Profile {n} while held' : 'Profile {n}', {n: a.index + 1});
    case 'macro': return t('Macro');
    default: return t(TYPE_LABEL[a.type] || a.type);
  }
}

// ---- body colours (id order = the device's ids, fxctl.py BODY_COLOURS) ----
// body / keycap colours: product photos, slightly muted; yellow keycaps from a photo of the device (session 23)
const BODY = [null, ['green', '#bccfa6', '#c8d7b2'], ['white', '#e4e4e1', '#ececea'], ['blue', '#9ccfd2', '#b5d6c3'],
              ['pink', '#ebe3d3', '#ecd0cf'], ['purple', '#c4b9dc', '#d6d3e8'], ['yellow', '#ddcd55', '#f0d29b'],
              ['orange', '#ec9a4e', '#f0bd7c']];
const BODY_UNSET = ['', '#c9c9cc', '#dadadc'];
const SWATCHES = ['white', 'red', 'green', 'blue', 'yellow', 'amber', 'cyan', 'magenta', 'purple'];

// ---- config helpers ----
const norm = cfg => C.decode(C.encode(cfg).blob);
const binding = (p = S.P, k = S.K) => S.cfg.profiles[p].keys[k];
const keyCount = () => S.dev ? S.dev.keys : 3;
function getPath(o, path) {
  for (const part of path.split('.')) o = o == null ? undefined : o[part];
  return o;
}
function setPath(o, path, v) {
  const parts = path.split('.'), last = parts.pop();
  for (const part of parts) o = o[part];
  if (v === undefined) delete o[last];
  else o[last] = v;
}

// the items counted as changes: per key the 4 actions, hold / double time, light colours and fade; the idle time
function changes() {
  if (!S.base || !S.cfg) return 0;
  let cur;
  try { cur = norm(S.cfg); } catch { cur = S.cfg; }
  const j = v => JSON.stringify(v ?? null);
  let n = j(cur.key_light_idle_s) !== j(S.base.key_light_idle_s) ? 1 : 0;
  for (let p = 0; p < C.PROFILES; p++)
    for (let k = 0; k < C.KEYS; k++) {
      const a = cur.profiles[p].keys[k], b = S.base.profiles[p].keys[k];
      for (const f of [...C.TRIGGERS, 'hold_ms', 'double_ms']) n += j(a[f]) !== j(b[f]);
      for (const f of ['idle', 'press', 'fade_ms']) n += j(a.light?.[f]) !== j(b.light?.[f]);
    }
  return n;
}
function encodeError() {
  try { C.encode(S.cfg); return null; } catch (e) { return e.message; }
}

function defaultAction(type) {
  switch (type) {
    case 'key': return {type, usage: 0};
    case 'consumer': return {type, usage: 'volume_up'};
    case 'mouse_button': return {type, buttons: 1};
    case 'mouse_move': return {type, dx: 0, dy: 0, wheel: 0, pan: 0, interval_ms: 0};
    case 'profile': return {type, op: 'next'};
    case 'absolute': return {type, x: 16384, y: 16384, buttons: 1};
    case 'touch': return {type, x: 16384, y: 16384, mode: 'tap'};
    case 'swipe': return {type, x0: 16384, y0: 24576, x1: 16384, y1: 8192, duration_ms: 300, steps: 20};
    case 'macro': return {type, mode: 'once', steps: [{op: 'tap', action: {type: 'key', usage: 'a'}}]};
    default: return undefined;
  }
}

// ---- lights in the picture ----
const LS = L.create();
let shownLights = '';
function idleSetting() {
  const v = S.cfg?.key_light_idle_s;
  return v === 'never' ? L.KEY_IDLE_NEVER : v || 0;
}
function lightCfg(p) {
  return [0, 1, 2].map(k => {
    const l = S.cfg.profiles[p].keys[k].light || {};
    return {idle: C.rgb(l.idle) || [0, 0, 0], press: C.rgb(l.press) || [0, 0, 0], fade_ms: l.fade_ms || 0};
  });
}
function lightFrame() {
  requestAnimationFrame(lightFrame);
  const svg = document.querySelector('.devsvg');
  if (!svg || !S.cfg || S.view) return;
  // brightness 255: the picture shows the configured colours, not the device's brightness K (README)
  const {out} = L.keycaps(LS, lightCfg(S.P), idleSetting(), nowMs(), 255);
  const lights = out.slice(0, keyCount()).map(c => c[0] | c[1] | c[2] ? c : null);
  const key = JSON.stringify(lights);
  if (key !== shownLights || svg.dataset.fresh) {
    delete svg.dataset.fresh;
    shownLights = key;
    setDeviceLights(svg, lights);
  }
}
const activity = () => L.activity(LS, nowMs());

// ---- connection ----
const FILTER = [{usbVendorId: P.VID, usbProductId: P.PID}];
const isLinux = /Linux/.test(navigator.userAgent) && !/Android/.test(navigator.userAgent);

const CONNECT_ERROR = {open: 'Could not open the port.', talk: 'The device did not answer.',
                       api: 'This browser did not give access to USB serial ports.'};
// on the start screen the error is shown there (with help); in the editor as a message
function connectFailed(kind, text) {
  S.connectError = {kind, text};
  if (S.cfg) return toast('error', `${t(CONNECT_ERROR[kind])} (${text})`);
  render();
}

async function connect(port) {
  if (S.connecting) return;
  S.connecting = true;
  S.connectError = null;
  render();
  try {
    if (!port) port = await navigator.serial.requestPort({filters: FILTER});
  } catch (e) {
    S.connecting = false;
    // NotFoundError: no port chosen; anything else: the browser does not give access
    if (e.name !== 'NotFoundError') return connectFailed('api', `${e.name}: ${e.message}`);
    render();
    return;
  }
  const link = new P.Link(port);
  try {
    await link.open();
  } catch (e) {
    S.connecting = false;
    return connectFailed('open', e.message);
  }
  try {
    const dev = await link.info();
    const blob = await link.configRead();
    const base = norm(C.decode(blob));
    // from the file editing: the edited settings stay (to be written); else only unwritten changes of the same model
    const fromFile = S.offline && S.cfg;
    const keep = fromFile || (S.cfg && S.dev && S.dev.model === dev.model && changes() > 0);
    if (S.link) await S.link.close();
    Object.assign(S, {link, port, dev, base, lost: false, connecting: false, offline: false, fileName: null});
    if (!keep) {
      S.cfg = clone(base);
      S.custom.clear();
      S.P = dev.profile ?? 0;
      S.K = 0;
    }
    if (S.K >= dev.keys) S.K = 0;
    S.body = await link.body();
    await poll();
    if (fromFile) toast('info', t('Connected. The settings being edited are kept; write them to use them.'));
    else if (keep) toast('info', t('Reconnected. Your changes are kept and not written yet.'));
  } catch (e) {
    await link.close();
    S.connecting = false;
    return connectFailed('talk', e.message);
  }
  activity();
  render();
}

// file editing without a device: model (the picture: Free2 has no k3), the settings to start with
function openOffline(cfg, fileName) {
  const model = S.offlineModel;
  Object.assign(S, {offline: true, fileName, dev: {model, keys: model === 'Free2' ? 2 : 3}, base: norm(cfg),
                    P: 0, K: 0, hl: null, rec: null, devProfile: null, bright: null, battery: null,
                    connectError: null, toast: null});
  S.cfg = clone(S.base);
  S.custom.clear();
  activity();
  render();
}

function setOfflineModel(model) {
  S.offlineModel = model;
  if (S.offline) {
    S.dev = {model, keys: model === 'Free2' ? 2 : 3};
    if (S.K >= S.dev.keys) S.K = 0;
  }
  render();
}

function closeFile() {
  if (changes() && !confirm(t('Close without saving the changes?'))) return;
  Object.assign(S, {offline: false, fileName: null, dev: null, base: null, cfg: null, toast: null, modal: null});
  render();
}

async function disconnect() {
  const link = S.link;
  Object.assign(S, {link: null, port: null, dev: null, base: null, cfg: null, lost: false, toast: null});
  render();
  if (link) await link.close();
}

function lostDevice() {
  if (!S.link) return;
  const link = S.link;
  S.link = null;
  S.port = null;
  S.lost = true;
  link.close();
  render();
}

async function poll() {
  const link = S.link;
  if (!link || S.busy) return;
  try {
    const dev = await link.info();
    const prof = await link.profile();
    const bright = await link.brightness();
    let battery = S.battery;
    try { battery = await link.batteryPct(); } catch {}
    if (link !== S.link) return;
    const before = JSON.stringify([S.dev, S.devProfile, S.bright, S.battery]);
    Object.assign(S, {dev, devProfile: prof.profile, bright, battery});
    if (JSON.stringify([S.dev, S.devProfile, S.bright, S.battery]) !== before) renderBar();
  } catch (e) {
    if (link.closed) lostDevice();
  }
}

// ---- device actions ----
function toast(kind, text) {
  S.toast = {kind, text};
  render();
}

async function write() {
  const err = encodeError();
  if (err) return toast('error', t('These settings cannot be written: {e}', {e: err}));
  const {blob, encoder} = C.encode(S.cfg);
  S.busy = 'write';
  S.progress = 0;
  S.toast = null;
  S.hl = null;
  render();
  try {
    await S.link.configWrite(blob, p => { S.progress = p; renderActions(); });
    S.base = C.decode(blob);
    S.cfg = clone(S.base);
    S.busy = null;
    toast('ok', t('Written. The device uses the new settings now.'));
  } catch (e) {
    S.busy = null;
    if (e.reject) {
      const {path} = encoder.locate(e.reject.offset);
      const name = t(C.ERRORS[e.reject.error] || String(e.reject.error));
      const where = path ? showPath(path) : t('header');
      toast('error', t('The device refused the settings ({e}) at {where}. Nothing was changed on the device.',
                       {e: name, where}));
    } else {
      toast('error', t('Writing failed: {e}. The device keeps its previous settings.', {e: e.message}));
      if (S.link?.closed) lostDevice();
    }
  }
}

// a JSON path of the encoder (profiles[0].keys[1].hold.steps[2]) -> select it in the UI, return its name
function showPath(path) {
  if (path === 'key_light_idle_s') {
    S.hl = 'idle';
    return t('Lights off');
  }
  const m = /^profiles\[(\d)\]\.keys\[(\d)\]\.(\w+)/.exec(path);
  if (!m) return path;
  S.P = +m[1];
  S.K = +m[2];
  S.hl = m[3];
  const what = m[3] === 'light' ? t('Keycap light') : t(TRIGGER_LABEL[m[3]] || m[3]);
  return `${t('Profile {n}', {n: S.P + 1})} · ${t('Key {n}', {n: S.K + 1})} · ${what}`;
}

async function resetDevice() {
  S.modal = null;
  S.busy = 'reset';
  render();
  try {
    await S.link.configReset();
    S.base = norm(C.decode(await S.link.configRead()));
    S.cfg = clone(S.base);
    S.custom.clear();
    S.busy = null;
    toast('ok', t('The device uses its default settings now.'));
  } catch (e) {
    S.busy = null;
    toast('error', t('Reset failed: {e}', {e: e.message}));
  }
}

function exportJson() {
  let cfg;
  try { cfg = norm(S.cfg); } catch (e) { return toast('error', t('These settings cannot be written: {e}', {e: e.message})); }
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([C.toText(cfg)], {type: 'application/json'}));
  a.download = S.offline && S.fileName ? S.fileName : `${(S.dev?.model || 'freex').toLowerCase()}-settings.json`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  if (S.offline) {
    // what is in the file now: no unsaved changes
    S.base = cfg;
    S.fileName = a.download;
    render();
  }
}

async function importJson(file) {
  try {
    const cfg = norm(JSON.parse(await file.text()));
    if (S.offline || !S.cfg) {
      openOffline(cfg, file.name);
      return toast('info', t('Opened "{f}".', {f: file.name}));
    }
    S.cfg = cfg;
    S.custom.clear();
    activity();
    toast('info', t('Imported "{f}". Not written to the device yet.', {f: file.name}));
  } catch (e) {
    toast('error', t('Cannot import "{f}": {e}', {f: file.name, e: e.message}));
  }
}

async function setBody(id) {
  if (!S.link) {
    S.body = id;    // file editing: only for the picture
    return render();
  }
  try {
    S.body = await S.link.body(id);
  } catch (e) {
    toast('error', t('Could not save the body colour: {e}', {e: e.message}));
  }
  render();
}

async function useProfile(p) {
  try {
    S.devProfile = (await S.link.profile(p)).profile;
  } catch (e) {
    toast('error', e.message);
  }
  render();
}

// ---- rendering ----
const ICON = {
  auto: '<svg width="14" height="14" viewBox="0 0 16 16"><circle cx="8" cy="8" r="6.5" fill="none" stroke="currentColor" stroke-width="1.4"/><path d="M8 1.5 A6.5 6.5 0 0 1 8 14.5 Z" fill="currentColor"/></svg>',
  light: '<svg width="14" height="14" viewBox="0 0 16 16"><circle cx="8" cy="8" r="3.2" fill="currentColor"/><g stroke="currentColor" stroke-width="1.4" stroke-linecap="round">' +
    [0, 45, 90, 135, 180, 225, 270, 315].map(a => `<line x1="8" y1="1.2" x2="8" y2="2.6" transform="rotate(${a} 8 8)"/>`).join('') + '</g></svg>',
  dark: '<svg width="14" height="14" viewBox="0 0 16 16"><path d="M10.5 1.8 A6.5 6.5 0 1 0 14.2 10.4 A5.2 5.2 0 0 1 10.5 1.8 Z" fill="currentColor"/></svg>',
  help: '<svg width="15" height="15" viewBox="0 0 16 16"><circle cx="8" cy="8" r="6.6" fill="none" stroke="currentColor" stroke-width="1.3"/><path d="M6.1 6.2 A1.95 1.95 0 1 1 8.6 8.1 C8.15 8.3 8 8.6 8 9.1 V9.6" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round"/><circle cx="8" cy="11.7" r=".9" fill="currentColor"/></svg>',
  eject: '<svg width="14" height="14" viewBox="0 0 16 16"><path d="M8 2.5 L13.5 9 H2.5 Z" fill="currentColor" stroke="currentColor" stroke-width="1.2" stroke-linejoin="round"/><rect x="2.5" y="11" width="11" height="2.2" rx=".8" fill="currentColor"/></svg>',
  close: '<svg width="14" height="14" viewBox="0 0 16 16"><path d="M3.5 3.5 L12.5 12.5 M12.5 3.5 L3.5 12.5" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>',
};
const iconButton = (cmd, icon, label) =>
  `<button class="iconbtn" data-cmd="${cmd}" title="${esc(t(label))}" aria-label="${esc(t(label))}">${ICON[icon]}</button>`;

function batteryIcon(pct, charging) {
  const col = pct < 25 ? '#ff3b30' : pct < 50 ? '#ff9500' : '#34c759';
  const w = Math.max(1.5, 19 * pct / 100);
  return `<svg width="27" height="13" viewBox="0 0 27 13" aria-label="battery ${pct} %">
    <rect x=".5" y=".5" width="23" height="12" rx="3.5" fill="none" stroke="currentColor" opacity=".45"/>
    <rect x="24.5" y="4" width="2" height="5" rx="1" fill="currentColor" opacity=".45"/>
    <rect x="2.5" y="2.5" width="${w}" height="8" rx="2" fill="${col}"/>
    ${charging ? '<path d="M13 1.5 L8.5 7 H11.5 L10.5 11.5 L15 6 H12 Z" fill="var(--text)" stroke="var(--bar)" stroke-width=".8"/>' : ''}
  </svg>`;
}

function applyTheme() {
  const dark = S.theme === 'dark' || (S.theme === 'auto' && matchMedia('(prefers-color-scheme: dark)').matches);
  document.documentElement.dataset.theme = dark ? 'dark' : 'light';
  document.documentElement.lang = S.lang;
}

function barHtml() {
  const prefs = `<div class="seg icons">${['auto', 'light', 'dark'].map(th =>
      `<span class="${th === S.theme ? 'on' : ''}" title="${esc(t({auto: 'Automatic', light: 'Light', dark: 'Dark'}[th]))}" data-settheme="${th}">${ICON[th]}</span>`).join('')}</div>
    <div class="seg">${[['en', 'EN'], ['ja', I18N_JA_NAME]].map(([l, n]) =>
      `<span class="${l === S.lang ? 'on' : ''}" data-lang="${l}">${n}</span>`).join('')}</div>`;
  if (S.view === 'guide')
    return `<div class="brand">freex</div><button class="plain" data-cmd="guide-back">${esc(t('‹ Back to settings'))}</button>
      <div class="spacer"></div>${prefs}`;
  const d = S.dev;
  let dev = '';
  if (d && S.offline) {
    dev = `<div class="seg">${['Free3', 'Free2'].map(m =>
      `<span class="${m === d.model ? 'on' : ''}" data-model="${m}" title="${esc(t('Model shown (the Free2 has no third key)'))}">${m}</span>`).join('')}</div>
      <span class="fw">${esc(S.fileName || t('New settings'))}</span>`;
  } else if (d) {
    const pct = S.battery;
    dev = `<div class="devname"><span class="ok ${S.lost ? 'off' : ''}"></span>${esc(d.model)}
      ${pct != null ? `<span class="batt" title="${esc(t('Battery'))} ${(d.battery_mv / 1000).toFixed(2)} V">${batteryIcon(pct, d.charge === 'charging')}${pct}%</span>` : ''}
      <span class="fw" title="${esc(d.build)}">FW 0x${d.fw.toString(16).padStart(4, '0')}</span></div>`;
  }
  return `<div class="brand">freex</div>${dev}<div class="spacer"></div>
    <a class="guidelink" href="#guide">${ICON.help}${esc(t('Keyboard guide'))}</a>${prefs}
    ${S.link ? iconButton('disconnect', 'eject', 'Disconnect') : S.offline ? iconButton('close-file', 'close', 'Close') : ''}`;
}
function renderBar() {
  const bar = document.querySelector('header.bar');
  if (bar) bar.innerHTML = barHtml();
  if (S.view) return;
  const tabs = document.querySelector('.profiles');
  if (tabs) tabs.outerHTML = tabsHtml();
  const sub = document.querySelector('.sub');
  if (sub) sub.innerHTML = subHtml();
  const br = document.querySelector('[data-hlname=bright]');
  if (br) br.innerHTML = brightRow();
}

function connectHtml() {
  const supported = 'serial' in navigator;
  let body;
  if (!supported) {
    body = `<p>${esc(t('This browser cannot talk to USB serial devices (Web Serial).'))}</p>
      <p>${esc(t('To change the keyboard directly, open this page in Google Chrome or Microsoft Edge (Linux, Windows or macOS).'))}</p>`;
  } else {
    let err = '';
    if (S.connectError) {
      const head = CONNECT_ERROR[S.connectError.kind];
      err = `<div class="error"><b>${esc(t(head))}</b>
        <span class="dim">${esc(S.connectError.text)}</span>
        ${S.connectError.kind === 'open' && isLinux ? `<p>${esc(t('On Linux your user needs access to serial devices. Run this once, then log out and in again:'))}</p>
          <pre>sudo usermod -aG dialout $USER</pre><p>${esc(t('Or install the udev rule from the README (tools/webui/README.md).'))}</p>` : ''}
        ${S.connectError.kind === 'open' ? `<p>${esc(t('Another program (or another tab) may be using the port.'))}</p>` : ''}
        ${S.connectError.kind === 'talk' ? `<p>${esc(t('Is it the freex firmware? Unplug the cable, plug it in again and retry.'))}</p>` : ''}
        ${S.connectError.kind === 'api' ? `<p>${esc(t('Use Google Chrome or Microsoft Edge, or edit a settings file below.'))}</p>` : ''}</div>`;
    }
    body = `<p>${esc(t('Plug the Free2 / Free3 into this computer with a USB cable, then choose it in the list.'))}</p>
      ${err}<button class="primary big" data-cmd="connect" ${S.connecting ? 'disabled' : ''}>${esc(t(S.connecting ? 'Connecting…' : 'Connect'))}</button>`;
  }
  const file = `<div class="offline"><h2>${esc(t('Edit a settings file'))}</h2>
    <div class="row"><div class="seg">${['Free3', 'Free2'].map(m =>
      `<span class="${m === S.offlineModel ? 'on' : ''}" data-model="${m}">${m}</span>`).join('')}</div>
    <button data-cmd="import">${esc(t('Open a file…'))}</button>
    <button data-cmd="new-file">${esc(t('Start from the default settings'))}</button></div></div>`;
  return `<main class="connect"><div class="card">${devicePicture(true)}
    <h1>${esc(t('Set up the device'))}</h1>${body}${file}</div></main>`;
}

function tabsHtml() {
  return `<div class="seg big profiles">${[0, 1, 2, 3].map(i =>
    `<span class="${i === S.P ? 'on' : ''}" data-profile="${i}">${i === S.devProfile ? `<i class="live" title="${esc(t('In use on the device'))}"></i>` : ''}${esc(t('Profile {n}', {n: i + 1}))}</span>`).join('')}</div>`;
}

function devicePicture(demo = false) {
  const keys = demo ? 3 : keyCount();
  const [, b, k] = demo ? BODY[1] : BODY[S.body] || BODY_UNSET;
  const labels = demo ? null : S.cfg.profiles[S.P].keys.slice(0, keys).map((x, i) =>
    [`k${i + 1}`, esc(describe(x.press || x.tap || x.hold || x.double) || '—')]);
  return deviceSvg({keys, body: b, keycap: k, selected: demo ? -1 : S.K, slide: keys === 3, labels});
}

function subHtml() {
  const active = S.P === S.devProfile;
  return `${esc(t('Profile {n}', {n: S.P + 1}))}${active ? ` · <span class="live-text">${esc(t('in use on the device'))}</span>` :
    S.link ? ` <button class="small" data-cmd="use-profile" title="${esc(t('Switch the device to this profile now (for the current host).'))}">${esc(t('Use on device'))}</button>` : ''}`;
}

// the controls of a row: one line, scrolled sideways when too wide
const row = (line, below = '') => `<div class="fields"><div class="line">${line}</div>${below}</div>`;
const help = text => `<span class="help" title="${esc(t(text))}">?</span>`;
const num = (path, v, min, max, extra = '') =>
  `<input type="number" data-f="${path}" min="${min}" max="${max}" value="${v ?? 0}" ${extra}>`;
const opt = (v, label, sel) => `<option value="${esc(v)}" ${sel ? 'selected' : ''}>${esc(label)}</option>`;
const chip = (cmd, on, label, extra = '') => `<span class="chip ${on ? 'on' : ''}" data-cmd="${cmd}" ${extra}>${esc(label)}</span>`;

function typeSelect(path, type, inStep) {
  const opts = inStep ? STEP_TYPES.map(v => opt(v, t(TYPE_LABEL[v]), v === type)).join('') :
    BASIC_TYPES.map(v => opt(v, t(TYPE_LABEL[v]), v === type)).join('') +
    `<optgroup label="${esc(t('Advanced'))}">${ADVANCED_TYPES.map(v => opt(v, t(TYPE_LABEL[v]), v === type)).join('')}</optgroup>`;
  return `<select class="type" data-type="${path}">${opts}</select>`;
}

function keyList(path) {
  const groups = [
    ['Letters', Object.keys(C.USAGES).filter(n => /^[a-z]$/.test(n))],
    ['Digits', Object.keys(C.USAGES).filter(n => /^[0-9]$/.test(n))],
    ['Function keys', Object.keys(C.USAGES).filter(n => /^f\d+$/.test(n))],
    ['Editing and navigation', ['enter', 'esc', 'backspace', 'tab', 'space', 'insert', 'delete', 'home', 'end', 'pageup',
                                'pagedown', 'up', 'down', 'left', 'right', 'capslock', 'printscreen', 'scrolllock',
                                'pause', 'numlock', 'menu']],
    ['Symbols', ['minus', 'equal', 'lbracket', 'rbracket', 'backslash', 'semicolon', 'quote', 'grave', 'comma', 'dot', 'slash']],
    ['Modifier keys', C.MODS],
    ['Number pad', [0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x62, 0x63, 0x67, 0x85]],
    ['International', [0x87, 0x88, 0x89, 0x8a, 0x8b, 0x90, 0x91, 0x32, 0x64]],
  ];
  return `<select class="pick" data-usage="${path}" title="${esc(t('Choose from a list'))}"><option value="" selected hidden>▾</option>
    ${groups.map(([g, list]) => `<optgroup label="${esc(t(g))}">${list.map(u => opt(usageNum(u), usageLabel(u), false)).join('')}</optgroup>`).join('')}
    <option value="0">${esc(t('No key (modifiers only)'))}</option></select>`;
}

// the fields of the action at path (relative to the selected key's binding)
function actionFields(path, a, inStep) {
  const ty = a ? a.type : 'none';
  let f = '', below = '';
  const coords = (xs, ys) => `<span class="lbl">X</span>${num(path + '.' + xs, a[xs], 0, 32767)}<span class="lbl">Y</span>${num(path + '.' + ys, a[ys], 0, 32767)}`;
  const buttons = field => BUTTONS.map((b, i) => chip('bit', a[field] & (1 << i), t(b), `data-p="${path}.${field}" data-bit="${i}"`)).join('');
  if (ty === 'key') {
    const mods = a.mods || [];
    const shown = C.MODS.filter((m, i) => i < 4 || mods.includes(m));
    const rec = S.rec === path;
    f = `${inStep ? '' : `<div class="mods">${shown.map(m => chip('mod', mods.includes(m), t(MOD_LABEL[m]), `data-p="${path}" data-mod="${m}"`)).join('')}</div>
      <span class="plus">+</span>`}<button class="keycap ${rec ? 'rec' : ''}" data-cmd="rec" data-p="${path}" title="${esc(t('Click, then press the key to use'))}">${
        rec ? esc(t('Press a key…')) : esc(inStep ? keyLabel(a) : usageNum(a.usage) ? usageLabel(a.usage) : '—')}</button>${keyList(path)}`;
  } else if (ty === 'consumer') {
    const known = typeof a.usage === 'string' && CONSUMER_LABEL[a.usage];
    f = `<select data-consumer="${path}">${Object.keys(C.CONSUMER).map(k => opt(k, t(CONSUMER_LABEL[k]), k === a.usage)).join('')}
      ${opt('other', t('Other (code)'), !known)}</select>
      ${known ? '' : `<span class="lbl">0x</span><input type="text" class="hex" data-hex="${path}.usage" value="${usageCode(a.usage)}" title="${esc(t('HID consumer usage, 0..fff'))}">`}`;
  } else if (ty === 'mouse_button') {
    f = buttons('buttons');
  } else if (ty === 'mouse_move') {
    f = `<span class="lbl">X</span>${num(path + '.dx', a.dx, -128, 127)}<span class="lbl">Y</span>${num(path + '.dy', a.dy, -128, 127)}
      <span class="lbl">${esc(t('Wheel'))}</span>${num(path + '.wheel', a.wheel, -127, 127)}
      <span class="lbl">${esc(t('Pan'))}</span>${num(path + '.pan', a.pan, -127, 127)}
      ${inStep ? '' : `<span class="lbl">${esc(t('every'))}</span>${num(path + '.interval_ms', a.interval_ms, 0, 255, `title="${esc(t('Repeat while held, every this many ms. 0: once.'))}"`)}<span class="lbl">ms</span>`}`;
  } else if (ty === 'profile') {
    f = `<select data-f="${path}.op" data-kind="str">${C.PROFILE_OPS.map(o => opt(o, t(PROFILE_OP_LABEL[o]), o === a.op)).join('')}</select>
      ${a.op === 'next' ? '' : `<select data-f="${path}.index">${[0, 1, 2, 3].map(i => opt(i, t('Profile {n}', {n: i + 1}), i === a.index)).join('')}</select>`}`;
  } else if (ty === 'absolute') {
    f = coords('x', 'y') + buttons('buttons');
  } else if (ty === 'touch') {
    f = coords('x', 'y') + (inStep ? '' : `<select data-f="${path}.mode" data-kind="str">${C.TOUCH_MODES.map(m =>
      opt(m, t(m === 'hold' ? 'Touch while held' : 'Short tap'), m === a.mode)).join('')}</select>`);
  } else if (ty === 'swipe') {
    f = `<span class="lbl">${esc(t('from'))}</span>${coords('x0', 'y0')}<span class="lbl">${esc(t('to'))}</span>${coords('x1', 'y1')}
      <span class="lbl">${esc(t('in'))}</span>${num(path + '.duration_ms', a.duration_ms, 0, 65535)}<span class="lbl">ms,</span>
      ${num(path + '.steps', a.steps, 0, 255, `title="${esc(t('Moves on the way (0 = 1)'))}"`)}<span class="lbl">${esc(t('steps'))}</span>`;
  } else if (ty === 'macro') {
    f = `<select data-f="${path}.mode" data-kind="str">${C.MACRO_MODES.map(m => opt(m, t(MACRO_MODE_LABEL[m]), m === a.mode)).join('')}</select>
      ${a.mode === 'once' ? `<span class="lbl">×</span>${num(path + '.repeat', a.repeat || 1, 1, 255, `title="${esc(t('How many times'))}"`)}` : ''}`;
    below = `<div class="macro">${a.steps.map((s, i) => {
      const sp = `${path}.steps.${i}`;
      const op = `<select data-stepop="${sp}">${C.STEP_OPS.map(o => opt(o, t(STEP_OP_LABEL[o]), o === s.op)).join('')}</select>`;
      const rest = s.op === 'delay' ? `${num(sp + '.ms', s.ms, 0, 65535)}<span class="lbl">ms</span>` :
        typeSelect(sp + '.action', s.action.type, true) + actionFields(sp + '.action', s.action, true).line;
      return `<div class="step"><span class="no">${i + 1}</span>${op}${rest}<span class="spacer"></span>
        <button class="plain small" data-cmd="step-up" data-p="${sp}" ${i ? '' : 'disabled'} title="${esc(t('Move up'))}">↑</button>
        <button class="plain small" data-cmd="step-del" data-p="${sp}" title="${esc(t('Remove'))}">✕</button></div>`;
    }).join('')}
      <div class="step"><button class="small" data-cmd="step-add" data-p="${path}">${esc(t('+ Add step'))}</button></div></div>`;
  }
  return {line: f, below};
}

function usageCode(u) {
  const n = typeof u === 'number' ? u : C.CONSUMER[u] ?? 0;
  return n.toString(16);
}

function actionRow(trigger, a) {
  const {line, below} = actionFields(trigger, a, false);
  return `<div class="item ${a ? '' : 'empty'} ${S.hl === trigger ? 'hl' : ''}"><span class="name">${esc(t(TRIGGER_LABEL[trigger]))}
    ${help(TRIGGER_HELP[trigger])}</span>${row(typeSelect(trigger, a ? a.type : 'none', false) + line, below)}</div>`;
}

// the colour + brightness of a stored colour: a preset or the colour picked last, if one of them gives exactly
// this value at its brightness (else the colour scaled up, which can differ a little after rounding)
// "profile.key.row" -> {base, p}: the full-scale colour picked last (swatch or colour picker) and the brightness
// set last. Several brightness values can give the same stored value (1-8 % are all 1): the one set is shown.
const picked = new Map();
function colourOf(row, stored) {
  const c = stored ? C.rgb(stored) : null, memo = picked.get(`${S.P}.${S.K}.${row}`);
  if (c && memo && L.joinColour(memo.base, memo.p)?.join() === c.join()) return {base: memo.base.slice(), p: memo.p};
  return L.matchColour(c, [memo?.base, ...SWATCHES.map(n => C.COLOURS[n])]);
}

// a colour row: the colour (swatches, other colour) and its brightness (the stored RGB is the colour scaled)
function swatches(row, sel) {
  const split = colourOf(row, sel);
  const baseHex = split ? C.hex2(split.base) : null;
  const named = !split || SWATCHES.some(c => C.hex2(C.COLOURS[c]) === baseHex);
  const p = split ? split.p : 100;
  return `<span class="swatches"><span class="sw off ${!split ? 'sel' : ''}" title="${esc(t('Off'))}" data-cmd="colour" data-row="${row}" data-c=""></span>${SWATCHES.map(c =>
    `<span class="sw ${C.hex2(C.COLOURS[c]) === baseHex ? 'sel' : ''}" style="background:#${C.hex2(C.COLOURS[c])}" title="${esc(t(c))}" data-cmd="colour" data-row="${row}" data-c="${C.hex2(C.COLOURS[c])}"></span>`).join('')}
    <label class="sw custom ${named ? '' : 'sel'}" title="${esc(t('Other colour'))}"><i style="${named ? '' : `background:#${baseHex}`}"></i>
      <input type="color" data-colour="${row}" value="#${baseHex || 'ffffff'}"></label></span>
    <span class="bright ${split ? '' : 'off'}" title="${esc(t('Brightness of this colour (the device brightness applies on top)'))}">
      <svg width="13" height="13" viewBox="0 0 16 16"><circle cx="8" cy="8" r="3.2" fill="currentColor"/><g stroke="currentColor" stroke-width="1.4" stroke-linecap="round">${
        [0, 45, 90, 135, 180, 225, 270, 315].map(a => `<line x1="8" y1="1.2" x2="8" y2="2.6" transform="rotate(${a} 8 8)"/>`).join('')}</g></svg>
      <input type="range" min="1" max="100" step="1" data-bright="${row}" value="${p}" ${split ? '' : 'disabled'}>
      <input type="number" class="pct" data-brightnum="${row}" min="1" max="100" step="1" value="${p}" ${split ? '' : 'disabled'}><span class="lbl">%</span></span>`;
}

function lightKind(p, k) {
  const l = S.cfg.profiles[p].keys[k].light || {};
  if (S.custom.has(`${p}.${k}`)) return 'custom';
  const i = C.rgb(l.idle), pr = C.rgb(l.press);
  if (!i && !pr) return 'off';
  if (i && pr && i.join() === pr.join()) return 'steady';
  return !i ? 'flash' : 'custom';
}

function lightGroup(b) {
  const l = b.light || {}, kind = lightKind(S.P, S.K);
  const modes = [['off', 'Off'], ['steady', 'Always on'], ['flash', 'On press'], ['custom', 'Custom']];
  return `<div class="group ${S.hl === 'light' ? 'hl' : ''}">
    <div class="item"><span class="name">${esc(t('Mode'))}${help('Off: dark. Always on: one colour. On press: lit while the key is down, then it fades. Custom: any colours for key up and key down.')}</span>${row(`<div class="seg">${modes.map(([k, v]) =>
      `<span class="${k === kind ? 'on' : ''}" data-cmd="lightmode" data-mode="${k}">${esc(t(v))}</span>`).join('')}</div>`)}</div>
    <div class="item ${kind === 'flash' || kind === 'off' ? 'empty' : ''}"><span class="name">${esc(t('Key up'))}</span>${row(swatches('idle', l.idle))}</div>
    <div class="item ${kind === 'off' ? 'empty' : ''}"><span class="name">${esc(t('Key down'))}</span>${row(swatches('press', l.press))}</div>
    <div class="item"><span class="name">${esc(t('Fade out'))}${help('After the key is released, the light goes from the key-down colour back to the key-up colour in this time.')}</span>${row(
      `<input type="range" min="0" max="3000" step="10" data-fade value="${Math.min(l.fade_ms || 0, 3000)}">${num('light.fade_ms', l.fade_ms || 0, 0, C.LIGHT_FADE_MAX_MS, 'data-fadenum')}<span class="lbl">ms</span>`)}</div>
  </div>`;
}

const IDLE_CHOICES = [0, 10, 60, 120, 300, 600, 1800, 'never'];
function idleLabel(v) {
  if (v === 0) return t('after 30 s (default)');
  if (v === 'never') return t('never');
  return v % 60 === 0 ? t('after {n} min', {n: v / 60}) : t('after {n} s', {n: v});
}
function brightHtml() {
  const step = v => {
    if (v == null) return '–';
    let i = L.STEPS.findIndex(s => s >= v);
    if (i < 0) i = L.STEPS.length - 1;
    return `${i + 1}/${L.STEPS.length}`;
  };
  return `<span>${esc(t('Status lights'))} <b>${step(S.bright?.b)}</b></span><span>${esc(t('Keycaps'))} <b>${step(S.bright?.k)}</b></span>`;
}

function brightRow() {
  return `<span class="name">${esc(t('Brightness'))}${help('The brightness is set on the device only (not part of these settings). The picture shows the colours at full brightness.')}</span>${row(brightHtml(),
    `<span class="below-note">${esc(t('Change on the device: hold the power button and press k1.'))} <a href="#guide-bright">${esc(t('More'))}</a></span>`)}`;
}

function editorHtml() {
  const b = binding();
  const idle = S.cfg.key_light_idle_s ?? 0;
  const choices = IDLE_CHOICES.includes(idle) ? IDLE_CHOICES : [...IDLE_CHOICES.slice(0, -1), idle, 'never'];
  return `<h1>${esc(t('Key {n}', {n: S.K + 1}))}</h1><div class="sub">${subHtml()}</div>
    <div class="group-title">${esc(t('Actions'))}</div>
    <div class="group">${C.TRIGGERS.map(tr => actionRow(tr, b[tr])).join('')}
      <div class="item ${S.hl === 'hold_ms' || S.hl === 'double_ms' ? 'hl' : ''}"><span class="name">${esc(t('Timing'))}${help('Empty: the default (hold 200 ms, double tap 250 ms).')}</span>${row(`
        <span class="lbl">${esc(t('Hold after'))}</span><input type="number" data-f="hold_ms" data-zero min="0" max="65535" placeholder="200" value="${b.hold_ms || ''}"><span class="lbl">ms</span>
        <span class="lbl">${esc(t('Double tap within'))}</span><input type="number" data-f="double_ms" data-zero min="0" max="65535" placeholder="250" value="${b.double_ms || ''}"><span class="lbl">ms</span>`)}</div>
    </div>
    <div class="group-title">${esc(t('Keycap light'))}</div>
    ${lightGroup(b)}
    <div class="group-title">${esc(t('All profiles'))}</div>
    <div class="group">
      <div class="item ${S.hl === 'idle' ? 'hl' : ''}"><span class="name">${esc(t('Lights off'))}${help('The keycap lights fade out after this long without a key press, to save the battery. Any key brings them back.')}</span>${row(
        `<select data-idle>${choices.map(v => opt(v, idleLabel(v), v === idle)).join('')}</select><span class="note">${esc(t('without a key press'))}</span>`)}</div>
      ${S.link || S.lost ? `<div class="item" data-hlname="bright">${brightRow()}</div>` : ''}
    </div>`;
}

function actionsHtml() {
  const n = changes(), err = encodeError();
  let status;
  if (S.busy === 'write') status = `<span class="progress">${esc(t('Writing… {p}%', {p: Math.round(S.progress * 100)}))}</span>`;
  else if (S.busy === 'reset') status = `<span class="progress">${esc(t('Resetting…'))}</span>`;
  else if (err) status = `<span class="unsaved bad">${esc(err)}</span>`;
  else if (S.offline) status = n ? `<span class="unsaved">${esc(t(n === 1 ? '1 change not saved to a file' : '{n} changes not saved to a file', {n}))}</span>` :
    `<span class="dim">${esc(t('No unsaved changes'))}</span>`;
  else status = n ? `<span class="unsaved">${esc(t(n === 1 ? '1 change not written' : '{n} changes not written', {n}))}</span>` :
    `<span class="dim">${esc(t('No unwritten changes'))}</span>`;
  if (S.offline) {
    return `${status}<div class="spacer"></div>
      <button class="plain" data-cmd="import">${esc(t('Open…'))}</button>
      <button class="plain danger" data-cmd="reset">${esc(t('Start over from default…'))}</button>
      ${'serial' in navigator ? `<button class="plain" data-cmd="connect" title="${esc(t('Connect a keyboard and keep these settings, to write them to it.'))}">${esc(t('Connect…'))}</button>` : ''}
      <button class="primary" data-cmd="export">${esc(t('Save file'))}</button>`;
  }
  const off = !S.link || S.busy ? 'disabled' : '';
  return `${status}<div class="spacer"></div>
    <button class="plain" data-cmd="import" ${S.busy ? 'disabled' : ''}>${esc(t('Import…'))}</button>
    <button class="plain" data-cmd="export">${esc(t('Export'))}</button>
    <button class="plain danger" data-cmd="reset" ${off}>${esc(t('Reset to default…'))}</button>
    <button class="primary" data-cmd="write" ${off || (err || !n ? 'disabled' : '')} title="${esc(t('The settings are sent first and switched over at the end. If the connection breaks, the device keeps its previous settings.'))}">${esc(t('Write to device'))}</button>`;
}
function renderActions() {
  const el = document.querySelector('.actions');
  if (el) el.innerHTML = actionsHtml();
}

function bodyHtml() {
  const swatch = (id, big) => `<span class="c ${id === S.body ? 'on' : ''} ${big ? 'big' : ''}" style="background:${BODY[id][1]}" title="${esc(t(BODY[id][0]))}" data-body="${id}"></span>`;
  if (!S.body && S.link)
    return `<div class="bodyask"><b>${esc(t('Which colour is your {m}?', {m: S.dev.model}))}</b>
      <span class="dim">${esc(t('Saved on the device, for this picture.'))}</span>
      <div>${[1, 2, 3, 4, 5, 6, 7].map(id => swatch(id, true)).join('')}</div></div>`;
  return `<div class="bodycol">${esc(t('Body colour'))} ${[1, 2, 3, 4, 5, 6, 7].map(id => swatch(id, false)).join('')}</div>`;
}

function render() {
  applyTheme();
  const app = document.getElementById('app');
  let main;
  if (S.view === 'guide') {
    main = guideHtml();
  } else if (!S.cfg) {
    main = connectHtml();
  } else {
    const banner = S.lost ? `<div class="banner">${esc(t('The device was disconnected. Connect it again to write; your changes are kept.'))}
      <button class="small" data-cmd="connect">${esc(t('Connect'))}</button></div>` : '';
    main = `<main>${banner}<div class="layout">
      <div class="left">${tabsHtml()}
        <div class="stage">${devicePicture()}
          <div class="hint">${esc(t('Select a key to change it. Hold it to see its light when pressed.'))}</div>
          ${bodyHtml()}</div></div>
      <div class="right">${editorHtml()}</div></div></main>
      <div class="actions">${actionsHtml()}</div>`;
  }
  const toastHtml = S.toast ? `<div class="toast ${S.toast.kind}"><span>${esc(S.toast.text)}</span><button class="plain small" data-cmd="toast-close">✕</button></div>` : '';
  const modal = S.modal === 'reset' && !S.view ? `<div class="modal"><div class="dialog"><h2>${esc(t(S.offline ? 'Start over from default?' : 'Reset to default?'))}</h2>
      <p>${esc(t(S.offline ? 'All profiles in the editor become the built-in settings: keys a, b, c, no lights. The file is not changed until you save it.' :
        'The device forgets all its settings (all profiles) and uses the built-in ones: keys a, b, c, no lights. Changes not written are lost too. Export first to keep a copy.'))}</p>
      <div class="buttons"><button data-cmd="modal-close">${esc(t('Cancel'))}</button><button class="primary dangerbg" data-cmd="reset-yes">${esc(t('Reset'))}</button></div></div></div>` : '';
  app.innerHTML = `<header class="bar">${barHtml()}</header>${main}${toastHtml}${modal}`;
  if (S.view === 'guide') {
    guideFigures();
    document.title = `${t('Using the keyboard')} – freex`;
    return;
  }
  const svg = document.querySelector('.devsvg');
  if (svg) svg.dataset.fresh = '1';
  document.title = S.offline ? `${S.fileName || S.dev.model} – freex` : S.dev ? `${S.dev.model} – freex` : 'freex';
}

// ---- the guide to the power button gestures (#guide, #guide-<card>) ----
// per card: the keys pressed and how (key index), p: what the power button does, lit: the keycaps lit
const GUIDE_FIG = {
  click: {p: 'Short press'},
  hold: {p: 'Hold 3 s'},
  bright: {p: 'Hold down', keys: {0: 'Press k1'}},
  pair: {p: 'Hold down', keys: {0: 'Hold k1 too'}},
  battery: {p: 'Hold down', keys: {1: 'Press k2'}},
  brightmode: {p: 'Switch target', pOff: true, keys: {0: 'Darker', 1: 'Brighter'}, lit: [0, 1]},
};
// the pictures start as the keyboard being edited; the picker changes only them
function guideStart() {
  const model = S.dev ? S.dev.model : 'Free3';    // file editing: S.dev.model is the model shown
  S.guide = {model: model === 'Free2' ? 'Free2' : 'Free3', body: S.body || 2};
}
function guideHtml() {
  const e = s => esc(t(s));
  const time = fill => `<div class="time"><div class="track"><div class="fill" style="width:${fill}%"></div><div class="tick" style="left:75%"><span>${e('3 s')}</span></div></div></div>`;
  const leds = (cls, legend, p = '') => `<div class="leds"><div class="row ${cls}"><i></i><i class="${p}"></i><i></i><i></i></div><span class="legend">${e(legend)}</span></div>`;
  const card = (id, inner, cls = '') => `<div class="gcard ${cls}" data-fig="${id}">${inner}</div>`;
  const fig = '<div class="fig"></div>';
  const swatch = id => `<span class="c ${id === S.guide.body ? 'on' : ''}" style="background:${BODY[id][1]}" title="${e(BODY[id][0])}" data-gbody="${id}"></span>`;
  // the strings with <b> are trusted markup (from this file and i18n/ja.js)
  return `<main class="guide" style="--dev-body:${BODY[S.guide.body][1]}"><h1>${e('Using the keyboard')}</h1>
  <p class="lead">${e('The power button with k1 / k2 switches the profile, turns the keyboard off, sets the brightness, pairs a Bluetooth host and shows the battery level. No key action can be given to the power button.')}</p>
  <div class="picker"><div class="seg">${['Free3', 'Free2'].map(m => `<span class="${m === S.guide.model ? 'on' : ''}" data-gmodel="${m}">${m}</span>`).join('')}</div>
    <div class="bodycol">${e('Body colour')} ${[1, 2, 3, 4, 5, 6, 7].map(swatch).join('')}</div></div>

  <h2>${e('The power button alone')}</h2>
  <div class="cards">
    ${card('click', `<h3>${e('Next profile')}</h3>${fig}${time(12)}
      <div class="result">${e('Profile 1 → 2 → 3 → 4 → 1 …')}</div>${leds('blink', 'The new profile\'s light blinks white 3 times', 'p')}`)}
    ${card('hold', `<h3>${e('Power off')}</h3>${fig}${time(85)}
      <div class="result">${e('Held 3 s or longer, then released: the keyboard turns off')}</div>
      ${leds('lbar', 'A red bar grows (one more every 0.75 s). Release when all four are lit')}
      <div class="warn">${e('Not while on USB (two red blinks). A key or the power button turns it on again.')}</div>`)}
  </div>

  <h2>${e('The power button + a key')}</h2>
  <div class="cards">
    ${card('bright', `<h3>${e('Brightness mode')}</h3>${fig}
      <p>${e('Hold the power button, press k1 and release within 3 s.')}</p>${leds('white', 'All four white while in the mode')}`)}
    ${card('pair', `<h3>${e('Bluetooth pairing')}</h3>${fig}${time(80)}
      <p>${e('Hold the power button and k1 for 3 s. The keyboard forgets the host of the current slot and waits for a new one.')}</p>
      ${leds('lbar blue three', 'Blue bar → blinks blue while waiting → two green blinks when connected')}`)}
    ${card('battery', `<h3>${e('Battery level')}</h3>${fig}
      <p>${e('Hold the power button and press k2. Shown until released.')}</p>${leds('lbar green three', 'One light per 25 %: green from 50 %, amber from 25 %, red below')}`)}
  </div>

  <h2>${e('In the brightness mode')}</h2>
  <div class="cards">
    ${card('brightmode', `${fig}
      <ul><li>${t('<b>k1</b> darker, <b>k2</b> brighter. Hold to keep changing; two blinks at either end.')}</li>
        <li>${t('<b>The power button</b> switches what is adjusted: the mode lights (all four white) ⇄ the key lights (keys white, mode lights off).')}</li>
        <li>${e('Ends after 3 s without a key; the brightness is saved on the keyboard.')}</li></ul>`, 'wide')}
  </div>

  <h2>${e('Resting on USB power')}</h2>
  <div class="note" data-fig="rest">${t('Left unused on USB power, the keyboard rests. <b>Any key</b> shows the battery level, <b>another press</b> while it shows wakes the keyboard. Neither press is typed.')}</div></main>`;
}
// the pictures (after the page is in the document): the marks go over the parts, by their boxes in the svg
function guideFigures() {
  const keys = S.guide.model === 'Free3' ? 3 : 2, [, body, keycap] = BODY[S.guide.body];
  const place = (svg, el, mark) => {
    const vb = svg.viewBox.baseVal, r = el.getBBox();
    mark.style.left = `${(r.x + r.width / 2) / vb.width * 100}%`;
    mark.style.top = `${(r.y + r.height / 2) / vb.height * 100}%`;
    return r.width / vb.width;
  };
  document.querySelectorAll('.gcard[data-fig]').forEach(card => {
    const f = GUIDE_FIG[card.dataset.fig];
    const marks = Object.entries(f.keys || {}).map(([i, how]) => `<div class="mark" data-k="${i}"><b>${esc(t(how))}</b></div>`).join('') +
      `<div class="mark pm"><b>${esc(t('Power button: {how}', {how: t(f.p)}))}</b></div>`;
    const fig = card.querySelector('.fig');
    fig.classList.toggle('k2', keys === 2);
    fig.innerHTML = `<div class="devwrap ${f.pOff ? 'pwroff' : ''}">${deviceSvg({keys, body, keycap, slide: keys === 3})}${marks}</div>`;
    const svg = fig.querySelector('.devsvg');
    fig.querySelectorAll('.mark[data-k]').forEach(m => {
      m.style.width = `${place(svg, svg.querySelector(`.hit[data-key="${m.dataset.k}"] rect`), m) * 100 + 2}%`;
    });
    const pm = fig.querySelector('.mark.pm');
    pm.style.width = `${place(svg, svg.querySelector('.pwrbtn rect'), pm) * 100 + 4}%`;
    if (f.lit) setDeviceLights(svg, [0, 1, 2].slice(0, keys).map(i => f.lit.includes(i) ? [255, 255, 255] : null));
  });
}
// the view follows the hash, so the browser's back button returns to the settings
let guideFromApp = false, started = false, settingsScroll = 0;
function onHash() {
  const m = /^#guide(?:-(\w+))?$/.exec(location.hash);
  const was = S.view;
  S.view = m ? 'guide' : null;
  if (S.view && !was) {
    guideFromApp = started;
    settingsScroll = scrollY;
    guideStart();
    S.rec = null;
    S.modal = null;
  }
  render();
  if (S.view) {
    const card = m[1] && document.querySelector(`main.guide [data-fig="${m[1]}"]`);
    if (card) card.scrollIntoView({block: 'start'});
    else if (!was) scrollTo(0, 0);
  } else if (was) {
    scrollTo(0, settingsScroll);
  }
}
function guideBack() {
  if (guideFromApp) return history.back();
  history.pushState(null, '', location.pathname + location.search);
  onHash();
}

// ---- events ----
function edited() {
  activity();
  render();
}

function onClick(e) {
  if (S.rec && !e.target.closest('[data-cmd=rec]')) S.rec = null;
  // (not [data-theme]: <html> has it, so every click would match)
  const el = e.target.closest('[data-cmd],[data-profile],[data-body],[data-settheme],[data-lang],[data-model],[data-gmodel],[data-gbody]');
  if (!el) {
    if (S.rec === null && document.querySelector('.keycap.rec')) render();
    return;
  }
  const d = el.dataset;
  if (d.settheme) {
    S.theme = d.settheme;
    localStorage.setItem(THEME_KEY, S.theme);
    return render();
  }
  if (d.lang) {
    S.lang = d.lang;
    localStorage.setItem(LANG_KEY, S.lang);
    return render();
  }
  if (d.gmodel || d.gbody) {
    if (d.gmodel) S.guide.model = d.gmodel;
    if (d.gbody) S.guide.body = +d.gbody;
    return render();
  }
  if (d.profile) {
    S.P = +d.profile;
    S.hl = null;
    return edited();
  }
  if (d.body) return setBody(+d.body);
  if (d.model) return setOfflineModel(d.model);
  const b = S.cfg ? binding() : null;
  switch (d.cmd) {
    case 'guide-back': return guideBack();
    case 'connect': return connect();
    case 'disconnect': return disconnect();
    case 'write': return write();
    case 'export': return exportJson();
    case 'import': return document.getElementById('file').click();
    case 'reset': S.modal = 'reset'; return render();
    case 'reset-yes':
      if (!S.offline) return resetDevice();
      S.modal = null;
      S.cfg = norm(C.defaultConfig());
      S.custom.clear();
      return edited();
    case 'new-file': return openOffline(C.defaultConfig(), null);
    case 'close-file': return closeFile();
    case 'modal-close': S.modal = null; return render();
    case 'toast-close': S.toast = null; return render();
    case 'use-profile': return useProfile(S.P);
    case 'rec': S.rec = S.rec === d.p ? null : d.p; held.clear(); seen.clear(); return render();
    case 'mod': {
      const a = getPath(b, d.p), mods = new Set(a.mods || []);
      mods.has(d.mod) ? mods.delete(d.mod) : mods.add(d.mod);
      const list = C.MODS.filter(m => mods.has(m));
      if (list.length) a.mods = list; else delete a.mods;
      return edited();
    }
    case 'bit': {
      const v = getPath(b, d.p) ^ (1 << +d.bit);
      setPath(b, d.p, v);
      return edited();
    }
    case 'step-add': {
      const steps = getPath(b, d.p).steps;
      steps.push(clone(steps.length ? steps[steps.length - 1] : {op: 'tap', action: {type: 'key', usage: 'a'}}));
      return edited();
    }
    case 'step-del': case 'step-up': {
      const m = /^(.*)\.steps\.(\d+)$/.exec(d.p), steps = getPath(b, m[1]).steps, i = +m[2];
      if (d.cmd === 'step-del') {
        steps.splice(i, 1);
        if (!steps.length) setPath(b, m[1], undefined);
      } else {
        [steps[i - 1], steps[i]] = [steps[i], steps[i - 1]];
      }
      return edited();
    }
    case 'lightmode': return setLightMode(d.mode);
    case 'colour': return d.c ? pickColour(d.row, d.c, false) : setColour(d.row, null);
  }
}

function setLightMode(mode) {
  const b = binding(), l = b.light || {}, id = `${S.P}.${S.K}`;
  const c = l.press || l.idle || 'white';
  S.custom.delete(id);
  if (mode === 'off') delete b.light;
  else if (mode === 'steady') b.light = {idle: c, press: c, ...(l.fade_ms ? {fade_ms: l.fade_ms} : {})};
  else if (mode === 'flash') b.light = {press: c, fade_ms: l.fade_ms ?? 300};
  else {
    S.custom.add(id);
    if (!l.idle && !l.press) b.light = {press: 'white', fade_ms: 300};
  }
  edited();
}

// which: 'idle' / 'press'; base: the colour at full scale ("rrggbb"), null = off; p: brightness (default: the
// row's current one, else 100 %). Steady (one colour) sets both rows.
function setColour(which, base, soft = false, p = null) {
  const b = binding(), l = b.light = b.light || {};
  const kind = lightKind(S.P, S.K);
  const rows = kind === 'steady' ? ['idle', 'press'] : [which];
  if (p === null) p = colourOf(which, l[which])?.p ?? 100;
  const full = base ? C.rgb(base) || [255, 255, 255] : null, c = full ? L.joinColour(full, p) : null;
  for (const r of rows) {
    if (c) {
      l[r] = C.hex2(c);
      picked.set(`${S.P}.${S.K}.${r}`, {base: full, p});
    } else {
      delete l[r];
    }
  }
  if (!Object.keys(l).length) delete b.light;
  if (kind === 'steady' && !c) S.custom.delete(`${S.P}.${S.K}`);
  if (soft) {
    activity();
    renderActions();
  } else {
    edited();
  }
}

// a colour picked (swatch or colour picker); setColour remembers it with the brightness (picked)
function pickColour(which, hex, soft) {
  setColour(which, hex, soft);
}

// the brightness of a row: its slider (soft while dragging: no re-render) or its number field
function setBright(which, p, soft) {
  const l = binding().light || {}, split = colourOf(which, l[which]);
  if (!split) return;
  if (soft) {
    // the number fields (and the other row's slider in steady mode) follow the slider being dragged
    const rows = lightKind(S.P, S.K) === 'steady' ? ['idle', 'press'] : [which];
    for (const r of rows) {
      const num = document.querySelector(`[data-brightnum=${r}]`), range = document.querySelector(`[data-bright=${r}]`);
      if (num) num.value = p;
      if (range && r !== which) range.value = p;
    }
  }
  setColour(which, C.hex2(split.base), soft, p);
}

function clamp(v, min, max) {
  return Math.min(max, Math.max(min, Math.round(v)));
}

function onChange(e) {
  const el = e.target, d = el.dataset;
  if (el.id === 'file') {
    if (el.files[0]) importJson(el.files[0]);
    el.value = '';
    return;
  }
  if (!S.cfg) return;
  const b = binding();
  if (d.type !== undefined) {
    const inStep = /steps\.\d+\.action$/.test(d.type);
    const a = defaultAction(el.value);
    setPath(b, d.type, a);
    if (el.value === 'key') S.rec = d.type;
    if (inStep && a.type === 'touch') a.mode = 'hold';
    return edited();
  }
  if (d.f !== undefined) {
    let v = el.value;
    if (d.kind !== 'str') {
      // <select> has no min / max (undefined): read the attributes, missing = unbounded
      const bound = (a, dflt) => { const x = el.getAttribute(a); return x === null || x === '' || isNaN(+x) ? dflt : +x; };
      const min = bound('min', -Infinity), max = bound('max', Infinity);
      v = v === '' || isNaN(+v) ? (d.zero !== undefined ? 0 : (min > 0 ? min : 0)) : clamp(+v, min, max);
    }
    if (d.f.endsWith('.repeat') && v === 1) v = undefined;   // 1 pass = 0 (fxconfig leaves repeat out)
    if ((d.f === 'hold_ms' || d.f === 'double_ms') && !v) v = undefined;
    if (d.f === 'light.fade_ms') {
      b.light = b.light || {};
      if (v) b.light.fade_ms = v; else delete b.light.fade_ms;
      if (!Object.keys(b.light).length) delete b.light;
      return edited();
    }
    setPath(b, d.f, v);
    if (d.f.endsWith('.op')) {
      const a = getPath(b, d.f.slice(0, -3));
      if (v === 'next') delete a.index; else a.index = a.index ?? 0;
    }
    return edited();
  }
  if (d.consumer !== undefined) {
    const a = getPath(b, d.consumer);
    a.usage = el.value === 'other' ? (typeof a.usage === 'number' ? a.usage : C.CONSUMER[a.usage] ?? 0) : el.value;
    if (el.value === 'other' && C.CONSUMER_NAMES.has(a.usage)) a.usage = 0;
    return edited();
  }
  if (d.hex !== undefined) {
    const n = parseInt(el.value, 16);
    const v = clamp(isNaN(n) ? 0 : n, 0, 0xfff);
    setPath(b, d.hex, C.CONSUMER_NAMES.get(v) ?? v);
    return edited();
  }
  if (d.usage !== undefined) {
    if (el.value === '') return;
    getPath(b, d.usage).usage = usageVal(+el.value);
    S.rec = null;
    return edited();
  }
  if (d.stepop !== undefined) {
    const s = getPath(b, d.stepop);
    if (el.value === 'delay') setPath(b, d.stepop, {op: 'delay', ms: 100});
    else if (s.op === 'delay') setPath(b, d.stepop, {op: el.value, action: {type: 'key', usage: 'a'}});
    else s.op = el.value;
    return edited();
  }
  if (d.idle !== undefined) {
    const v = el.value === 'never' ? 'never' : +el.value;
    if (v) S.cfg.key_light_idle_s = v; else delete S.cfg.key_light_idle_s;
    return edited();
  }
  if (d.colour !== undefined) return pickColour(d.colour, el.value.slice(1).toLowerCase(), false);
  if (d.bright !== undefined) return setBright(d.bright, +el.value, false);
  if (d.brightnum !== undefined) {
    const v = el.value === '' || isNaN(+el.value) ? null : clamp(+el.value, 1, 100);
    if (v === null) return render();     // nothing usable typed: show the value again
    return setBright(d.brightnum, v, false);
  }
  if (d.fade !== undefined) return edited();
}

// live updates while dragging (no re-render: it would end the drag)
function onInput(e) {
  const el = e.target, d = el.dataset;
  if (!S.cfg) return;
  const b = binding();
  if (d.fade !== undefined) {
    const v = +el.value;
    b.light = b.light || {};
    if (v) b.light.fade_ms = v; else delete b.light.fade_ms;
    if (!Object.keys(b.light).length) delete b.light;
    const n = document.querySelector('[data-fadenum]');
    if (n) n.value = v;
    activity();
    renderActions();
  } else if (d.colour !== undefined) {
    pickColour(d.colour, el.value.slice(1).toLowerCase(), true);
  } else if (d.bright !== undefined) {
    setBright(d.bright, +el.value, true);
  }
}

// key recording: a key with the modifiers held, or modifiers alone (pressed and released)
const held = new Set(), seen = new Set();
function onKeyDown(e) {
  if (!S.rec || !S.cfg) return;
  e.preventDefault();
  e.stopPropagation();
  const mod = CODE_MOD[e.code];
  if (mod) {
    held.add(mod);
    seen.add(mod);
    return;
  }
  const u = CODE_USAGE[e.code];
  if (u === undefined) return;
  const a = getPath(binding(), S.rec);
  a.usage = usageVal(u);
  const mods = C.MODS.filter(m => held.has(m));
  if (mods.length) a.mods = mods; else delete a.mods;
  S.rec = null;
  seen.clear();
  edited();
}
function onKeyUp(e) {
  if (!S.rec || !S.cfg) return;
  e.preventDefault();
  const mod = CODE_MOD[e.code];
  if (!mod) return;
  held.delete(mod);
  if (held.size === 0 && seen.size) {
    const a = getPath(binding(), S.rec);
    a.usage = 0;
    a.mods = C.MODS.filter(m => seen.has(m));
    S.rec = null;
    seen.clear();
    edited();
  }
}

// the picture: pressing a key selects it and lights it as the device does
let pressedKey = -1;
function onPointerDown(e) {
  const hit = e.target.closest('.devsvg .hit');
  if (!hit || !S.cfg || S.view) return;
  const k = +hit.dataset.key;
  pressedKey = k;
  L.key(LS, k, true, nowMs());
  if (k !== S.K) {
    S.K = k;
    S.hl = null;
    S.rec = null;
    render();
  }
}
function onPointerUp() {
  if (pressedKey < 0) return;
  L.key(LS, pressedKey, false, nowMs());
  pressedKey = -1;
}

function start() {
  document.addEventListener('click', onClick);
  document.addEventListener('change', onChange);
  document.addEventListener('input', onInput);
  document.addEventListener('keydown', onKeyDown, true);
  document.addEventListener('keyup', onKeyUp, true);
  document.addEventListener('pointerdown', onPointerDown);
  document.addEventListener('pointerup', onPointerUp);
  document.addEventListener('pointercancel', onPointerUp);
  matchMedia('(prefers-color-scheme: dark)').addEventListener('change', render);
  addEventListener('beforeunload', e => { if (changes()) e.preventDefault(); });
  addEventListener('hashchange', onHash);
  onHash();
  started = true;
  requestAnimationFrame(lightFrame);
  if (!('serial' in navigator)) return;
  navigator.serial.addEventListener('disconnect', e => { if (e.target === S.port) lostDevice(); });
  // a port allowed before: connect at once if it is the only one
  const auto = async () => {
    if (S.link || S.connecting) return;
    const ports = (await navigator.serial.getPorts()).filter(p => {
      const i = p.getInfo();
      return i.usbVendorId === P.VID && i.usbProductId === P.PID;
    });
    if (ports.length === 1) connect(ports[0]);
  };
  navigator.serial.addEventListener('connect', auto);
  auto();
  setInterval(poll, 3000);
}
start();
