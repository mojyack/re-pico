// The device seen from the top, drawn as SVG: flat colours + shading from a height map (SVG lighting
// filter) + keycap light. Geometry follows the product photos (Free3: 3 keys, Free2: 2 keys).
// The light of key i comes up from under the keycap (the switch housings are clear), so it shows in the
// channels around the keycaps and spills out of the device. Its colour and strength are the CSS variables
// --l<i> (colour) and --a<i> (0..1) on the svg element (setDeviceLights), so it can change every frame.
'use strict';

function deviceSvg({keys, body, keycap, selected = -1, slide = true, labels = null}) {
  // Sizes in mm, measured on the devices (session 23): body bottom 69 × 27 (Free3) / 50 × 27 (Free2) = the outline
  // seen from the top, its top face (with the rounded edge) 67 × 24 / 47 × 24, keycap base 18 × 18, keycap top
  // 15 × 15. From photos of the devices (and the user's colouring of one, its scale from the top face): a steep
  // wall from the bottom outline up to the top face (1 mm in at the ends, 1.5 mm at the sides; top face corner
  // R 4.9 mm), then the wall top is a fillet 1.8 mm wide that rounds over into the recess, which takes all the
  // rest (63.5 × 20.4 mm on the Free3, corner R 3.7 mm); its floor (body colour, the switches on it) shows
  // around and between the keycaps. Keycaps 3.4 mm apart (pitch 21.4 mm), centred. From the product photo:
  // keycap base R ≈ .1 K, keycap top almost round.
  const MM = 100 / 18;                                         // px per mm (keycap base = 100 px)
  const PITCH = 21.4, LEN = keys === 3 ? 69 : 50;
  const K = 100, G = PITCH * MM - K;                           // keycap, keycap to keycap
  const W = Math.round(LEN * MM), H = Math.round(27 * MM);
  const LX = (W - (keys === 3 ? 67 : 47) * MM) / 2, LY = (H - 24 * MM) / 2; // steep wall: bottom outline to the top face
  const FX = LX + 1.8 * MM, FY = LY + 1.8 * MM, WR = 3.7 * MM;  // outline to the recess (wall + fillet), recess corner R
  const TOPR = 4.9 * MM;                                       // top face corner R
  const PADL = 44, PAD = 34;                                  // room for the loop / the shadow and the glow
  const VW = W + PADL + PAD, VH = H + 2 * PAD + (labels ? 34 : 0);
  const X = PADL, Y = PAD, R = 6.1 * MM, CR = 10, TR = 34;      // R: bottom outline corner  // CR: keycap base corner, TR: its top face corner
  const SPAN = keys * K + (keys - 1) * G;
  const kx = i => X + (W - SPAN) / 2 + i * (K + G), ky = Y + (H - K) / 2;
  // the recess the keys stand in
  const well = (extra = '') => rr(X + FX, Y + FY, W - 2 * FX, H - 2 * FY, WR, extra);
  const mix = (c, t, f) => `color-mix(in srgb, ${c} ${Math.round(f * 100)}%, ${t})`;
  const rr = (x, y, w, h, r, extra = '') => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ${extra}/>`;
  // height map: grey = height (luminance → alpha in the filter)
  const g = v => { const c = Math.round(v * 255); return `rgb(${c},${c},${c})`; };
  // strap ring (photos of the devices): a semicircle on the end wall, outer radius 4.3 mm, band 1.2 mm. It sits
  // on the steep wall (not reaching the slope above it): centre 0.2 mm inside the bottom outline; the legs
  // join the wall half way up (0.5 mm in), at the wall's height there (no step, so no dark line at the root)
  const RB = 1.2 * MM, RC = (4.3 - .6) * MM, RX = X + .2 * MM, RY = Y + H / 2;
  const RROOT = .5 * MM;                                       // root: from the bottom outline
  const loop = stroke => `<path d="M${X + RROOT} ${RY - RC} H${RX} A${RC} ${RC} 0 0 0 ${RX} ${RY + RC} H${X + RROOT}"
    fill="none" stroke="${stroke}" stroke-width="${RB}"/>`;
  // slide switch knob (Free3): 5.6 mm long, 12.9 mm from the ring end; on the steep long side wall. From the top
  // (photo, ref/freex-pics): its body covers the outer half of the wall band, from 0.5 mm inside the bottom
  // outline to just outside it, and its grip ridges stand out of it as 6 rounded teeth, 0.35 mm high
  const SX = X + 12.9 * MM, SW = 5.6 * MM, SY0 = Y + H - .5 * MM, SB = Y + H + .05 * MM, TH = .35 * MM;
  const teeth = Array.from({length: 6}, (_, i) => {
    const p = SW / 6, t0 = SX + p * (i + .2), t1 = SX + p * (i + .8), k = (t1 - t0) * .1;
    return `H${t0} C${t0 + k} ${SB + TH} ${t1 - k} ${SB + TH} ${t1} ${SB}`;
  }).join(' ');
  const nub = (fill, extra = '') => slide ? `<path d="M${SX} ${SY0} V${SB} ${teeth} H${SX + SW} V${SY0} Z" fill="${fill}" ${extra}/>` : '';
  // power button ("ON/OFF Function"): on the same long side wall as the slide switch, body-coloured, 8 mm long;
  // from the photos (ref/freex-pics): 10.6 mm from the ring end on the Free2, 50 mm on the Free3 (past the
  // middle, the slide switch is near the ring). Rounded seen from the side, but from the top a flat bar with
  // small corners (R 0.3 mm): from 0.5 mm inside the bottom outline to 0.3 mm outside it
  const PX = X + (keys === 3 ? 50 : 10.6) * MM, PW = 8 * MM, PY0 = Y + H - .5 * MM, PY1 = Y + H + .3 * MM;
  const pwr = (fill, extra = '') => rr(PX, PY0, PW, PY1 - PY0, .3 * MM, `fill="${fill}" ${extra}`);
  // keycap: a rounded square frustum (base K, top face inset T), as nested steps in the height map
  const T = Math.round(1.5 * MM), STEPS = 24;
  const frustum = (x, y) => Array.from({length: STEPS + 1}, (_, j) => {
    const f = j / STEPS, d = T * f;
    return rr(x + d, y + d, K - 2 * d, K - 2 * d, CR + (TR - CR) * f, `fill="${g(.56 + .42 * f)}"`);
  }).join('');
  const caps = fn => Array.from({length: keys}, (_, i) => fn(kx(i), ky, i)).join('');
  // the body in the height map. Seen from the top (photo): the outer wall is steep from the bottom outline to
  // the top face edge (LX / LY) and shows as a darker band all round (its colour below, flat here so the
  // lighting does not brighten one side), then a gentle slope (the fillet band) rises to the recess edge, the
  // highest line, and a short wall drops to the recess floor
  const BSTEPS = 16, step = (dx, dy, r, v) => rr(X + dx, Y + dy, W - 2 * dx, H - 2 * dy, r, `fill="${g(v)}"`);
  const lerp = (a, b, f) => a + (b - a) * f;
  const WALL0 = .16, BASE = .36, TOP = .55, FLOOR = .3, DROP = .35 * MM;   // heights; the recess wall
  const slope = Array.from({length: BSTEPS + 1}, (_, j) => {
    const f = j / BSTEPS, e = Math.sin(f * Math.PI / 2);      // rounding over towards the recess edge
    return step(lerp(LX, FX - DROP, f), lerp(LY, FY - DROP, f), lerp(TOPR, WR + DROP, f), lerp(BASE, TOP, e));
  }).join('');
  const drop = [1, 2, 3].map(j => step(FX - DROP + DROP * j / 3, FY - DROP + DROP * j / 3, WR + DROP * (1 - j / 3),
                                       lerp(TOP, FLOOR, j / 3))).join('');
  const wall = Array.from({length: 8}, (_, j) => {
    const f = j / 8;
    return step(LX * f, LY * f, lerp(R, TOPR, f), lerp(WALL0, BASE, f));
  }).join('');
  const body3d = wall + slope + drop;
  const height = `
    <g filter="url(#b1)">${body3d}</g>
    ${loop(g(lerp(WALL0, BASE, RROOT / LX)))}
    ${caps(frustum)}
    ${nub(g(.46))}
    ${pwr(g(.5))}`;
  // the light elements of key i: colour var(--l<i>), opacity × var(--a<i>)
  const lit = Array.from({length: keys}, (_, i) => [`var(--l${i}, #000)`, i]);
  const op = (i, o) => `style="opacity:calc(${o} * var(--a${i}, 0))"`;
  return `<svg class="devsvg" viewBox="0 0 ${VW} ${VH}" width="${VW}" height="${VH}"
      style="overflow:visible;width:${(VW / 470 * 100).toFixed(1)}%;height:auto" xmlns="http://www.w3.org/2000/svg">
  <defs>
    ${[1, 2, 3, 4, 12].map(s => `<filter id="b${s}" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="${s / 2}"/></filter>`).join('')}
    <filter id="shade" x="0" y="0" width="100%" height="100%" color-interpolation-filters="sRGB">
      <feColorMatrix type="luminanceToAlpha"/>
      <feGaussianBlur stdDeviation="1.3" result="h"/>
      <feDiffuseLighting in="h" surfaceScale="15" diffuseConstant="1" lighting-color="#fff">
        <feDistantLight azimuth="235" elevation="55"/></feDiffuseLighting>
      <!-- flat (sin 55° = .82) -> .5 grey: the overlay keeps the flat colour -->
      <feComponentTransfer><feFuncR type="linear" slope=".61"/><feFuncG type="linear" slope=".61"/>
        <feFuncB type="linear" slope=".61"/></feComponentTransfer>
      <feComposite in2="SourceAlpha" operator="in"/>
    </filter>
    <filter id="shadow" x="-30%" y="-30%" width="160%" height="180%"><feGaussianBlur stdDeviation="9"/></filter>
    <filter id="ao" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="3"/></filter>
    <filter id="core" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="2"/></filter>
    <filter id="spread" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="8"/></filter>
    <filter id="halo" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="20"/></filter>
    <mask id="dev" maskUnits="userSpaceOnUse" x="0" y="0" width="${VW}" height="${VH}">${loop('#fff')}${rr(X, Y, W, H, R, 'fill="#fff"')}${nub('#fff')}${pwr('#fff')}</mask>
    <clipPath id="well">${well()}</clipPath>
    ${caps((x, y, i) => `<clipPath id="cap${i}">${rr(x, y, K, K, CR)}</clipPath>`)}
  </defs>
  <!-- light escaping around the device (behind it) -->
  ${lit.map(([c, i]) => `<g filter="url(#halo)" ${op(i, .7)}>${rr(kx(i) - 6, ky - 20, K + 12, K + 40, 40, `style="fill:${c}"`)}</g>`).join('')}
  <g filter="url(#shadow)" opacity=".25">${rr(X + 6, Y + 14, W - 12, H - 6, R, 'fill="#000"')}</g>
  <!-- flat colours -->
  ${rr(X, Y, W, H, R, `fill="${mix(body, '#000', .82)}"`)}
  ${rr(X + LX, Y + LY, W - 2 * LX, H - 2 * LY, TOPR, `fill="${body}"`)}
  ${loop(body)}
  ${nub(body, `stroke="${mix(body, '#000', .78)}" stroke-width=".7"`)}
  <g class="pwrbtn">${pwr(body, `stroke="${mix(body, '#000', .78)}" stroke-width=".7"`)}</g>
  <g clip-path="url(#well)" filter="url(#ao)" opacity=".3">${caps((x, y) => rr(x + 1, y + 4, K - 2, K - 1, CR, 'fill="#000"'))}</g>
  <!-- the light in the recess: a bright core along the keycap edge, the colour spreading over the floor -->
  <g clip-path="url(#well)">${lit.map(([c, i]) => `
    <g filter="url(#spread)" ${op(i, .95)}>${rr(kx(i) - 9, ky - 9, K + 18, K + 18, CR + 8, `style="fill:${c}"`)}</g>
    <g filter="url(#core)" ${op(i, 1)}>${rr(kx(i) - 2, ky - 2, K + 4, K + 4, CR + 2, `fill="none" style="stroke:${c}" stroke-width="5"`)}</g>
    <g filter="url(#core)" style="mix-blend-mode:plus-lighter;opacity:calc(.35 * var(--a${i}, 0))">${rr(kx(i) - 2, ky - 2, K + 4, K + 4, CR + 2, `fill="none" style="stroke:${c}" stroke-width="4"`)}</g>`).join('')}
  </g>
  ${caps((x, y) => rr(x, y, K, K, CR, `fill="${keycap}"`))}
  <!-- shading -->
  <g mask="url(#dev)" style="mix-blend-mode:overlay" opacity=".85"><g filter="url(#shade)">${rr(0, 0, VW, VH, 0, `fill="${g(.16)}"`)}${height}</g></g>
  <!-- the light on the keycap skirts -->
  ${lit.map(([c, i]) => `<g clip-path="url(#cap${i})"><g filter="url(#spread)" ${op(i, .55)}>
      ${rr(kx(i), ky, K, K, CR, `fill="none" style="stroke:${c}" stroke-width="10"`)}</g></g>`).join('')}
  ${labels ? labels.map(([name, text], i) => `<g class="klabel ${i === selected ? 'on' : ''}" text-anchor="middle">
    <text x="${kx(i) + K / 2}" y="${Y + H + 32}" class="kn">${name}</text>
    <text x="${kx(i) + K / 2}" y="${Y + H + 49}" class="kt">${text}</text></g>`).join('') : ''}
  <!-- hit areas + selection -->
  ${caps((x, y, i) => `<g class="hit" data-key="${i}">${rr(x, y, K, K, CR, 'fill="transparent"')}</g>${i === selected ?
    `<circle cx="${x + K / 2}" cy="${Y - 14}" r="4.5" fill="#fff" stroke="#0000002e" stroke-width="1"/>` : ''}`)}
</svg>`;
}

// lights: per key null (dark) or [r, g, b] as the LED gets it (0..255 per channel). Shown as the colour at
// full strength (largest channel 255) with an opacity from the largest channel: a dim LED is less light,
// not a darker colour. The LED value is linear light, the page blends in gamma-encoded colour, so the opacity
// is (m / 255)^(1 / 2.2): the brightness slider's 50 % looks half as bright here too.
function setDeviceLights(svg, lights) {
  lights.forEach((c, i) => {
    const m = c ? Math.max(...c) : 0;
    if (m) svg.style.setProperty(`--l${i}`, `rgb(${c.map(v => Math.round(v * 255 / m)).join(',')})`);
    svg.style.setProperty(`--a${i}`, Math.pow(m / 255, 1 / 2.2).toFixed(4));
  });
}
