#!/usr/bin/env node
// Check tools/webui against the references: config.js against tools/fxconfig.py (same bytes, same JSON, same
// error paths) on the blobs written by tests/config.cpp, and lights.js against src/freex/lights.cpp (keycaps.txt from
// tests/lights.cpp). Usage: node check_webui.js BUILD_DIR
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');

const C = require('../tools/webui/config.js');
const L = require('../tools/webui/lights.js');
const dir = process.argv[2];
const tools = path.join(__dirname, '..', 'tools');

// one Python run for many cases: each case is {op: 'encode', cfg} or {op: 'decode', blob (hex)} or
// {op: 'where', cfg, offsets}; results: {blob hex} / {json} / {where: [...]} / {error}
function python(cases) {
  const prog = `
import json, sys
sys.path.insert(0, ${JSON.stringify(tools)})
import fxconfig
out = []
for c in json.load(sys.stdin):
    try:
        if c['op'] == 'encode':
            out.append({'blob': fxconfig.encode(c['cfg'])[0].hex()})
        elif c['op'] == 'decode':
            out.append({'text': json.dumps(fxconfig.decode(bytes.fromhex(c['blob'])), indent=1) + '\\n'})
        else:
            _, e = fxconfig.encode(c['cfg'])
            out.append({'where': [e.where(o) for o in c['offsets']]})
    except fxconfig.ConfigError as e:
        out.append({'error': str(e)})
json.dump(out, sys.stdout)
`;
  return JSON.parse(execFileSync('python3', ['-c', prog], {input: JSON.stringify(cases)}).toString());
}

const hex = b => Buffer.from(b).toString('hex');
const read = n => new Uint8Array(fs.readFileSync(path.join(dir, n)));

// ---- config ----
const blobs = ['default.bin', 'full.bin', 'full-v1.bin'].map(read);
const decoded = blobs.map(b => C.decode(b));
const good = [
  ...decoded,
  C.defaultConfig(),
  {version: 1, key_light_idle_s: 'never', profiles: [{keys: [
    {light: {idle: '#102030', press: [1, 2, 3]}}, {light: {press: 'red', fade_ms: 250}}]}]},
  {profiles: [{keys: [
    {press: {type: 'macro', steps: [{op: 'tap', action: {type: 'key', usage: 'x'}}]}},
    {press: {type: 'macro', steps: [{op: 'tap', action: {type: 'key', usage: 'x'}}]}},
    {hold: {type: 'macro', mode: 'while_held', repeat: 3, steps: [{op: 'delay', ms: 65535},
      {op: 'down', action: {type: 'touch', x: 32767, y: 1}}, {op: 'up', action: {type: 'consumer', usage: 0xfff}}]}}]},
    {keys: [{tap: {type: 'key', usage: 0x87, mods: ['rgui', 'lctrl']}, double: {type: 'key', usage: '0x89'},
             press: {type: 'mouse_move', dx: -128, dy: 127, wheel: -1, pan: 1, interval_ms: 255}, hold_ms: 65535,
             double_ms: 1}, {press: {type: 'profile', op: 'momentary', index: 3}, tap: {type: 'profile'},
             double: {type: 'swipe', x0: 1, y0: 2, x1: 3, y1: 4, duration_ms: 500, steps: 20},
             hold: {type: 'absolute', x: 5, y: 6, buttons: 31}}, {press: {type: 'key', usage: 0, mods: 2}}]},
    {keys: [{press: {type: 'consumer', usage: 'volume_up'}, light: {idle: 'amber', press: 'purple', fade_ms: 10000}},
            {press: {type: 'mouse_button'}, tap: {type: 'touch', mode: 'tap'}, light: {idle: [0, 0, 64]}},
            {press: {type: 'none'}}]}],
   key_light_idle_s: 65534},
  // every key / media name (the tables must match fxconfig's)
  {profiles: [{keys: [{press: {type: 'macro', steps: [
    ...Object.keys(C.USAGES).map(u => ({op: 'tap', action: {type: 'key', usage: u}})),
    ...Object.keys(C.CONSUMER).map(u => ({op: 'tap', action: {type: 'consumer', usage: u}}))]}}]}]},
];
const bad = [
  {version: 3}, {lights: 1}, {key_light_idle_s: -1}, {key_light_idle_s: 0xffff}, {key_light_idle_s: 'soon'},
  {profiles: [{}, {}, {}, {}, {}]}, {profiles: [{keys: [{}, {}, {}, {}]}]},
  {profiles: [{keys: [{light: {idle: 'nope'}}]}]}, {profiles: [{keys: [{light: {idle: [1, 2, 256]}}]}]},
  {profiles: [{keys: [{light: {fade_ms: 10001}}]}]}, {profiles: [{keys: [{light: {colour: 'red'}}]}]},
  {profiles: [{keys: [{press: {type: 'nope'}}]}]}, {profiles: [{keys: [{press: {usage: 'a'}}]}]},
  {profiles: [{keys: [{press: {type: 'key', usage: 'nokey'}}]}]},
  {profiles: [{keys: [{press: {type: 'key', usage: 'a', mods: ['hyper']}}]}]},
  {profiles: [{keys: [{press: {type: 'key', usage: 256}}]}]},
  {profiles: [{keys: [{press: {type: 'mouse_move', dx: 200}}]}]},
  {profiles: [{keys: [{press: {type: 'profile', op: 'jump'}}]}]},
  {profiles: [{keys: [{press: {type: 'macro', steps: []}}]}]},
  {profiles: [{keys: [{press: {type: 'macro', steps: [{op: 'wait'}]}}]}]},
  {profiles: [{keys: [{press: {type: 'macro', steps: [{op: 'tap', action: {type: 'macro', steps: [{op: 'delay'}]}}]}}]}]},
  {profiles: [{keys: [{press: {type: 'absolute', x: 65536}}]}]},
  {profiles: [{keys: [{press: {type: 'key', usage: 'a'}, hold_ms: 70000}]}]},
  {profiles: [{keys: [{press: {type: 'key', usage: 'a'}, tip: 1}]}]},
  // too many steps (4080 bytes at most)
  {profiles: [{keys: [{press: {type: 'macro', steps: Array.from({length: 209}, (_, i) => ({op: 'delay', ms: i}))}}]}]},
];
const cases = [...good.map(cfg => ({op: 'encode', cfg})), ...bad.map(cfg => ({op: 'encode', cfg})),
               ...blobs.map(b => ({op: 'decode', blob: hex(b)}))];
const offsets = Array.from({length: 1100}, (_, i) => i * 4 + (i % 4));
cases.push(...good.map(cfg => ({op: 'where', cfg, offsets})));
const res = python(cases);
let i = 0;
for (const cfg of good) {
  const r = res[i++];
  assert.ok(r.blob, `python rejected ${JSON.stringify(cfg)}: ${r.error}`);
  assert.equal(hex(C.encode(cfg).blob), r.blob, `encode ${JSON.stringify(cfg).slice(0, 200)}`);
}
for (const cfg of bad) {
  const r = res[i++];
  assert.ok(r.error, `python accepted ${JSON.stringify(cfg).slice(0, 200)}`);
  assert.throws(() => C.encode(cfg), C.ConfigError, `js accepted ${JSON.stringify(cfg).slice(0, 200)}`);
}
for (const b of blobs) assert.equal(C.toText(C.decode(b)), res[i++].text, 'decode / JSON text');
for (const cfg of good) {
  const e = C.encode(cfg).encoder;
  assert.deepEqual(offsets.map(o => e.where(o)), res[i++].where, 'where()');
}
// export -> fxconfig.encode -> the same bytes as the JS encode (the export is fxctl.py config set input)
for (const cfg of good) {
  const text = C.toText(C.decode(C.encode(cfg).blob));
  const [r] = python([{op: 'encode', cfg: JSON.parse(text)}]);
  assert.equal(r.blob, hex(C.encode(JSON.parse(text)).blob), 'export round trip');
}
// the name tables are complete (python's tables have the same size)
const [sizes] = JSON.parse(execFileSync('python3', ['-c', `import sys, json; sys.path.insert(0, ${JSON.stringify(tools)}); import fxconfig as f
print(json.dumps([[len(f.USAGES), len(f.CONSUMER), len(f.COLOURS), f.TYPES, f.ERRORS, f.MODS]]))`]).toString());
assert.deepEqual(sizes, [Object.keys(C.USAGES).length, Object.keys(C.CONSUMER).length, Object.keys(C.COLOURS).length,
                         C.TYPES, C.ERRORS, C.MODS]);
// the C default blob
assert.equal(hex(C.encode(C.defaultConfig()).blob), hex(blobs[0]));
// broken blobs are refused
const broken = blobs[1].slice();
broken[40] ^= 1;
assert.throws(() => C.decode(broken), /CRC/);
assert.throws(() => C.decode(blobs[1].subarray(0, 100)), /length/);

// ---- keycap lights ----
const lines = fs.readFileSync(path.join(dir, 'keycaps.txt'), 'utf8').trim().split('\n');
let s, cfg, k, idle, next, frames = 0;
// the C code computes a frame every 10 ms (frames change the state) and prints only some: the same here
const upTo = t => { for (; next < t; next += 10) L.keycaps(s, cfg, idle, next, k); };
for (const line of lines) {
  const w = line.trim().split(/\s+/);
  const n = w.slice(1).map(Number);
  if (w[0] === 'cfg') {
    [k, idle] = n;
    cfg = [0, 1, 2].map(j => ({idle: n.slice(2 + 7 * j, 5 + 7 * j), press: n.slice(5 + 7 * j, 8 + 7 * j), fade_ms: n[8 + 7 * j]}));
    s = L.create();
    next = 0;
  } else if (w[0] === 'down' || w[0] === 'up' || w[0] === 'act') {
    upTo(Math.ceil(n[1] / 10) * 10);
    if (w[0] === 'act') L.activity(s, n[1]);
    else L.key(s, n[0], w[0] === 'down', n[1]);
  } else {
    const t = n[0];
    upTo(t);
    const {out, lit} = L.keycaps(s, cfg, idle, t, k);
    next = t + 10;
    assert.deepEqual([+lit, ...out.flat()], n.slice(1), `keycaps at ${t} (K ${k}, idle ${idle}): ${line}`);
    frames++;
  }
}
assert.ok(frames > 1000);

// the brightness slider: split / join of stored colours
for (const base of [[255, 255, 255], [255, 153, 0], [0, 0, 255], [128, 0, 255], [255, 0, 255]]) {
  let last = 0;
  for (let p = 1; p <= 100; p++) {
    const c = L.joinColour(base, p), m = Math.max(...c);
    assert.ok(m >= 1 && m >= last, `join ${base} ${p}`);
    last = m;
    const back = L.splitColour(c);
    assert.deepEqual(L.joinColour(back.base, back.p), c, `split / join ${base} ${p}`);
  }
  assert.deepEqual(L.joinColour(base, 100), base);
}
for (let m = 1; m <= 255; m++) {
  const c = [0, 0, m], back = L.splitColour(c);
  assert.deepEqual(back.base, [0, 0, 255]);
  if (L.joinColour([0, 0, 255], back.p)[2] !== m) continue;   // not every value is a percent step
}
// every preset at every brightness is recognised again (the UI selects its swatch), unless another preset
// gives the very same value; the picked colour comes first
const presets = ['white', 'red', 'green', 'blue', 'yellow', 'amber', 'cyan', 'magenta', 'purple'].map(n => C.COLOURS[n]);
for (const base of presets)
  for (let p = 1; p <= 100; p++) {
    const c = L.joinColour(base, p), m = L.matchColour(c, presets);
    assert.deepEqual(L.joinColour(m.base, m.p), c, `match ${base} ${p}`);
    if (presets.filter(b => L.joinColour(b, p).join() === c.join()).length === 1) assert.deepEqual(m.base, base, `preset ${base} ${p}`);
    assert.deepEqual(L.matchColour(c, [base, ...presets]).base, base, `picked ${base} ${p}`);
  }
assert.deepEqual(L.matchColour([12, 7, 0], presets).base, [255, 153, 0]);     // amber at 25 %
assert.deepEqual(L.splitColour([12, 7, 0]).base, [255, 149, 0]);              // (without the candidates)
assert.equal(L.splitColour([0, 0, 0]), null);
assert.deepEqual(L.splitColour([0, 0, 0x40]), {base: [0, 0, 255], p: 53});
assert.equal(L.STEPS.length, 16);
console.log(`check_webui: ok (${good.length} configs, ${bad.length} rejected, ${frames} light frames)`);
