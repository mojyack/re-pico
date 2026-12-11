// Config blob <-> JSON, the same as tools/fxconfig.py (the reference; tests/check_webui.js checks that both
// give the same bytes and the same JSON). Classic script for the browser (globals) and CommonJS for node.
'use strict';

const FxConfig = (() => {
  const MAGIC = 0x46435846, VERSION = 2, PROFILES = 4, KEYS = 3;
  const HEADER = 16, ACTION = 12, BINDING = 4 * 12 + 4, STEP = 16, GLOBALS = 16, LIGHT = 8;
  const LIGHT_FADE_MAX_MS = 10000, IDLE_NEVER = 0xffff, MAX_SIZE = 4096 - 16;
  const COLOURS = {off: [0, 0, 0], white: [255, 255, 255], red: [255, 0, 0], green: [0, 255, 0], blue: [0, 0, 255],
                   yellow: [255, 255, 0], amber: [255, 153, 0], cyan: [0, 255, 255], magenta: [255, 0, 255],
                   purple: [128, 0, 255]};
  const TRIGGERS = ['press', 'tap', 'double', 'hold'];
  const TYPES = ['none', 'key', 'consumer', 'mouse_button', 'mouse_move', 'profile', 'absolute', 'touch', 'swipe', 'macro'];
  const PROFILE_OPS = ['next', 'set', 'momentary'];
  const TOUCH_MODES = ['hold', 'tap'];
  const MACRO_MODES = ['once', 'while_held', 'toggle'];
  const STEP_OPS = ['down', 'up', 'tap', 'delay'];
  const ERRORS = ['none', 'header', 'length', 'crc', 'action type', 'parameter', 'reserved byte', 'macro steps',
                  'step op / delay'];
  const MODS = ['lctrl', 'lshift', 'lalt', 'lgui', 'rctrl', 'rshift', 'ralt', 'rgui'];
  const USAGES = {};
  for (let i = 0; i < 26; i++) USAGES[String.fromCharCode(97 + i)] = 0x04 + i;
  for (let i = 0; i < 10; i++) USAGES[String((i + 1) % 10)] = 0x1e + i;
  for (let i = 0; i < 12; i++) USAGES['f' + (i + 1)] = 0x3a + i;
  for (let i = 0; i < 12; i++) USAGES['f' + (i + 13)] = 0x68 + i;
  Object.assign(USAGES, {
    enter: 0x28, esc: 0x29, backspace: 0x2a, tab: 0x2b, space: 0x2c, minus: 0x2d, equal: 0x2e,
    lbracket: 0x2f, rbracket: 0x30, backslash: 0x31, semicolon: 0x33, quote: 0x34, grave: 0x35,
    comma: 0x36, dot: 0x37, slash: 0x38, capslock: 0x39, printscreen: 0x46, scrolllock: 0x47,
    pause: 0x48, insert: 0x49, home: 0x4a, pageup: 0x4b, delete: 0x4c, end: 0x4d, pagedown: 0x4e,
    right: 0x4f, left: 0x50, down: 0x51, up: 0x52, numlock: 0x53, menu: 0x65,
  });
  MODS.forEach((m, i) => { USAGES[m] = 0xe0 + i; });
  const CONSUMER = {play_pause: 0xcd, next_track: 0xb5, prev_track: 0xb6, stop: 0xb7, mute: 0xe2,
                    volume_up: 0xe9, volume_down: 0xea, brightness_up: 0x6f, brightness_down: 0x70,
                    ac_back: 0x224, ac_forward: 0x225, ac_home: 0x223, ac_search: 0x221};
  const invert = o => { const r = new Map(); for (const [k, v] of Object.entries(o)) r.set(typeof v === 'number' ? v : v.join(), k); return r; };
  const USAGE_NAMES = invert(USAGES), CONSUMER_NAMES = invert(CONSUMER);
  const COLOUR_NAMES = new Map([...invert(COLOURS)].filter(([, k]) => k !== 'off'));
  const own = (o, k) => Object.prototype.hasOwnProperty.call(o, k);
  const isObj = v => v !== null && typeof v === 'object' && !Array.isArray(v);
  const isInt = v => typeof v === 'number' && Number.isInteger(v);
  const repr = v => JSON.stringify(v);

  class ConfigError extends Error {}

  // ---- CRC ----
  const CRC_TABLE = (() => {
    const t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
      let c = n;
      for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
      t[n] = c >>> 0;
    }
    return t;
  })();
  function crc32(bytes, crc = 0) {
    let c = ~crc >>> 0;
    for (const b of bytes) c = CRC_TABLE[(c ^ b) & 0xff] ^ (c >>> 8);
    return ~c >>> 0;
  }
  // zlib's CRC-32 over everything but the CRC field
  const blobCrc = blob => crc32(blob.subarray(12), crc32(blob.subarray(0, 8)));

  // ---- little endian packing with Python struct's range checks ----
  const RANGES = {B: [0, 255, 1], b: [-128, 127, 1], H: [0, 65535, 2], I: [0, 0xffffffff, 4]};
  function pack(fmt, ...vals) {
    const out = [];
    [...fmt].forEach((f, i) => {
      const v = vals[i], [lo, hi, n] = RANGES[f];
      if (typeof v === 'boolean') { out.push(+v); for (let j = 1; j < n; j++) out.push(0); return; }
      if (!isInt(v)) throw new ConfigError(`value out of range: required argument is not an integer (${repr(v)})`);
      if (v < lo || v > hi) throw new ConfigError(`value out of range: ${v} not in ${lo}..${hi}`);
      const u = v < 0 ? v + 256 : v;
      for (let j = 0; j < n; j++) out.push(Math.floor(u / 2 ** (8 * j)) & 0xff);
    });
    return out;
  }
  function unpack(fmt, bytes, off = 0) {
    return [...fmt].map(f => {
      const n = RANGES[f][2];
      let v = 0;
      for (let j = 0; j < n; j++) v += bytes[off + j] * 2 ** (8 * j);
      off += n;
      return f === 'b' && v > 127 ? v - 256 : v;
    });
  }

  // Python's int(s, 0)
  function pyInt(s) {
    const t = s.trim().replace(/_/g, '');
    const m = /^([+-]?)(0[xX][0-9a-fA-F]+|0[oO][0-7]+|0[bB][01]+|[1-9][0-9]*|0+)$/.exec(t);
    if (!m) return null;
    const body = m[2], sign = m[1] === '-' ? -1 : 1;
    const v = /^0[xob]/i.test(body) ? parseInt(body.slice(2), {x: 16, o: 8, b: 2}[body[1].toLowerCase()]) : parseInt(body, 10);
    return sign * v;
  }

  function name(table, v, what) {
    if (typeof v === 'string') {
      if (own(table, v)) return table[v];
      const n = pyInt(v);
      if (n === null) throw new ConfigError(`unknown ${what} ${repr(v)}`);
      return n;
    }
    if (typeof v === 'boolean') return +v;
    if (!isInt(v)) throw new ConfigError(`${what}: ${repr(v)} is not a number`);
    return v;
  }

  function enumValue(values, v, what) {
    if (isInt(v)) return v;
    if (!values.includes(v)) throw new ConfigError(`${what}: one of ${values.join(', ')}, not ${repr(v)}`);
    return values.indexOf(v);
  }

  function mods(v) {
    if (isInt(v)) return v;
    if (typeof v === 'string') v = [v];
    if (!Array.isArray(v)) throw new ConfigError(`modifiers: a list, not ${repr(v)}`);
    let bits = 0;
    for (const m of v) {
      if (!MODS.includes(m)) throw new ConfigError(`unknown modifier ${repr(m)} (${MODS.join(', ')})`);
      bits |= 1 << MODS.indexOf(m);
    }
    return bits;
  }

  function colour(v, path) {
    const bad = () => new ConfigError(`${path}: colour "rrggbb", [r, g, b] or one of ${Object.keys(COLOURS).join(', ')}, not ${repr(v)}`);
    if (v === undefined || v === null) return [0, 0, 0];
    if (typeof v === 'string') {
      if (own(COLOURS, v)) return COLOURS[v].slice();
      const h = v.startsWith('#') ? v.slice(1) : v;
      if (/^[0-9a-fA-F]{6}$/.test(h)) return [0, 2, 4].map(i => parseInt(h.slice(i, i + 2), 16));
      throw bad();
    }
    if (Array.isArray(v) && v.length === 3 && v.every(c => isInt(c) && c >= 0 && c <= 255)) return v.slice();
    throw bad();
  }

  const hex2 = c => c.map(x => x.toString(16).padStart(2, '0')).join('');
  const colourOut = c => COLOUR_NAMES.get(c.join()) || hex2(c);

  function light(v, path) {
    if (v === undefined || v === null) return new Array(LIGHT).fill(0);
    if (!isObj(v)) throw new ConfigError(`${path}: an object {"idle", "press", "fade_ms"}`);
    for (const f of Object.keys(v))
      if (!['idle', 'press', 'fade_ms'].includes(f)) throw new ConfigError(`${path}: unknown field ${repr(f)}`);
    const fade = own(v, 'fade_ms') ? v.fade_ms : 0;
    if (!isInt(fade) || fade < 0 || fade > LIGHT_FADE_MAX_MS) throw new ConfigError(`${path}.fade_ms: 0..${LIGHT_FADE_MAX_MS}`);
    return [...colour(v.idle, path + '.idle'), ...colour(v.press, path + '.press'), ...pack('H', fade)];
  }

  function idleS(v) {
    if (v === 'never') return IDLE_NEVER;
    if (!isInt(v) || v < 0 || v >= IDLE_NEVER)
      throw new ConfigError(`key_light_idle_s: 0 (default) .. ${IDLE_NEVER - 1} or "never", not ${repr(v)}`);
    return v;
  }

  // ---- encode ----
  class Encoder {
    constructor() {
      this.steps = [];      // [record bytes, path]
      this.lists = new Map(); // step list bytes -> first index
      this.spans = [];      // [start, end, path]
    }

    action(a, path, inStep = false) {
      if (a === undefined || a === null) return new Array(ACTION).fill(0);
      if (!isObj(a) || !own(a, 'type')) throw new ConfigError(`${path}: an action needs a "type"`);
      const t = a.type;
      if (!TYPES.includes(t)) throw new ConfigError(`${path}: unknown type ${repr(t)}`);
      const g = (k, d = 0) => own(a, k) ? a[k] : d;
      let p;
      if (t === 'none') p = [];
      else if (t === 'key') p = pack('BB', name(USAGES, g('usage'), 'key'), mods(g('mods')));
      else if (t === 'consumer') p = pack('H', name(CONSUMER, g('usage'), 'consumer usage'));
      else if (t === 'mouse_button') p = pack('B', g('buttons', 1));
      else if (t === 'mouse_move') p = pack('bbbbB', g('dx'), g('dy'), g('wheel'), g('pan'), g('interval_ms'));
      else if (t === 'profile') p = pack('BB', enumValue(PROFILE_OPS, g('op', 'next'), `${path}.op`), g('index'));
      else if (t === 'absolute') p = pack('HHB', g('x'), g('y'), g('buttons'));
      else if (t === 'touch') p = pack('HHB', g('x'), g('y'), enumValue(TOUCH_MODES, g('mode', 'hold'), `${path}.mode`));
      else if (t === 'swipe') p = pack('HHHHHB', g('x0'), g('y0'), g('x1'), g('y1'), g('duration_ms'), g('steps'));
      else {
        if (inStep) throw new ConfigError(`${path}: no macro inside a macro`);
        const [first, count] = this.macroSteps(g('steps', []), path);
        p = pack('HHBB', first, count, enumValue(MACRO_MODES, g('mode', 'once'), `${path}.mode`), g('repeat'));
      }
      return [TYPES.indexOf(t), ...p, ...new Array(ACTION - 1 - p.length).fill(0)];
    }

    macroSteps(steps, path) {
      if (!Array.isArray(steps)) throw new ConfigError(`${path}.steps: a list`);
      const recs = steps.map((s, i) => {
        const sp = `${path}.steps[${i}]`;
        if (!isObj(s)) throw new ConfigError(`${sp}: an object`);
        const op = enumValue(STEP_OPS, s.op, `${sp}.op`);
        if (STEP_OPS[op] === 'delay')
          return [[...pack('BBH', op, 0, own(s, 'ms') ? s.ms : 0), ...new Array(ACTION).fill(0)], sp];
        return [[...pack('BBH', op, 0, 0), ...this.action(s.action, sp + '.action', true)], sp];
      });
      if (!recs.length) throw new ConfigError(`${path}: a macro needs steps`);
      const key = recs.map(([r]) => r.join()).join(';');
      if (!this.lists.has(key)) {
        this.lists.set(key, this.steps.length);
        this.steps.push(...recs);
      }
      return [this.lists.get(key), recs.length];
    }

    encode(cfg) {
      if (!isObj(cfg)) throw new ConfigError('a JSON object');
      const version = own(cfg, 'version') ? cfg.version : VERSION;
      if (version !== 1 && version !== VERSION)
        throw new ConfigError(`version ${repr(cfg.version)}: only 1 and ${VERSION} are known`);
      for (const f of Object.keys(cfg))
        if (!['version', 'key_light_idle_s', 'profiles'].includes(f)) throw new ConfigError(`unknown field ${repr(f)}`);
      const profiles = own(cfg, 'profiles') ? cfg.profiles : [];
      if (!Array.isArray(profiles)) throw new ConfigError('profiles: a list');
      if (profiles.length > PROFILES) throw new ConfigError(`${profiles.length} profiles, at most ${PROFILES}`);
      const body = [...pack('H', idleS(own(cfg, 'key_light_idle_s') ? cfg.key_light_idle_s : 0)), ...new Array(GLOBALS - 2).fill(0)];
      this.spans.push([HEADER, HEADER + GLOBALS, 'key_light_idle_s']);
      const lights = [];
      for (let p = 0; p < PROFILES; p++) {
        const prof = p < profiles.length ? profiles[p] : {};
        if (!isObj(prof)) throw new ConfigError(`profiles[${p}]: an object`);
        const keys = own(prof, 'keys') ? prof.keys : [];
        if (!Array.isArray(keys)) throw new ConfigError(`profiles[${p}].keys: a list`);
        if (keys.length > KEYS) throw new ConfigError(`profiles[${p}]: ${keys.length} keys, at most ${KEYS}`);
        for (let k = 0; k < KEYS; k++) {
          const b = (k < keys.length ? keys[k] : null) || {};
          if (!isObj(b)) throw new ConfigError(`profiles[${p}].keys[${k}]: an object`);
          for (const t of Object.keys(b))
            if (![...TRIGGERS, 'hold_ms', 'double_ms', 'light'].includes(t))
              throw new ConfigError(`profiles[${p}].keys[${k}]: unknown field ${repr(t)}`);
          for (const t of TRIGGERS) {
            const path = `profiles[${p}].keys[${k}].${t}`, start = HEADER + body.length;
            body.push(...this.action(b[t], path));
            this.spans.push([start, start + ACTION, path]);
          }
          body.push(...pack('HH', own(b, 'hold_ms') ? b.hold_ms : 0, own(b, 'double_ms') ? b.double_ms : 0));
          lights.push(...light(b.light, `profiles[${p}].keys[${k}].light`));
        }
      }
      for (let i = 0; i < PROFILES * KEYS; i++) {
        const start = HEADER + body.length + i * LIGHT;
        this.spans.push([start, start + LIGHT, `profiles[${Math.floor(i / KEYS)}].keys[${i % KEYS}].light`]);
      }
      body.push(...lights);
      for (const [rec, path] of this.steps) {
        const start = HEADER + body.length;
        body.push(...rec);
        this.spans.push([start, start + STEP, path]);
      }
      const size = HEADER + body.length;
      if (size > MAX_SIZE) throw new ConfigError(`${size} bytes, at most ${MAX_SIZE} (${this.steps.length} macro steps)`);
      const blob = new Uint8Array([...pack('IHHIBBH', MAGIC, VERSION, size, 0, PROFILES, KEYS, this.steps.length), ...body]);
      blob.set(pack('I', blobCrc(blob)), 8);
      return blob;
    }

    // the record at a firmware error offset: {path, byte} (path null: header / outside)
    locate(offset) {
      for (const [start, end, path] of this.spans)
        if (start <= offset && offset < end) return {path, byte: offset - start};
      return {path: null, byte: offset};
    }

    where(offset) {
      for (const [start, end, path] of this.spans)
        if (start <= offset && offset < end) return `${path} (byte ${offset - start} of the record)`;
      return offset < HEADER ? 'header' : `offset ${offset}`;
    }
  }

  // JSON object -> {blob, encoder}; encoder.where(offset) explains a firmware error offset
  function encode(cfg) {
    const e = new Encoder();
    return {blob: e.encode(cfg), encoder: e};
  }

  // ---- decode ----
  function decodeAction(r, stepsBlob) {
    const t = r[0];
    if (t >= TYPES.length) throw new ConfigError(`unknown action type ${t}`);
    const nm = TYPES[t], p = r.subarray(1);
    if (nm === 'none') return null;
    const a = {type: nm};
    const zip = (keys, vals) => keys.forEach((k, i) => { a[k] = vals[i]; });
    if (nm === 'key') {
      a.usage = USAGE_NAMES.has(p[0]) ? USAGE_NAMES.get(p[0]) : p[0];
      if (p[1]) a.mods = MODS.filter((m, i) => p[1] & (1 << i));
    } else if (nm === 'consumer') {
      const [u] = unpack('H', p);
      a.usage = CONSUMER_NAMES.has(u) ? CONSUMER_NAMES.get(u) : u;
    } else if (nm === 'mouse_button') {
      a.buttons = p[0];
    } else if (nm === 'mouse_move') {
      zip(['dx', 'dy', 'wheel', 'pan', 'interval_ms'], unpack('bbbbB', p));
    } else if (nm === 'profile') {
      a.op = p[0] < PROFILE_OPS.length ? PROFILE_OPS[p[0]] : p[0];
      if (a.op !== 'next') a.index = p[1];
    } else if (nm === 'absolute') {
      zip(['x', 'y', 'buttons'], unpack('HHB', p));
    } else if (nm === 'touch') {
      const [x, y, m] = unpack('HHB', p);
      Object.assign(a, {x, y, mode: m < TOUCH_MODES.length ? TOUCH_MODES[m] : m});
    } else if (nm === 'swipe') {
      zip(['x0', 'y0', 'x1', 'y1', 'duration_ms', 'steps'], unpack('HHHHHB', p));
    } else {
      const [first, count, mode, repeat] = unpack('HHBB', p);
      a.mode = mode < MACRO_MODES.length ? MACRO_MODES[mode] : mode;
      if (repeat) a.repeat = repeat;
      a.steps = [];
      for (let i = 0; i < count; i++) {
        const s = stepsBlob.subarray((first + i) * STEP, (first + i + 1) * STEP);
        if (s.length < STEP) throw new ConfigError('macro steps outside the pool');
        a.steps.push(decodeStep(s));
      }
    }
    return a;
  }

  function decodeStep(r) {
    const [op, , delay] = unpack('BBH', r);
    if (op >= STEP_OPS.length) throw new ConfigError(`unknown step op ${op}`);
    if (STEP_OPS[op] === 'delay') return {op: 'delay', ms: delay};
    return {op: STEP_OPS[op], action: decodeAction(r.subarray(4))};
  }

  // blob (version 1 or 2) -> JSON object
  function decode(blob) {
    blob = blob instanceof Uint8Array ? blob : new Uint8Array(blob);
    if (blob.length < HEADER) throw new ConfigError('too short');
    const [magic, version, size, crc, profiles, keys, nsteps] = unpack('IHHIBBH', blob);
    if (magic !== MAGIC || (version !== 1 && version !== VERSION) || profiles !== PROFILES || keys !== KEYS)
      throw new ConfigError(`not a version 1 / ${VERSION} config blob`);
    const v2 = version >= 2;
    const bindings = HEADER + (v2 ? GLOBALS : 0);
    const lights = bindings + PROFILES * KEYS * BINDING;
    const steps = lights + (v2 ? PROFILES * KEYS * LIGHT : 0);
    if (size !== blob.length || size !== steps + nsteps * STEP) throw new ConfigError('length mismatch');
    if (crc !== blobCrc(blob)) throw new ConfigError('CRC mismatch');
    const stepsBlob = blob.subarray(steps);
    const out = {version: VERSION};
    if (v2) {
      const [idle] = unpack('H', blob, HEADER);
      if (idle) out.key_light_idle_s = idle === IDLE_NEVER ? 'never' : idle;
    }
    out.profiles = [];
    let off = bindings;
    for (let p = 0; p < PROFILES; p++) {
      const keysOut = [];
      for (let k = 0; k < KEYS; k++) {
        const b = {};
        for (const t of TRIGGERS) {
          const a = decodeAction(blob.subarray(off, off + ACTION), stepsBlob);
          if (a !== null) b[t] = a;
          off += ACTION;
        }
        const [hold, dbl] = unpack('HH', blob, off);
        off += 4;
        if (hold) b.hold_ms = hold;
        if (dbl) b.double_ms = dbl;
        if (v2) {
          const r = blob.subarray(lights + (p * KEYS + k) * LIGHT, lights + (p * KEYS + k + 1) * LIGHT);
          const l = {};
          if (r[0] | r[1] | r[2]) l.idle = colourOut([...r.subarray(0, 3)]);
          if (r[3] | r[4] | r[5]) l.press = colourOut([...r.subarray(3, 6)]);
          const [fade] = unpack('H', r, 6);
          if (fade) l.fade_ms = fade;
          if (Object.keys(l).length) b.light = l;
        }
        keysOut.push(b);
      }
      out.profiles.push({keys: keysOut});
    }
    return out;
  }

  // the firmware's built-in config (src/freex/blob.cpp blob_default_keymap)
  function defaultConfig() {
    return {version: VERSION, profiles: Array.from({length: PROFILES}, () =>
      ({keys: ['a', 'b', 'c'].map(u => ({press: {type: 'key', usage: u}}))}))};
  }

  // the JSON text fxctl.py writes (json.dumps(indent=1)); integers and strings only, so JSON.stringify matches
  const toText = cfg => JSON.stringify(cfg, null, 1) + '\n';

  // a colour in any JSON form -> [r, g, b] (null: off / missing)
  function rgb(v) {
    try {
      const c = colour(v, 'colour');
      return c[0] | c[1] | c[2] ? c : null;
    } catch {
      return null;
    }
  }

  return {MAGIC, VERSION, PROFILES, KEYS, HEADER, ACTION, BINDING, STEP, GLOBALS, LIGHT, LIGHT_FADE_MAX_MS,
          IDLE_NEVER, MAX_SIZE, COLOURS, TRIGGERS, TYPES, PROFILE_OPS, TOUCH_MODES, MACRO_MODES, STEP_OPS,
          ERRORS, MODS, USAGES, CONSUMER, USAGE_NAMES, CONSUMER_NAMES, ConfigError, Encoder, encode, decode,
          defaultConfig, toText, blobCrc, crc32, rgb, hex2, colourOut};
})();

if (typeof module !== 'undefined') module.exports = FxConfig;
