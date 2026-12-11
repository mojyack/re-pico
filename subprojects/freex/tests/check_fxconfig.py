#!/usr/bin/env python3
"""Check tools/fxconfig.py against the firmware blob code: blobs written by tests/config.cpp (FREEX_DUMP_DIR)."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'tools'))
import fxconfig  # noqa: E402

d = sys.argv[1]
default = open(os.path.join(d, 'default.bin'), 'rb').read()
full = open(os.path.join(d, 'full.bin'), 'rb').read()
full_v1 = open(os.path.join(d, 'full-v1.bin'), 'rb').read()
# the built-in default, encoded by Python == built by C
assert fxconfig.encode(fxconfig.default_config())[0] == default
assert fxconfig.decode(default) == fxconfig.default_config()
# every action type: decode, encode again -> the same bytes (the step pool keeps its layout here:
# one macro using steps 1-5 of 6 is not reproducible, so compare the decoded forms)
cfg = fxconfig.decode(full)
again, _ = fxconfig.encode(cfg)
assert fxconfig.decode(again) == cfg
m = cfg['profiles'][3]['keys'][1]['press']
assert m['type'] == 'macro' and m['mode'] == 'toggle' and m['repeat'] == 9 and len(m['steps']) == 5
assert cfg['profiles'][0]['keys'][0]['press'] == {'type': 'key', 'usage': 'a', 'mods': ['lshift']}
assert cfg['profiles'][0]['keys'][0]['double_ms'] == 0x1234
# lights / globals (tests/config.cpp full_settings)
assert cfg['key_light_idle_s'] == 0x1234
assert cfg['profiles'][0]['keys'][0]['light'] == {'idle': '010203', 'press': '040506', 'fade_ms': 700}
assert cfg['profiles'][3]['keys'][2]['light'] == {'press': 'ff8000', 'fade_ms': 10000}
assert 'light' not in cfg['profiles'][1]['keys'][1]
# version 1: the same, without lights; written again as version 2
cfg1 = fxconfig.decode(full_v1)
assert 'key_light_idle_s' not in cfg1 and cfg1['version'] == 2
strip = {'version': 2, 'profiles': [{'keys': [{t: v for t, v in b.items() if t != 'light'} for b in p['keys']]}
                                    for p in cfg['profiles']]}
assert cfg1 == strip
assert fxconfig.decode(fxconfig.encode(cfg1)[0]) == cfg1
# colour forms
blob, _ = fxconfig.encode({'version': 1, 'key_light_idle_s': 'never', 'profiles': [{'keys': [
    {'light': {'idle': '#102030', 'press': [1, 2, 3]}}, {'light': {'press': 'red', 'fade_ms': 250}}]}]})
c = fxconfig.decode(blob)
assert c['key_light_idle_s'] == 'never'
assert c['profiles'][0]['keys'][0]['light'] == {'idle': '102030', 'press': '010203'}
assert c['profiles'][0]['keys'][1]['light'] == {'press': 'red', 'fade_ms': 250}
# shared step lists are stored once; error offsets map back to a path
blob, enc = fxconfig.encode({'profiles': [{'keys': [
    {'press': {'type': 'macro', 'steps': [{'op': 'tap', 'action': {'type': 'key', 'usage': 'x'}}]}},
    {'press': {'type': 'macro', 'steps': [{'op': 'tap', 'action': {'type': 'key', 'usage': 'x'}}]}}]}]})
assert len(blob) == fxconfig.HEADER + fxconfig.GLOBALS + 12 * (fxconfig.BINDING + fxconfig.LIGHT) + fxconfig.STEP
assert enc.where(fxconfig.HEADER + fxconfig.GLOBALS + fxconfig.BINDING + 3).startswith('profiles[0].keys[1].press')
assert enc.where(fxconfig.HEADER + fxconfig.GLOBALS + 12 * fxconfig.BINDING + fxconfig.LIGHT * 4 + 6) \
    .startswith('profiles[1].keys[1].light')
assert enc.where(fxconfig.HEADER + 2).startswith('key_light_idle_s')
assert enc.where(len(blob) - 1).startswith('profiles[0].keys[0].press.steps[0]')
for bad in ({'version': 3}, {'lights': 1}, {'key_light_idle_s': -1}, {'key_light_idle_s': 0xffff},
            {'profiles': [{'keys': [{'light': {'idle': 'nope'}}]}]},
            {'profiles': [{'keys': [{'light': {'idle': [1, 2, 256]}}]}]},
            {'profiles': [{'keys': [{'light': {'fade_ms': 10001}}]}]},
            {'profiles': [{'keys': [{'light': {'colour': 'red'}}]}]}, {'profiles': [{'keys': [{'press': {'type': 'nope'}}]}]},
            {'profiles': [{'keys': [{'press': {'type': 'key', 'usage': 'nokey'}}]}]},
            {'profiles': [{'keys': [{'press': {'type': 'mouse_move', 'dx': 200}}]}]},
            {'profiles': [{'keys': [{'press': {'type': 'macro', 'steps': []}}]}]}):
    try:
        fxconfig.encode(bad)
        assert False, bad
    except fxconfig.ConfigError:
        pass
print('check_fxconfig: ok')
