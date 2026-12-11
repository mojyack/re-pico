// Keycap lights, the same integer math as src/freex/lights.cpp (Lights::key, note_activity, keycaps,
// gamma, fade_out, scale, mix). tests/check_webui.js compares it with a table from the firmware code (tests/lights.cpp).
// Only the keycap part: download mode, USB rest, brightness mode and power-off do not happen in the picture.
'use strict';

const FxLights = (() => {
  const ONE = 4096, KEYS = 3, KEY_IDLE_S = 30, KEY_IDLE_NEVER = 0xffff, KEY_IDLE_FADE_MS = 1000;
  const DEFAULT_KEY_BRIGHTNESS = 161;
  // x^2.2 at x = i / 32
  const GAMMA = [0, 2, 9, 22, 42, 69, 103, 145, 194, 251, 317, 391, 473, 565, 665, 773, 891, 1019, 1155, 1301, 1456,
                 1621, 1796, 1981, 2175, 2380, 2594, 2819, 3053, 3298, 3554, 3820, 4096];
  // brightness mode steps: max(1, 255 (i / 16)^2.2), i = 1..16
  const STEPS = [1, 3, 6, 12, 20, 29, 41, 55, 72, 91, 112, 135, 161, 190, 221, 255];
  const u32 = v => v >>> 0;

  function interp(tab, x) {
    if (x >= ONE) return tab[32];
    const i = x >>> 7, f = x & 127;
    return tab[i] + (((tab[i + 1] - tab[i]) * f) >>> 7);
  }
  const gamma = x => interp(GAMMA, x);
  // fade out over ms (gamma), from full at t = 0
  const fadeOut = (t, ms) => t >= ms ? 0 : gamma(ONE - Math.floor(t * ONE / ms));

  function scale(c, x, brightness) {
    if (x > ONE) x = ONE;
    const k = x * brightness, d = ONE * 255;
    return c.map(v => Math.floor((v * k + d - 1) / d));
  }
  // from at x = ONE, to at x = 0
  const mix = (from, to, x) => Math.floor((to * (ONE - x) + from * x + ONE / 2) / ONE);

  // state: what fx_lights_key / fx_lights_activity keep (struct FxLights, keycap part)
  const create = () => ({keysDown: 0, keysFading: 0, keyRelease: [0, 0, 0], activity: 0});

  function key(s, k, down, now) {
    if (k >= KEYS) return;
    const bit = 1 << k;
    if (down) {
      s.keysDown |= bit;
      s.keysFading &= ~bit;
    } else if (s.keysDown & bit) {
      s.keysDown &= ~bit;
      s.keysFading |= bit;
      s.keyRelease[k] = now;
    }
    s.activity = now;
  }

  function activity(s, now) {
    s.activity = now;
  }

  // cfg: 3 × {idle: [r, g, b], press: [r, g, b], fade_ms}; returns {out: 3 × [r, g, b], lit}
  function keycaps(s, cfg, idleS, now, keyBrightness) {
    const out = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
    let level = ONE;
    if (s.keysDown !== 0) s.activity = now;
    if (idleS !== KEY_IDLE_NEVER) {
      const idleMs = (idleS === 0 ? KEY_IDLE_S : idleS) * 1000;
      const t = u32(now - s.activity);
      if (t >= idleMs) {
        const x = fadeOut(t - idleMs, KEY_IDLE_FADE_MS);
        level = level < x ? level : x;
      }
    }
    let lit = false;
    for (let k = 0; k < KEYS; k++) {
      const c = cfg[k], bit = 1 << k;
      let rgb = c.idle;
      if (s.keysDown & bit) {
        rgb = c.press;
      } else if (s.keysFading & bit) {
        const t = u32(now - s.keyRelease[k]);
        if (t >= c.fade_ms) {
          s.keysFading &= ~bit;
        } else {
          const x = fadeOut(t, c.fade_ms);
          rgb = [0, 1, 2].map(i => mix(c.press[i], c.idle[i], x));
        }
      }
      if (level === 0 || (rgb[0] | rgb[1] | rgb[2]) === 0) continue;
      out[k] = scale(rgb, level, keyBrightness);
      lit = true;
    }
    return {out, lit};
  }

  // anything still changing (a fade, or the idle timeout ahead)
  function moving(s, cfg, idleS, now) {
    if (s.keysFading) return true;
    if (idleS === KEY_IDLE_NEVER) return false;
    const idleMs = (idleS === 0 ? KEY_IDLE_S : idleS) * 1000;
    return u32(now - s.activity) < idleMs + KEY_IDLE_FADE_MS + 10;
  }

  // colour + brightness <-> the stored [r, g, b] (the UI's brightness slider; the blob has only RGB).
  // brightness p (1..100 %) is perceptual: largest channel = 255 (p / 100)^2.2, at least 1.
  const level = p => Math.max(1, Math.round(255 * Math.pow(p / 100, 2.2)));
  // base: [r, g, b] at full scale (largest channel 255) -> stored colour
  function joinColour(base, p) {
    const m = Math.max(...base), v = level(p);
    if (!m) return null;
    const c = base.map(x => Math.round(x * v / m));
    return c.some(x => x) ? c : base.map(x => x === m ? 1 : 0);
  }
  // stored colour -> {base, p} (null: off); p is the brightness that gives the same largest channel back
  function splitColour(c) {
    const m = c ? Math.max(...c) : 0;
    if (!m) return null;
    const base = c.map(x => Math.round(x * 255 / m));
    let p = Math.min(100, Math.max(1, Math.round(100 * Math.pow(m / 255, 1 / 2.2))));
    for (let d = 1; level(p) !== m && d <= 3; d++) {
      if (p + d <= 100 && level(p + d) === m) p += d;
      else if (p - d >= 1 && level(p - d) === m) p -= d;
    }
    return {base, p};
  }

  // stored colour -> {base, p} like splitColour, but the base is one of the candidates (full-scale colours: the
  // presets, the colour picked last) when that candidate at p gives exactly the stored colour: scaling down
  // rounds, so splitColour alone can come back with a slightly different colour (amber at 3 %: 255,149,0)
  function matchColour(c, candidates) {
    const split = splitColour(c);
    if (!split) return null;
    const key = c.join();
    const base = candidates.find(b => b && joinColour(b, split.p)?.join() === key);
    return base ? {base: base.slice(), p: split.p} : split;
  }

  return {ONE, KEYS, joinColour, splitColour, matchColour, level, KEY_IDLE_S, KEY_IDLE_NEVER, KEY_IDLE_FADE_MS, DEFAULT_KEY_BRIGHTNESS, STEPS, gamma, fadeOut,
          scale, mix, create, key, activity, keycaps, moving};
})();

if (typeof module !== 'undefined') module.exports = FxLights;
