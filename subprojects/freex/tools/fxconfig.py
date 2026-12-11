#!/usr/bin/env python3
"""Config blob <-> JSON for our firmware (src/freex/blob.hpp). Used by fxctl.py.

    fxconfig.py decode BLOB.bin [OUT.json]    # blob -> JSON
    fxconfig.py encode IN.json OUT.bin        # JSON -> blob
    fxconfig.py default [OUT.json]            # the firmware's built-in config as JSON

JSON form:
    {"version": 2,                       # 1 (no lights) is accepted; always written as version 2
     "key_light_idle_s": 0,              # keycap lights dark after this long without a key;
                                         # 0 / missing: default (30 s), "never"
     "profiles": [                       # 4 profiles
       {"keys": [                        # k1, k2, k3 (the Free2 has no k3; it is still in the blob)
          {"press": ACTION, "tap": ACTION, "double": ACTION, "hold": ACTION,   # missing / null: none
           "hold_ms": 0, "double_ms": 0,                                        # 0 / missing: default
           "light": LIGHT},                                                     # missing: off
          ...]},
       ...]}
LIGHT (the keycap light of this key in this profile; scaled by the device brightness):
    {"idle": COLOUR, "press": COLOUR, "fade_ms": 0}
    idle: while the key is up; press: while it is down; fade_ms: from press back to idle after the
    release (0..10000). Missing colours: off. Steady: idle = press; flash on press: press only.
COLOUR: "rrggbb" / "#rrggbb", [r, g, b], or a name (COLOURS).
ACTION (fields with a default may be left out):
    {"type": "key", "usage": "a" | 0x04, "mods": ["lshift", ...] | 0x02}   usage 0: modifiers only
    {"type": "consumer", "usage": "volume_up" | 0xe9}                       0..0xfff
    {"type": "mouse_button", "buttons": 1}                                  bits 0-4
    {"type": "mouse_move", "dx": 0, "dy": 0, "wheel": 0, "pan": 0, "interval_ms": 0}  0: once
    {"type": "profile", "op": "next" | "set" | "momentary", "index": 0}
    {"type": "absolute", "x": 0, "y": 0, "buttons": 0}                      0..32767
    {"type": "touch", "x": 0, "y": 0, "mode": "hold" | "tap"}
    {"type": "swipe", "x0": 0, "y0": 0, "x1": 0, "y1": 0, "duration_ms": 0, "steps": 0}
    {"type": "macro", "mode": "once" | "while_held" | "toggle", "repeat": 0, "steps": [STEP, ...]}
STEP: {"op": "down" | "up" | "tap", "action": ACTION} or {"op": "delay", "ms": 100}
    (key, consumer, mouse_button, mouse_move, absolute, touch with mode hold).
Macro steps are stored in one pool; identical step lists are stored once.
"""
import json
import struct
import sys
import zlib

MAGIC = 0x46435846
VERSION = 2
PROFILES, KEYS = 4, 3
HEADER, ACTION, BINDING, STEP = 16, 12, 4 * 12 + 4, 16
GLOBALS, LIGHT = 16, 8
LIGHT_FADE_MAX_MS = 10000
IDLE_NEVER = 0xffff
COLOURS = {'off': (0, 0, 0), 'white': (255, 255, 255), 'red': (255, 0, 0), 'green': (0, 255, 0),
           'blue': (0, 0, 255), 'yellow': (255, 255, 0), 'amber': (255, 153, 0), 'cyan': (0, 255, 255),
           'magenta': (255, 0, 255), 'purple': (128, 0, 255)}
COLOUR_NAMES = {v: k for k, v in COLOURS.items() if k != 'off'}
MAX_SIZE = 4096 - 16
TRIGGERS = ['press', 'tap', 'double', 'hold']
TYPES = ['none', 'key', 'consumer', 'mouse_button', 'mouse_move', 'profile', 'absolute', 'touch', 'swipe', 'macro']
PROFILE_OPS = ['next', 'set', 'momentary']
TOUCH_MODES = ['hold', 'tap']
MACRO_MODES = ['once', 'while_held', 'toggle']
STEP_OPS = ['down', 'up', 'tap', 'delay']
ERRORS = ['none', 'header', 'length', 'crc', 'action type', 'parameter', 'reserved byte', 'macro steps',
          'step op / delay']

MODS = ['lctrl', 'lshift', 'lalt', 'lgui', 'rctrl', 'rshift', 'ralt', 'rgui']
USAGES = {chr(ord('a') + i): 0x04 + i for i in range(26)}
USAGES.update({str((i + 1) % 10): 0x1e + i for i in range(10)})
USAGES.update({f'f{i + 1}': 0x3a + i for i in range(12)})
USAGES.update({f'f{i + 13}': 0x68 + i for i in range(12)})
USAGES.update({
    'enter': 0x28, 'esc': 0x29, 'backspace': 0x2a, 'tab': 0x2b, 'space': 0x2c, 'minus': 0x2d, 'equal': 0x2e,
    'lbracket': 0x2f, 'rbracket': 0x30, 'backslash': 0x31, 'semicolon': 0x33, 'quote': 0x34, 'grave': 0x35,
    'comma': 0x36, 'dot': 0x37, 'slash': 0x38, 'capslock': 0x39, 'printscreen': 0x46, 'scrolllock': 0x47,
    'pause': 0x48, 'insert': 0x49, 'home': 0x4a, 'pageup': 0x4b, 'delete': 0x4c, 'end': 0x4d, 'pagedown': 0x4e,
    'right': 0x4f, 'left': 0x50, 'down': 0x51, 'up': 0x52, 'numlock': 0x53, 'menu': 0x65,
})
USAGES.update({m: 0xe0 + i for i, m in enumerate(MODS)})
CONSUMER = {'play_pause': 0xcd, 'next_track': 0xb5, 'prev_track': 0xb6, 'stop': 0xb7, 'mute': 0xe2,
            'volume_up': 0xe9, 'volume_down': 0xea, 'brightness_up': 0x6f, 'brightness_down': 0x70,
            'ac_back': 0x224, 'ac_forward': 0x225, 'ac_home': 0x223, 'ac_search': 0x221}
USAGE_NAMES = {v: k for k, v in USAGES.items()}
CONSUMER_NAMES = {v: k for k, v in CONSUMER.items()}


class ConfigError(Exception):
    pass


def blob_crc(blob):
    return zlib.crc32(blob[12:], zlib.crc32(blob[:8]))


def _name(table, names, v, what):
    if isinstance(v, str):
        if v in table:
            return table[v]
        try:
            return int(v, 0)
        except ValueError:
            raise ConfigError(f'unknown {what} {v!r}')
    return int(v)


def _enum(values, v, what):
    if isinstance(v, int):
        return v
    if v not in values:
        raise ConfigError(f'{what}: one of {", ".join(values)}, not {v!r}')
    return values.index(v)


def _mods(v):
    if isinstance(v, int):
        return v
    if isinstance(v, str):
        v = [v]
    bits = 0
    for m in v:
        if m not in MODS:
            raise ConfigError(f'unknown modifier {m!r} ({", ".join(MODS)})')
        bits |= 1 << MODS.index(m)
    return bits


def _colour(v, path):
    if v is None:
        return (0, 0, 0)
    if isinstance(v, str):
        if v in COLOURS:
            return COLOURS[v]
        h = v[1:] if v.startswith('#') else v
        if len(h) == 6:
            try:
                return tuple(bytes.fromhex(h))
            except ValueError:
                pass
        raise ConfigError(f'{path}: colour "rrggbb", [r, g, b] or one of {", ".join(COLOURS)}, not {v!r}')
    if isinstance(v, (list, tuple)) and len(v) == 3 and all(isinstance(c, int) and 0 <= c <= 255 for c in v):
        return tuple(v)
    raise ConfigError(f'{path}: colour "rrggbb", [r, g, b] or one of {", ".join(COLOURS)}, not {v!r}')


def _colour_out(c):
    return COLOUR_NAMES.get(tuple(c), bytes(c).hex())


def _light(v, path):
    if v is None:
        return bytes(LIGHT)
    if not isinstance(v, dict):
        raise ConfigError(f'{path}: an object {{"idle", "press", "fade_ms"}}')
    for f in v:
        if f not in ('idle', 'press', 'fade_ms'):
            raise ConfigError(f'{path}: unknown field {f!r}')
    fade = v.get('fade_ms', 0)
    if not isinstance(fade, int) or not 0 <= fade <= LIGHT_FADE_MAX_MS:
        raise ConfigError(f'{path}.fade_ms: 0..{LIGHT_FADE_MAX_MS}')
    return bytes(_colour(v.get('idle'), path + '.idle') + _colour(v.get('press'), path + '.press')) + \
        struct.pack('<H', fade)


def _idle_s(v):
    if v == 'never':
        return IDLE_NEVER
    if not isinstance(v, int) or not 0 <= v < IDLE_NEVER:
        raise ConfigError(f'key_light_idle_s: 0 (default) .. {IDLE_NEVER - 1} or "never", not {v!r}')
    return v


# ---- encode ----

class Encoder:
    def __init__(self):
        self.steps = []      # encoded 16-byte step records
        self.lists = {}      # step list bytes -> first index
        self.spans = []      # (start, end, path) of every record, to explain an error offset

    def action(self, a, path, in_step=False):
        if a is None:
            return bytes(ACTION)
        if not isinstance(a, dict) or 'type' not in a:
            raise ConfigError(f'{path}: an action needs a "type"')
        t = a['type']
        if t not in TYPES:
            raise ConfigError(f'{path}: unknown type {t!r}')
        g = lambda k, d=0: a.get(k, d)
        if t == 'none':
            p = b''
        elif t == 'key':
            p = struct.pack('<BB', _name(USAGES, USAGE_NAMES, g('usage'), 'key'), _mods(g('mods')))
        elif t == 'consumer':
            p = struct.pack('<H', _name(CONSUMER, CONSUMER_NAMES, g('usage'), 'consumer usage'))
        elif t == 'mouse_button':
            p = struct.pack('<B', g('buttons', 1))
        elif t == 'mouse_move':
            p = struct.pack('<bbbbB', g('dx'), g('dy'), g('wheel'), g('pan'), g('interval_ms'))
        elif t == 'profile':
            p = struct.pack('<BB', _enum(PROFILE_OPS, g('op', 'next'), f'{path}.op'), g('index'))
        elif t == 'absolute':
            p = struct.pack('<HHB', g('x'), g('y'), g('buttons'))
        elif t == 'touch':
            p = struct.pack('<HHB', g('x'), g('y'), _enum(TOUCH_MODES, g('mode', 'hold'), f'{path}.mode'))
        elif t == 'swipe':
            p = struct.pack('<HHHHHB', g('x0'), g('y0'), g('x1'), g('y1'), g('duration_ms'), g('steps'))
        else:  # macro
            if in_step:
                raise ConfigError(f'{path}: no macro inside a macro')
            first, count = self.macro_steps(g('steps', []), path)
            p = struct.pack('<HHBB', first, count, _enum(MACRO_MODES, g('mode', 'once'), f'{path}.mode'),
                            g('repeat'))
        return bytes([TYPES.index(t)]) + p + bytes(ACTION - 1 - len(p))

    def macro_steps(self, steps, path):
        recs = []
        for i, s in enumerate(steps):
            sp = f'{path}.steps[{i}]'
            op = _enum(STEP_OPS, s.get('op'), f'{sp}.op')
            if STEP_OPS[op] == 'delay':
                recs.append((struct.pack('<BBH', op, 0, s.get('ms', 0)) + bytes(ACTION), sp))
            else:
                recs.append((struct.pack('<BBH', op, 0, 0) + self.action(s.get('action'), sp + '.action', True), sp))
        if not recs:
            raise ConfigError(f'{path}: a macro needs steps')
        key = b''.join(r for r, _ in recs)
        if key not in self.lists:
            self.lists[key] = len(self.steps)
            self.steps.extend(recs)
        return self.lists[key], len(recs)

    def encode(self, cfg):
        try:
            return self._encode(cfg)
        except struct.error as e:
            raise ConfigError(f'value out of range: {e}')

    def _encode(self, cfg):
        if cfg.get('version', VERSION) not in (1, VERSION):
            raise ConfigError(f'version {cfg.get("version")}: only 1 and {VERSION} are known')
        for f in cfg:
            if f not in ('version', 'key_light_idle_s', 'profiles'):
                raise ConfigError(f'unknown field {f!r}')
        profiles = cfg.get('profiles', [])
        if len(profiles) > PROFILES:
            raise ConfigError(f'{len(profiles)} profiles, at most {PROFILES}')
        body = struct.pack('<H', _idle_s(cfg.get('key_light_idle_s', 0))) + bytes(GLOBALS - 2)
        self.spans.append((HEADER, HEADER + GLOBALS, 'key_light_idle_s'))
        lights = b''
        for p in range(PROFILES):
            keys = profiles[p].get('keys', []) if p < len(profiles) else []
            if len(keys) > KEYS:
                raise ConfigError(f'profiles[{p}]: {len(keys)} keys, at most {KEYS}')
            for k in range(KEYS):
                b = (keys[k] or {}) if k < len(keys) else {}
                for t in b:
                    if t not in TRIGGERS + ['hold_ms', 'double_ms', 'light']:
                        raise ConfigError(f'profiles[{p}].keys[{k}]: unknown field {t!r}')
                for i, t in enumerate(TRIGGERS):
                    path = f'profiles[{p}].keys[{k}].{t}'
                    start = HEADER + len(body)
                    body += self.action(b.get(t), path)
                    self.spans.append((start, start + ACTION, path))
                body += struct.pack('<HH', b.get('hold_ms', 0), b.get('double_ms', 0))
                lights += _light(b.get('light'), f'profiles[{p}].keys[{k}].light')
        for i in range(PROFILES * KEYS):
            start = HEADER + len(body) + i * LIGHT
            self.spans.append((start, start + LIGHT, f'profiles[{i // KEYS}].keys[{i % KEYS}].light'))
        body += lights
        for rec, path in self.steps:
            start = HEADER + len(body)
            body += rec
            self.spans.append((start, start + STEP, path))
        size = HEADER + len(body)
        if size > MAX_SIZE:
            raise ConfigError(f'{size} bytes, at most {MAX_SIZE} ({len(self.steps)} macro steps)')
        head = struct.pack('<IHHIBBH', MAGIC, VERSION, size, 0, PROFILES, KEYS, len(self.steps))
        blob = bytearray(head + body)
        struct.pack_into('<I', blob, 8, blob_crc(blob))
        return bytes(blob)

    def where(self, offset):
        for start, end, path in self.spans:
            if start <= offset < end:
                return f'{path} (byte {offset - start} of the record)'
        return 'header' if offset < HEADER else f'offset {offset}'


def encode(cfg):
    """JSON object -> (blob, encoder); encoder.where(offset) explains a firmware error offset."""
    e = Encoder()
    return e.encode(cfg), e


# ---- decode ----

def _decode_action(r, steps_blob=None):
    t = r[0]
    if t >= len(TYPES):
        raise ConfigError(f'unknown action type {t}')
    name = TYPES[t]
    p = r[1:]
    if name == 'none':
        return None
    a = {'type': name}
    if name == 'key':
        a['usage'] = USAGE_NAMES.get(p[0], p[0])
        if p[1]:
            a['mods'] = [m for i, m in enumerate(MODS) if p[1] & (1 << i)]
    elif name == 'consumer':
        u, = struct.unpack_from('<H', p)
        a['usage'] = CONSUMER_NAMES.get(u, u)
    elif name == 'mouse_button':
        a['buttons'] = p[0]
    elif name == 'mouse_move':
        a.update(zip(['dx', 'dy', 'wheel', 'pan', 'interval_ms'], struct.unpack_from('<bbbbB', p)))
    elif name == 'profile':
        a['op'] = PROFILE_OPS[p[0]] if p[0] < len(PROFILE_OPS) else p[0]
        if a['op'] != 'next':
            a['index'] = p[1]
    elif name == 'absolute':
        a.update(zip(['x', 'y', 'buttons'], struct.unpack_from('<HHB', p)))
    elif name == 'touch':
        x, y, m = struct.unpack_from('<HHB', p)
        a.update(x=x, y=y, mode=TOUCH_MODES[m] if m < len(TOUCH_MODES) else m)
    elif name == 'swipe':
        a.update(zip(['x0', 'y0', 'x1', 'y1', 'duration_ms', 'steps'], struct.unpack_from('<HHHHHB', p)))
    else:
        first, count, mode, repeat = struct.unpack_from('<HHBB', p)
        a['mode'] = MACRO_MODES[mode] if mode < len(MACRO_MODES) else mode
        if repeat:
            a['repeat'] = repeat
        a['steps'] = [_decode_step(steps_blob[(first + i) * STEP:(first + i + 1) * STEP]) for i in range(count)]
    return a


def _decode_step(r):
    op, _, delay = struct.unpack_from('<BBH', r)
    if STEP_OPS[op] == 'delay':
        return {'op': 'delay', 'ms': delay}
    return {'op': STEP_OPS[op], 'action': _decode_action(r[4:])}


def decode(blob):
    """blob (version 1 or 2) -> JSON object (the blob is checked as far as decoding needs)."""
    if len(blob) < HEADER:
        raise ConfigError('too short')
    magic, version, size, crc, profiles, keys, nsteps = struct.unpack_from('<IHHIBBH', blob)
    if magic != MAGIC or version not in (1, VERSION) or (profiles, keys) != (PROFILES, KEYS):
        raise ConfigError(f'not a version 1 / {VERSION} config blob')
    v2 = version >= 2
    bindings = HEADER + (GLOBALS if v2 else 0)
    lights = bindings + PROFILES * KEYS * BINDING
    steps = lights + (PROFILES * KEYS * LIGHT if v2 else 0)
    if size != len(blob) or size != steps + nsteps * STEP:
        raise ConfigError('length mismatch')
    if crc != blob_crc(blob):
        raise ConfigError('CRC mismatch')
    steps_blob = blob[steps:]
    out = {'version': VERSION}
    if v2:
        idle, = struct.unpack_from('<H', blob, HEADER)
        if idle:
            out['key_light_idle_s'] = 'never' if idle == IDLE_NEVER else idle
    out['profiles'] = []
    off = bindings
    for p in range(PROFILES):
        keys_out = []
        for k in range(KEYS):
            b = {}
            for t in TRIGGERS:
                a = _decode_action(blob[off:off + ACTION], steps_blob)
                if a is not None:
                    b[t] = a
                off += ACTION
            hold, dbl = struct.unpack_from('<HH', blob, off)
            off += 4
            if hold:
                b['hold_ms'] = hold
            if dbl:
                b['double_ms'] = dbl
            if v2:
                r = blob[lights + (p * KEYS + k) * LIGHT:][:LIGHT]
                light = {}
                if any(r[0:3]):
                    light['idle'] = _colour_out(r[0:3])
                if any(r[3:6]):
                    light['press'] = _colour_out(r[3:6])
                fade, = struct.unpack_from('<H', r, 6)
                if fade:
                    light['fade_ms'] = fade
                if light:
                    b['light'] = light
            keys_out.append(b)
        out['profiles'].append({'keys': keys_out})
    return out


def default_config():
    """The firmware's built-in config (src/freex/blob.cpp blob_default_keymap)."""
    return {'version': VERSION, 'profiles': [
        {'keys': [{'press': {'type': 'key', 'usage': u}} for u in 'abc']} for _ in range(PROFILES)]}


def describe_action(a):
    """One line for an action."""
    if a is None:
        return '-'
    t = a['type']
    if t == 'key':
        mods = '+'.join(a.get('mods', []))
        return f'key {mods + "+" if mods and a["usage"] else mods}{a["usage"] if a["usage"] else ""}'
    if t == 'consumer':
        return f'consumer {a["usage"]}'
    if t == 'macro':
        return f'macro {a["mode"]} x{a.get("repeat", 1) or 1}: ' + ', '.join(
            f'delay {s["ms"]}' if s['op'] == 'delay' else f'{s["op"]} {describe_action(s["action"])}' for s in a['steps'])
    return t + ' ' + ' '.join(f'{k}={v}' for k, v in a.items() if k != 'type')


def show(cfg, keys=KEYS):
    idle = cfg.get('key_light_idle_s', 0)
    print(f'keycap lights off after: {"default (30 s)" if not idle else "never" if idle == "never" else f"{idle} s"} without a key')
    for p, prof in enumerate(cfg['profiles']):
        print(f'profile {p + 1}')
        for k, b in enumerate(prof['keys'][:keys]):
            timing = ''
            if 'hold_ms' in b or 'double_ms' in b:
                timing = f' (hold {b.get("hold_ms", 0) or "default"} ms, double {b.get("double_ms", 0) or "default"} ms)'
            trig = [f'{t}: {describe_action(b[t])}' for t in TRIGGERS if t in b]
            print(f'  k{k + 1}  {"; ".join(trig) or "-"}{timing}')
            if 'light' in b:
                li = b['light']
                fade = f', fade {li["fade_ms"]} ms' if 'fade_ms' in li else ''
                print(f'      light: idle {li.get("idle", "off")}, press {li.get("press", "off")}{fade}')


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    if cmd == 'decode' and len(sys.argv) in (3, 4):
        text = json.dumps(decode(open(sys.argv[2], 'rb').read()), indent=1)
        open(sys.argv[3], 'w').write(text + '\n') if len(sys.argv) == 4 else print(text)
    elif cmd == 'encode' and len(sys.argv) == 4:
        blob, _ = encode(json.load(open(sys.argv[2])))
        open(sys.argv[3], 'wb').write(blob)
    elif cmd == 'default' and len(sys.argv) in (2, 3):
        text = json.dumps(default_config(), indent=1)
        open(sys.argv[2], 'w').write(text + '\n') if len(sys.argv) == 3 else print(text)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    try:
        main()
    except ConfigError as e:
        sys.exit(f'error: {e}')
