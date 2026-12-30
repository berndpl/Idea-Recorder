// The Recorder's case for the showcase, drawn in CSS 3D.
//
// SPDX-License-Identifier: CC-BY-SA-4.0 (https://creativecommons.org/licenses/by-sa/4.0/). The starting point was "Waveshare
// ESP32-S3 ePaper 1.54 Case – Chaya2MQTT" by EyJunge1, CC BY-SA 4.0,
// https://makerworld.com/en/models/3505578-waveshare-esp32-s3-epaper-1-54-case-chaya2mqtt
// Changes: the owner of this project heavily modified that case ("clean-skin-print.scad" and the "free travel" concept: a new outer
// body, larger keys, a strap slot, microphone holes and a deeper back). The outline, screen window, keys and ports below were
// measured from those versions and redrawn as simple shapes. EyJunge1 has no part in this project and does not endorse it.
//
// Millimetres, seen from the front with the Recorder held in the Down orientation: x to the right, y down, z towards the viewer
// from the back face. Each form factor keeps the two keys on one side: Select (red) above Switch (yellow).
const CHARM_SIZE = 12.75 * 1.1;

export const FORMS = {
  // The latest revision: one clean rounded body with equal top and bottom edge rounds, larger keys, a strap eyelet and three
  // mic-direction holes. Source: models/261227/third-party-case-reference/clean-skin-print/clean-skin-print.scad.
  'clean-skin-print': {
    title: 'Clean skin · support-free print',
    stage: 'Prototype',
    width: 43.4, height: 51.8, depth: 16.26,
    corner: 9,
    seam: 8.25,
    fillet: 2.4,
    base: 2.4,                            // the rounded bottom edge, the same as the top
    window: { x: -14.0, y: -11.7, w: 28.0, h: 28.0, r: 2.13, depth: 1.21, chamfer: 0.81 },
    active: 27.6,
    // Select: Ø8.0 round; Switch: 10 × 7.6 stadium; both crown 1.6 out of the wall on the seam line.
    keys: { side: 'left', travel: 0.5, rise: 1.6, z: 8.25,
      select: { y: -14.4, along: 8.0, across: 8.0 }, switch: { y: -3.9, along: 10.0, across: 7.6 } },
    usb: { edge: 'top', x: 0, z: 10.1, w: 9.0, h: 3.6 },
    endMicZ: 12.4,
    speaker: { x: 0, y: 20.3, cols: 3, rows: 1, pitch: 3.4, d: 1.8 },
    // The eyelet: a side slot and a floor slot, joined inside by a curved channel. [x, y, z] of each opening. The cord is long
    // enough for the charm to hang below the case: the eyelet sits 13 mm above the bottom edge.
    strap: { a: [21.7, 12.5, 4.1], b: [18, 12.5, 0], slot: [5, 3], loop: 24, drop: 6.6, segments: 16, bead: 3.4, charm: CHARM_SIZE },
    pin: { edge: 'top', x: 9.3, z: 11, d: 2.8 },
  },
  'free-travel': {
    title: 'Free travel',
    stage: 'Concept, not print-ready',
    width: 43.4, height: 51.8, depth: 13.65,
    corner: 6.5,                          // outer corner radius
    seam: 5.65,                           // where the back shell meets the front
    fillet: 1.1,                          // the rounded top edge of the front shell
    window: { x: -15.5, y: -12.5, w: 30.5, h: 29.5, r: 1.4, depth: 1.6, chamfer: 0.6 },   // chamfer: 45° at the top edge
    active: 27.6,                         // the 200 × 200 e-paper area, square, centred in the window
    // Footprint where each cap leaves the case wall: along the side × across it (the case's depth). Select is round, Switch a pill.
    // Larger and closer together than the free-travel caps (6.4 round and 8.0 × 6.0 at y −14.4 and −3.9), by the owner's choice.
    keys: { side: 'left', travel: 0.5, rise: 1.8, z: 5.65,
      select: { y: -14.0, along: 7.4, across: 7.4 }, switch: { y: -4.3, along: 9.2, across: 6.8 } },
    usb: { edge: 'top', x: -0.5, z: 7.25, w: 8.4, h: 3.2 },
    // Not in the CAD yet: three sound holes over the speaker bay (x ±7.6, y 18.3 to 24.2) in the bezel below the screen.
    speaker: { x: 0, y: 21.1, cols: 3, rows: 1, pitch: 3.2, d: 2.0 },
    // Not in the CAD yet: a strap tunnel through the rounded bottom-right corner of the back shell, from the bottom edge to the
    // right side, with a short cord loop, a bead at its knot and a charm.
    strap: { a: [17.95, 25.29], b: [21.1, 22.15], z: 2.9, hole: 1.9, loop: 11, drop: 6.6, segments: 10, bead: 3.4, charm: CHARM_SIZE },
    pin: { edge: 'top', x: 9.75, z: 8.5, d: 1.0 },
  },
};

// Looks: case colours with a charm and bead that suit them. The keys stay red (Select) and yellow (Switch) on every look.
export const FINISHES = [
  // Two tones per case, taken from its charm. The first is the one worn at the start; bead: the stopper on the cord.
  // Glitter in the front shell, a dark back, and a plain disc on a black cord.
  { id: 'glitter', name: 'Purple Glitter', front: '#b98ac4', back: '#1f1b24', charm: 'disc', bead: '#1b1b1f', cord: '#2b2b31', glitter: true },
  { id: 'panda', name: 'Panda', front: '#f4f1ea', back: '#26262b', charm: 'panda', bead: '#1d1d20' },
  { id: 'strawberry', name: 'Strawberry Milk', front: '#f7a3b1', back: '#e0485c', charm: 'strawberry', bead: '#5cb447' },
  { id: 'cat', name: 'Ginger Cat', front: '#fbe1b8', back: '#f2952f', charm: 'cat', bead: '#ffadc0' },
  { id: 'moon', name: 'Full Moon', front: '#36424f', back: '#f3e6bd', charm: 'moon', bead: '#f3e6bd' },
  { id: 'mandarin', name: 'Mandarin & Leaf', front: '#f39a3e', back: '#4f8f45', charm: 'mandarin', bead: '#5cb447' },
];
export const KEY_COLORS = { select: '#e5675e', switch: '#f4d46a' };     // slightly pastel, matte

// Points around a rounded rectangle, clockwise on screen, each with the angle of the outward normal of the curve there.
// Detail: how many pieces a curve is cut into. Smooth shading hides the facets, so few are needed; every piece is an element the
// browser composites each frame, so fewer is faster. `low` for slow devices, `peek` for the Recorders at the edge of Style.
export const DETAIL = {
  high: { steps: 5, arc: 3, keySteps: 4, edge: 1, crown: 2 },
  low: { steps: 4, arc: 2, keySteps: 3, edge: 1, crown: 1 },
};

function outline(halfW, halfH, r, steps) {
  const pts = [];
  const corners = [[halfW - r, -halfH + r, -90], [halfW - r, halfH - r, 0], [-halfW + r, halfH - r, 90], [-halfW + r, -halfH + r, 180]];
  for (const [cx, cy, a0] of corners) {
    for (let i = 0; i <= steps; i++) {
      const a = (a0 + (90 * i) / steps) * Math.PI / 180;
      pts.push([cx + r * Math.cos(a), cy + r * Math.sin(a), a]);
    }
  }
  return pts;
}

// A wall of quads between two rings of the same outline: inset i0 at z0 and inset i1 at z1. `inward` turns the faces to the centre.
// Smooth shading: each quad keeps the normals at its four corners (left-top, right-top, left-bottom, right-bottom of
// the element), from the curve around the outline and from `tilt0` and `tilt1`, the lean of the surface at z0 and z1 (0
// upright, π/2 facing up); shade() lights it with a gradient between them, so a curve shows no facets.
function band(el, form, mm, { i0, i1, z0, z1, cls, halfW, halfH, r, inward = false, ox = 0, oy = 0, tilt0, tilt1, steps = DETAIL.high.steps }) {
  const ring0 = outline(halfW - i0, halfH - i0, Math.max(0.2, r - i0), steps);
  const ring1 = outline(halfW - i1, halfH - i1, Math.max(0.2, r - i1), steps);
  const faces = [];
  for (let k = 0; k < ring0.length; k++) {
    const n = (k + 1) % ring0.length;
    const a = ring0[k], b = ring0[n], c = ring1[k], d = ring1[n];
    const mx = (a[0] + b[0] + c[0] + d[0]) / 4 + ox, my = (a[1] + b[1] + c[1] + d[1]) / 4 + oy;
    const len = Math.max(Math.hypot(b[0] - a[0], b[1] - a[1]), Math.hypot(d[0] - c[0], d[1] - c[1]));
    if (len < 0.01) continue;
    const theta = Math.atan2(b[1] - a[1], b[0] - a[0]);
    const run = i1 - i0, rise = z1 - z0;
    const slant = Math.hypot(run, rise);
    const tilt = Math.atan2(run, rise);          // 0: upright, towards 90°: lying flat, leaning inward
    const f = document.createElement('i');
    f.className = 'face ' + cls;
    // Adjacent rings have different circumferences. Cover the longer edge and one antialiasing pixel.
    const fw = len * mm + 0.9;
    const fh = slant * mm + 0.85;
    f.style.width = `${fw}px`;
    f.style.height = `${fh}px`;
    f.style.left = `${-fw / 2}px`;
    f.style.top = `${-fh / 2}px`;
    // Stand the quad on the outline, then lean it; outward normal (sin θ, −cos θ) before the lean.
    const lean = 90 - tilt * 180 / Math.PI;
    f.style.transform = `translate3d(${mx * mm}px, ${my * mm}px, ${((z0 + z1) / 2) * mm}px) rotateZ(${theta}rad) rotateX(${lean}deg)` +
      (inward ? ' rotateY(180deg)' : '');
    const nz = Math.sin(tilt) * (inward ? -1 : 1);
    const nxy = Math.cos(tilt) * (inward ? -1 : 1);
    f.normal = [Math.sin(theta) * nxy, -Math.cos(theta) * nxy, nz];
    // Corner normals. The element's x runs from a to b (b to a when turned inward), its y from z0 to z1.
    const at = (phi, t) => [Math.cos(phi) * Math.cos(t) * (inward ? -1 : 1), Math.sin(phi) * Math.cos(t) * (inward ? -1 : 1), Math.sin(t) * (inward ? -1 : 1)];
    const t0 = tilt0 ?? tilt, t1 = tilt1 ?? tilt;
    const [L, R] = inward ? [b[2], a[2]] : [a[2], b[2]];
    f.corners = [at(L, t0), at(R, t0), at(L, t1), at(R, t1)];
    f.faceWidth = fw;
    f.faceHeight = fh;
    el.appendChild(f);
    faces.push(f);
  }
  return faces;
}

// Bands through a list of rings [inset, z], with the lean at each ring the mean of the bands on either side, so they blend.
function stack(el, form, mm, rings, opts) {
  const lean = [];
  for (let i = 0; i + 1 < rings.length; i++) lean.push(Math.atan2(rings[i + 1][0] - rings[i][0], rings[i + 1][1] - rings[i][1]));
  const at = (i) => (i === 0 ? lean[0] : i === lean.length ? lean.at(-1) : (lean[i - 1] + lean[i]) / 2);
  const faces = [];
  for (let i = 0; i < lean.length; i++) {
    const [i0, z0] = rings[i], [i1, z1] = rings[i + 1];
    faces.push(...band(el, form, mm, { ...opts, i0, i1, z0, z1, tilt0: at(i), tilt1: at(i + 1) }));
  }
  return faces;
}

function flat(el, cls, w, h, x, y, z, html = '') {
  const f = document.createElement('div');
  f.className = cls;
  f.style.width = `${w}px`;
  f.style.height = `${h}px`;
  f.style.transform = `translate3d(${x - w / 2}px, ${y - h / 2}px, ${z}px)`;
  f.innerHTML = html;
  el.appendChild(f);
  return f;
}

function roundedRectPath(x, y, w, h, r) {
  return `M${x + r},${y}H${x + w - r}A${r},${r} 0 0 1 ${x + w},${y + r}V${y + h - r}A${r},${r} 0 0 1 ${x + w - r},${y + h}H${x + r}` +
    `A${r},${r} 0 0 1 ${x},${y + h - r}V${y + r}A${r},${r} 0 0 1 ${x + r},${y}Z`;
}

// Glitter: tiny specks at fixed pseudo-random places in a 6 mm tile.
function specks() {
  let seed = 7, out = '';
  const next = () => ((seed = (seed * 16807) % 2147483647) / 2147483647);
  for (let i = 0; i < 34; i++) {
    const tint = ['#ffffff', '#ffe6ff', '#d8f0ff', '#fff4c8'][i % 4];
    out += `<circle cx="${(next() * 6).toFixed(2)}" cy="${(next() * 6).toFixed(2)}" r="${(0.04 + next() * 0.07).toFixed(3)}" fill="${tint}" opacity="${(0.35 + next() * 0.65).toFixed(2)}"/>`;
  }
  return out;
}

function speakerHoles(g) {
  if (!g) return '';
  let out = '';
  for (let r = 0; r < g.rows; r++) {
    // Rows alternate by half a pitch, so the grille reads as a honeycomb.
    const cols = g.cols - (r % 2);
    for (let c = 0; c < cols; c++) {
      const x = g.x + (c - (cols - 1) / 2) * g.pitch, y = g.y + (r - (g.rows - 1) / 2) * g.pitch * 0.87;
      // The far wall catches the light below, the near wall's shadow covers the rest: a lit crescent, not a black dot.
      out += `<circle class="hole-lit" cx="${x.toFixed(2)}" cy="${y.toFixed(2)}" r="${g.d / 2}"/>`;
      out += `<circle class="hole" cx="${x.toFixed(2)}" cy="${(y - g.d * 0.09).toFixed(2)}" r="${(g.d / 2) * 0.86}"/>`;
    }
  }
  return out;
}

// Builds the case into `root` (an element with transform-style: preserve-3d). Returns the parts the showcase animates.
let caseNumber = 0;
export function buildCase(root, formId, mm, quality = 'high') {
  const id = ++caseNumber;
  const form = FORMS[formId];
  const detail = DETAIL[quality] || DETAIL.high;
  root.innerHTML = '';
  const W = form.width, H = form.height, D = form.depth, hw = W / 2, hh = H / 2, R = form.corner, F = form.fillet;
  const body = document.createElement('div');
  body.className = 'body';
  body.style.transform = `translateZ(${-D / 2 * mm}px)`;
  root.appendChild(body);
  const faces = [];

  // Overhead previews only translate and turn in their own plane. Their rim can be one rounded surface.
  if (quality === 'peek') {
    const rim = flat(body, 'preview-rim', W * mm, H * mm, 0, 0, (D - 1.3) * mm);
    rim.style.borderRadius = `${R * mm}px`;
    for (const role of ['select', 'switch']) {
      const key = form.keys[role];
      flat(body, `preview-key key-${role}`, 2 * form.keys.rise * mm, key.along * mm, -hw * mm, key.y * mm, form.keys.z * mm);
    }
  } else {
    // Back face, then the back shell, the seam, the front shell and its rounded top edge.
    const Fb = form.base || 0.6;
    const svgBack = `<svg viewBox="${-hw} ${-hh} ${W} ${H}" width="100%" height="100%"><path class="fill-back" d="${roundedRectPath(-hw + Fb, -hh + Fb, W - 2 * Fb, H - 2 * Fb, R - Fb)}"/></svg>`;
    const rear = flat(body, 'plate back-plate', W * mm, H * mm, 0, 0, 0, svgBack);
    rear.style.transform += ' rotateY(180deg)';
    const arc = detail.arc;
    const shell = { steps: detail.steps, halfW: hw, halfH: hh, r: R };
    const back = [];
    if (form.base) for (let k = 0; k <= arc; k++) { const a = (k / arc) * Math.PI / 2; back.push([Fb * (1 - Math.sin(a)), Fb - Fb * Math.cos(a)]); }
    else back.push([Fb, 0]);
    back.push([0, form.seam - 0.15]);
    faces.push(...stack(body, form, mm, back, { ...shell, cls: 'back' }));
    faces.push(...band(body, form, mm, { i0: 0.02, i1: 0.02, z0: form.seam - 0.15, z1: form.seam + 0.15, cls: 'seam', ...shell }));
    const front = [[0, form.seam + 0.15]];
    for (let k = 0; k <= arc; k++) { const a = (k / arc) * Math.PI / 2; front.push([F * (1 - Math.cos(a)), D - F + F * Math.sin(a)]); }
    faces.push(...stack(body, form, mm, front, { ...shell, cls: 'front' }));
  }

  // The top face with the window cut out, as wide as the chamfer's top edge.
  const w = form.window, ch = w.chamfer || 0;
  const hole = roundedRectPath(w.x - ch, w.y - ch, w.w + 2 * ch, w.h + 2 * ch, w.r + ch);
  // Extend the flat face half a pixel under the last ring to close raster seams.
  const inset = F - 0.55 / mm;
  const surface = roundedRectPath(-hw + inset, -hh + inset, W - 2 * inset, H - 2 * inset, R - inset) + ' ' + hole;
  const top = `<svg viewBox="${-hw} ${-hh} ${W} ${H}" width="100%" height="100%">
    <defs><linearGradient id="sheen-${id}" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#fff" stop-opacity=".22"/><stop offset=".55" stop-color="#fff" stop-opacity="0"/>
      <stop offset="1" stop-color="#000" stop-opacity=".10"/></linearGradient>
      <pattern id="grain-${id}" width="0.42" height="0.42" patternUnits="userSpaceOnUse" patternTransform="rotate(35)">
        <rect width=".42" height=".15" fill="#fff" opacity=".045"/>
        <rect y=".18" width=".42" height=".12" fill="#351c10" opacity=".035"/>
      </pattern>
      <pattern id="specks-${id}" width="6" height="6" patternUnits="userSpaceOnUse">${specks()}</pattern></defs>
    <path class="fill-front" fill-rule="evenodd" d="${surface}"/>
    <path fill="url(#sheen-${id})" fill-rule="evenodd" d="${surface}"/>
    <path fill="url(#grain-${id})" fill-rule="evenodd" d="${surface}"/>
    <path class="glitter" fill="url(#specks-${id})" fill-rule="evenodd" d="${surface}"/>
    ${speakerHoles(form.speaker)}
  </svg>`;
  const plate = flat(body, 'plate top-plate', W * mm, H * mm, 0, 0, D * mm, top);

  // The window's walls, down to the glass, below a 45° chamfer.
  const glassZ = D - w.depth;
  const wall = { steps: detail.steps, cls: 'front bezel', halfW: w.w / 2, halfH: w.h / 2, r: w.r, inward: true, ox: w.x + w.w / 2, oy: w.y + w.h / 2 };
  if (quality !== 'peek') faces.push(...band(body, form, mm, { ...wall, i0: 0, i1: 0, z0: glassZ, z1: D - ch }));
  if (ch && quality !== 'peek') faces.push(...band(body, form, mm, { ...wall, cls: 'front chamfer', i0: 0, i1: -ch, z0: D - ch, z1: D }));

  // The glass and the e-paper behind it.
  const glass = flat(body, 'glass', w.w * mm, w.h * mm, (w.x + w.w / 2) * mm, (w.y + w.h / 2) * mm, glassZ * mm);
  glass.style.borderRadius = `${w.r * mm}px`;
  const paper = document.createElement('canvas');
  paper.width = 200, paper.height = 200;
  paper.className = 'paper';
  paper.style.width = paper.style.height = `${form.active * mm}px`;
  glass.appendChild(paper);

  if (quality === 'peek') {
    glass.classList.add('preview-glass');
    return { paper };
  }

  // Ports on the top edge: USB-C and the small hole beside it.
  const edgeY = -hh - 0.04;
  const usb = flat(body, 'port usb', form.usb.w * mm, form.usb.h * mm, form.usb.x * mm, edgeY * mm, form.usb.z * mm);
  usb.style.transform += ' rotateX(90deg)';
  usb.style.borderRadius = `${form.usb.h / 2 * mm}px`;
  const pin = flat(body, 'port pin', form.pin.d * mm, form.pin.d * mm, form.pin.x * mm, edgeY * mm, form.pin.z * mm);
  pin.style.transform += ' rotateX(90deg)';

  if (form.endMicZ) {
    const { cols, pitch, d } = form.speaker;
    for (let i = 0; i < cols; i++) {
      const x = (i - (cols - 1) / 2) * pitch;
      const mic = flat(body, 'port pin', d * mm, d * mm, x * mm, -edgeY * mm, form.endMicZ * mm);
      mic.style.transform += ' rotateX(-90deg)';
    }
  }

  // The strap's two openings: slots on the side wall and the floor, or holes on the rounded corner.
  if (form.strap?.slot) {
    const [len, wide] = form.strap.slot;
    for (const [x, y, z] of [form.strap.a, form.strap.b]) {
      const floor = z < 0.01;
      const slot = flat(body, 'port strap-hole', (floor ? wide : len) * mm, (floor ? len : wide) * mm, (floor ? x : hw + 0.04) * mm, y * mm,
        (floor ? -0.04 : z) * mm);
      slot.style.transform += floor ? ' rotateY(180deg)' : ' rotateY(90deg) rotateZ(90deg)';
      slot.style.borderRadius = `${wide / 2 * mm}px`;
    }
  } else if (form.strap) {
    const cx = hw - R, cy = hh - R;
    for (const [x, y] of [form.strap.a, form.strap.b]) {
      const angle = Math.atan2(y - cy, x - cx);
      const hole = flat(body, 'port strap-hole', form.strap.hole * mm, form.strap.hole * mm, (x + Math.cos(angle) * 0.05) * mm, (y + Math.sin(angle) * 0.05) * mm, form.strap.z * mm);
      hole.style.transform += ` rotateZ(${angle + Math.PI / 2}rad) rotateX(90deg)`;
      hole.style.borderRadius = '50%';
    }
  }

  // The two keys on the left side, as in the CAD: each keycap stands in an opening 0.25 mm larger all round, its side wall
  // flush with the case, then a 0.3 mm edge round and a domed crown on top. Solid: closed bands around the footprint, lit like
  // the case. Built in the key's own frame (x across the case's depth, y along the side, z out of the side).
  const keys = {};
  const k = form.keys;
  const GAP = 0.25, EDGE = 0.3;
  const turn = ([x, y, z]) => [-z, y, x]; // key frame to case frame
  function toCase(face) {
    face.normal = turn(face.normal);
    face.corners = face.corners.map(turn);
    return face;
  }
  for (const role of ['select', 'switch']) {
    const key = document.createElement('div');
    key.className = `key key-${role}`;
    const spec = k[role];
    key.style.transform = `translate3d(${-hw * mm}px, ${spec.y * mm}px, ${k.z * mm}px) rotateY(-90deg)`;
    const halfW = spec.across / 2, halfH = spec.along / 2, r = Math.min(halfW, halfH);
    // The cut-out: the dark clearance around the keycap, crisp at the opening's edge.
    const hole = document.createElement('i');
    hole.className = 'hole';
    hole.style.width = `${(spec.across + 2 * GAP) * mm}px`;
    hole.style.height = `${(spec.along + 2 * GAP) * mm}px`;
    key.appendChild(hole);
    const cap = document.createElement('div');
    cap.className = 'cap';
    const shape = { halfW, halfH, r, cls: 'keycap', steps: detail.keySteps };
    const rings = [[0, -0.6], [0, 0]];                // [inset, height]: the wall, from inside the opening to the case's side
    for (let i = 1; i <= detail.edge; i++) {         // the edge round
      const a = (Math.PI / 2) * (i / detail.edge);
      rings.push([EDGE * (1 - Math.cos(a)), EDGE * Math.sin(a)]);
    }
    // The crown: a spherical cap from the edge round to the full rise.
    const crown = k.rise - EDGE, base = Math.min(halfW, halfH) - EDGE;
    const R = (base * base + crown * crown) / (2 * crown);
    for (let i = 1; i <= detail.crown; i++) {
      const t = crown * (i / detail.crown);
      const inset = EDGE + base - Math.sqrt(Math.max(0, R * R - (R - crown + t) ** 2));
      rings.push([i === detail.crown ? Math.min(halfW, halfH) - 0.2 : inset, EDGE + t]);
    }
    faces.push(...stack(cap, form, mm, rings, shape).map(toCase));
    for (let i = 0; i + 1 < rings.length; i++) {
      const [i0, z0] = rings[i], [i1, z1] = rings[i + 1];
      // A solid core just inside the shell, in the key's colour, so the fine seams between its pieces show no background.
      const core = document.createElement('i');
      core.className = 'core';
      const inset = Math.max(i0, i1) + 0.12;
      core.style.width = `${Math.max(0.2, spec.across - 2 * inset) * mm}px`;
      core.style.height = `${Math.max(0.2, spec.along - 2 * inset) * mm}px`;
      core.style.transform = `translate(-50%, -50%) translateZ(${((z0 + z1) / 2) * mm}px)`;
      cap.appendChild(core);
    }
    key.appendChild(cap);
    body.appendChild(key);
    keys[role] = key;
  }

  return { form, faces, keys, paper, glass, plate, body, root };
}

// ---------------------------------------------------------------- light
// The light on a surface as a veil over its colour: white where it faces the light, dark where it turns away.
const tone = (d) => (d > 0.55 ? `rgba(255,255,255,${((d - 0.55) * 0.35).toFixed(3)})` : `rgba(0,0,0,${Math.min(0.62, (0.55 - d) * 0.5).toFixed(3)})`);
const LIGHT = (() => { const v = [-0.45, -0.7, 0.75]; const n = Math.hypot(...v); return v.map((x) => x / n); })();
export function rotate(v, rx, ry, rz) {   // the CSS order rotateX · rotateY · rotateZ, applied to v
  let [x, y, z] = v;
  [x, y] = [x * Math.cos(rz) - y * Math.sin(rz), x * Math.sin(rz) + y * Math.cos(rz)];
  [x, z] = [x * Math.cos(ry) + z * Math.sin(ry), -x * Math.sin(ry) + z * Math.cos(ry)];
  [y, z] = [y * Math.cos(rx) - z * Math.sin(rx), y * Math.sin(rx) + z * Math.cos(rx)];
  return [x, y, z];
}
// Shades the case for a pose (radians): each face by its angle to the light, the screen's sheen, the glitter.
export function shade(parts, rx, ry, rz) {
  // Project the fixed room light into case coordinates once for all the faces.
  const along = rotate([1, 0, 0], rx, ry, rz);
  const down = rotate([0, 1, 0], rx, ry, rz);
  const top = rotate([0, 0, 1], rx, ry, rz);
  const [lx, ly, lz] = [along, down, top].map(axis => axis[0] * LIGHT[0] + axis[1] * LIGHT[1] + axis[2] * LIGHT[2]);
  const diffuse = ([x, y, z]) => x * lx + y * ly + z * lz;
  for (const f of parts.faces) {
    const [x, y, z] = f.normal;
    if (x * along[2] + y * down[2] + z * top[2] < -0.22) continue;
    const d = f.corners.map(diffuse);
    const w = f.faceWidth, h = f.faceHeight;
    const mid = (d[0] + d[1] + d[2] + d[3]) / 4;
    const gx = ((d[1] + d[3]) - (d[0] + d[2])) / 2 / w, gy = ((d[2] + d[3]) - (d[0] + d[1])) / 2 / h;
    const angle = Math.atan2(gx, -gy);                // CSS: 0 points up, 90° right
    const length = Math.abs(w * Math.sin(angle)) + Math.abs(h * Math.cos(angle));
    const half = (Math.hypot(gx, gy) * length) / 2;
    f.style.backgroundImage = half < 0.005
      ? `linear-gradient(${tone(mid)}, ${tone(mid)})`
      : `linear-gradient(${angle.toFixed(2)}rad, ${tone(mid - half)}, ${tone(mid + half)})`;
  }
  parts.plate.style.filter = `brightness(${(0.88 + 0.19 * lz).toFixed(2)})`;
  // Where the light's reflection would sit on the screen: the matte e-paper shows it as a soft, wide sheen.
  const half = [LIGHT[0], LIGHT[1], LIGHT[2] + 1].map((x) => x / Math.hypot(LIGHT[0], LIGHT[1], LIGHT[2] + 1));
  const n = top;
  const spec = Math.max(0, n[0] * half[0] + n[1] * half[1] + n[2] * half[2]);
  const sx = 50 - 120 * (half[0] * along[0] + half[1] * along[1] + half[2] * along[2]) / Math.max(0.3, spec);
  const sy = 50 - 120 * (half[0] * down[0] + half[1] * down[1] + half[2] * down[2]) / Math.max(0.3, spec);
  parts.glass.style.setProperty('--sx', `${Math.max(-40, Math.min(140, sx)).toFixed(1)}%`);
  parts.glass.style.setProperty('--sy', `${Math.max(-40, Math.min(140, sy)).toFixed(1)}%`);
  parts.glass.style.setProperty('--spec', (0.05 + 0.13 * spec ** 6).toFixed(3));
  if (!parts.root.classList.contains('sparkle')) return;
  // Glitter catches the light in turn as the case moves.
  parts.root.style.setProperty('--twinkle-x', `${(rx * 37 + rz * 23).toFixed(1)}px`);
  parts.root.style.setProperty('--twinkle-y', `${(ry * 41 - rz * 17).toFixed(1)}px`);
}

// A look on one case: its colours, translucency and glitter, set on the case's own element.
export function dress(el, f) {
  el.style.setProperty('--front', f.front);
  el.style.setProperty('--back', f.back);
  el.style.setProperty('--alpha', String(f.alpha ?? 1));
  el.classList.toggle('translucent', (f.alpha ?? 1) < 1);
  el.classList.toggle('sparkle', !!f.sparkle);
}
