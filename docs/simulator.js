// The simulator: the Recorder in one pose, to try its two keys. It turns a little when dragged and springs back, and a tap on the
// charm brings the next look. No tour and no story; those belong to the landing page (showcase.js). Both play the same recorded answers of the Recorder's own software (recorder.js).
import { FORMS, FINISHES, KEY_COLORS } from './case.js';
import { Model } from './model.js';
import { Strap } from './strap.js';
import { Screen, Sounds, Player, labelsFor, labelRows, KEYMAP, HOLD } from './recorder.js';

const $ = (id) => document.getElementById(id);
const stage = $('stage');
// The size of the case and where its cord goes through: a straight slot across the lower right edge, as in the printable design.
const CASE = FORMS['clean-skin-print'];
const FORM = { ...CASE, strap: { ...CASE.strap, a: [23, 12.5, 4.1], b: [18.9, 12.5, 0] } };
const KEY = { select: [-23.2, -14.4, 8.65], switch: [-23.2, -3.9, 8.65] };       // the top of each key, for the labels
const PERSPECTIVE = 1700, EYE = [0.5, 0.4];          // also the stage's in CSS, for the parts of the cord that catch taps
const POSE = { rx: -8, ry: 26, rz: -3 };            // degrees; the landing page's "hand" pose
const narrow = matchMedia('(max-width: 700px)');     // the labels are below the Recorder; the same width as in simulator.css
const rad = (d) => (d * Math.PI) / 180;

let statusTimer = 0;
function status(text, ms = 2600) {
  clearTimeout(statusTimer);
  $('status').classList.remove('hint');
  $('status').textContent = text;
  if (ms) statusTimer = setTimeout(() => { $('status').textContent = ''; }, ms);
}

const get = (url, as) => fetch(url).then((r) => (r.ok ? r[as]() : null)).catch(() => null);
const [graph, file] = await Promise.all([get('recorded/explore.json', 'json'), get('model/case.bin', 'arrayBuffer')]);
if (!graph || !file) {
  status('The simulator could not load. Reload the page to try again.', 0);
  throw new Error('recorded/explore.json or model/case.bin did not load');
}

// ---------------------------------------------------------------- the Recorder
document.documentElement.style.setProperty('--hold', `${HOLD}ms`);
document.documentElement.style.setProperty('--select', KEY_COLORS.select);
document.documentElement.style.setProperty('--switch', KEY_COLORS.switch);
const screen = new Screen();
screen.attach(Object.assign(document.createElement('canvas'), { width: 200, height: 200 }));
let model;
try {
  model = new Model($('model'), $('shadow'), file, KEY_COLORS, () => wake());
} catch (error) {
  status('This browser cannot show the 3D model. A newer one can.', 0);
  throw error;
}
model.dress(FINISHES[0], false);
const sounds = new Sounds(() => status('Playing the recording · invented notes have no voice'));
const strap = new Strap($('world'));
let look = 0;                                        // in FINISHES
strap.dress(FINISHES[look]);
// The page behind it takes a little of the case's two colours, see simulator.css. A nearly black one would only look like dirt there.
const pale = (hex) => ([1, 3, 5].every((i) => parseInt(hex.slice(i, i + 2), 16) < 90) ? '#8f93a3' : hex);
const tint = (colors) => { for (const side of ['front', 'back']) document.documentElement.style.setProperty(`--${side}`, pale(colors[side])); };
tint(FINISHES[look]);
let y = 0;
const drag = { id: null, rx: 0, ry: 0, vx: 0, vy: 0, x: 0, y: 0, last: 0 };     // degrees away from the pose, and degrees per ms
const away = { far: 0, rz: 0 };                      // the same for the opening: px behind the page, and degrees

function build() {
  const w = stage.clientWidth, h = stage.clientHeight, f = FORM;
  // From the case's top edge to the charm's bottom, in mm; the whole of it sits in the middle of the stage. The charm hangs beside
  // the case, its bottom about 19 mm below the case's edge in this pose.
  const hang = f.height / 2 + 19;
  const tall = f.height / 2 + hang;
  const mm = Math.min((h - (narrow.matches ? 130 : 32)) / tall, (w * (narrow.matches ? 0.76 : 0.36)) / f.width, 13);
  y = ((f.height / 2 - hang) / 2) * mm;
  Object.assign(drag, { id: null, rx: 0, ry: 0, vx: 0, vy: 0 });
  const coming = { ...away };                          // measured as it stands in the end, also when the window changes during the opening
  away.far = away.rz = 0;
  const lift = narrow.matches ? 50 : 0;                // the world's place in simulator.css
  model.resize({ page: [document.body.clientWidth, document.body.offsetHeight], left: stage.offsetLeft, top: stage.offsetTop, mm, middle: [w / 2, h / 2 - lift], eye: [w * EYE[0], h * EYE[1]], far: PERSPECTIVE });
  turn();
  strap.build(f, mm);
  // The part of the stage that catches a drag or a press: around the case, so that a phone can still scroll beside it.
  const corners = [-1, 1].flatMap((a) => [-1, 1].flatMap((b) => [0, f.depth].map((z) => model.project([a * f.width / 2, b * f.height / 2, z]))));
  const [left, top, right, bottom] = [Math.min, Math.max].flatMap((most) => [0, 1].map((i) => most(...corners.map((c) => c[i]))));
  Object.assign($('grip').style, { left: `${left - 16}px`, top: `${top - 8}px`, width: `${right - left + 32}px`, height: `${bottom - top + 16}px` });
  placeLabels();
  Object.assign(away, coming);
  turn();
  wake();
}

// The pose, with what a drag adds to it.
function turn() {
  const rx = POSE.rx + drag.rx, ry = POSE.ry + drag.ry;
  model.pose({ rx: rad(rx), ry: rad(ry), rz: rad(POSE.rz + away.rz), ty: y, tz: away.far });
  // The labels point at the keys of the pose, so they step aside until it is back.
  stage.classList.toggle('turned', Math.abs(drag.rx) + Math.abs(drag.ry) + Math.abs(away.rz) - away.far > 0.6);
}

// Beside the Recorder each label ends at one line, with a leader to its key. It always comes back to the same pose, so once per
// size is enough.
function placeLabels() {
  $('leaders').innerHTML = '';
  if (narrow.matches) return;
  const edge = Math.min(...[-1, 1].map((k) => model.project([-FORM.width / 2, (k * FORM.height) / 2, 0])[0]));
  let svg = '';
  for (const role of ['select', 'switch']) {
    const [kx, y] = model.project(KEY[role]), x = kx - 12;
    const right = edge - 66, middle = Math.max($(`label-${role}`).offsetHeight / 2, y + (role === 'select' ? -34 : 34));      // never up into the header
    $(`label-${role}`).style.right = `${stage.clientWidth - right}px`;
    $(`label-${role}`).style.top = `${middle}px`;
    svg += `<g data-role="${role}"><path d="M${right + 4},${middle} h12 L${x},${y}"/><circle cx="${x}" cy="${y}" r="3.5"/></g>`;
  }
  $('leaders').innerHTML = svg;
  leaders();
}
const leaders = () => {
  for (const g of $('leaders').children) g.style.opacity = $(`label-${g.dataset.role}`).classList.contains('empty') ? 0 : 1;
};

// ---------------------------------------------------------------- the keys
function showLabels(where) {
  const l = labelsFor(where);
  for (const role of ['select', 'switch']) {
    const el = $(`label-${role}`), name = role === 'select' ? 'Select' : 'Switch';
    el.firstElementChild.innerHTML = labelRows(l[role]);
    el.classList.toggle('empty', !l[role].length);
    el.setAttribute('aria-label', [name, ...l[role].map(([g, what]) => `${g}: ${what}`)].join(', '));
  }
  leaders();
}
const player = new Player(graph, screen, sounds, {
  // The gesture that was made lights up its row for a moment.
  gesture(role, kind) {
    wake();                           // a hold answers while the key is still down, when nothing may be moving
    $(`label-${role}`).classList.remove('charging');
    const mark = $(`label-${role}`).querySelector(`.g.${kind}`)?.parentElement;
    for (const el of mark ? [mark, mark.nextElementSibling] : []) {
      el.classList.add('on');
      setTimeout(() => el.classList.remove('on'), 900);
    }
  },
  beyond: () => status('This path is not recorded · back to Home'),
  held: showLabels,
  state: (state) => showLabels(state.where),
});
function hand(role, down) {
  if (player.keys[role].down === down) return;
  if (down && $('status').classList.contains('hint')) status('', 0);      // understood
  model.keys[role].down = down;
  $(`label-${role}`).classList.toggle('down', down);
  // The long dash fills up until the hold counts. While Select records as it is held, Switch marks at once instead.
  $(`label-${role}`).classList.toggle('charging', down && !player.edge?.held);
  player.hand(role, down);
  wake();
}
// A tap on the screen: many expect it to answer. The note names the two buttons, and both give a nudge to show where they are.
let nudges = [];
function noTouch() {
  status('', 0);
  void $('status').offsetWidth;                       // so that another tap flashes again
  $('status').innerHTML = 'It has an e-paper display, not a touchscreen. Try its two buttons: <b class="select">Select</b> and <b class="switch">Switch</b>.';
  $('status').classList.add('hint');
  statusTimer = setTimeout(() => status('', 0), 7000);
  nudges.forEach(clearTimeout);
  nudges = ['select', 'switch'].flatMap((role, i) => [[true, 250], [false, 480]].map(([down, at]) => setTimeout(() => {
    if (player.keys[role].down) return;                // it is really held: leave it alone
    model.keys[role].down = down;
    $(`label-${role}`).classList.toggle('nudge', down);
    wake();
  }, at + i * 380)));
}
function letGo() {
  for (const role of ['select', 'switch']) hand(role, false);
  pressed = null;
}
// A label is held like its key for as long as the finger stays.
function holdable(el, role) {
  el.addEventListener('pointerdown', (e) => {
    if (!e.isPrimary && e.pointerType === 'mouse' || e.button !== 0) return;
    el.setPointerCapture(e.pointerId);
    hand(role, true);
  });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) el.addEventListener(type, () => hand(role, false));
}
for (const role of ['select', 'switch']) {
  const label = $(`label-${role}`);
  holdable(label, role);
  label.addEventListener('contextmenu', (e) => e.preventDefault());      // a long press is a hold here
}
// ↑ and ↓ from anywhere; Space and Enter on a label.
const roleOf = (e) => KEYMAP[e.code] || (['Space', 'Enter'].includes(e.code) && e.target.closest?.('.label')?.dataset.role);
addEventListener('keydown', (e) => {
  const role = roleOf(e);
  if (!role || e.metaKey || e.ctrlKey || e.altKey) return;
  e.preventDefault();
  if (!e.repeat) hand(role, true);
});
addEventListener('keyup', (e) => { const role = roleOf(e); if (role) { e.preventDefault(); hand(role, false); } });
addEventListener('blur', letGo);                      // the key's release would go to another window

// Dragging the case turns it, within limits; let go, it springs back with a small overshoot. The same feel as on the landing page.
const still = matchMedia('(prefers-reduced-motion: reduce)');
const limit = (v, most) => Math.max(-most, Math.min(most, v));
const device = $('grip');
const under = (e, slack) => { const s = stage.getBoundingClientRect(); return model.pick(e.clientX - s.left, e.clientY - s.top, slack); };
let pressed = null;                                  // the key on the case that is held, and by which pointer
device.addEventListener('pointerdown', (e) => {
  if (!e.isPrimary || e.button !== 0) return;
  const part = under(e, e.pointerType === 'mouse' ? 0 : 12);
  wake();                                            // looking took the picture's place
  if (!part) return;
  if (part === 'select' || part === 'switch') {
    pressed = { id: e.pointerId, role: part };
    device.setPointerCapture(e.pointerId);
    hand(part, true);
    return;
  }
  Object.assign(drag, { id: e.pointerId, x: e.clientX, y: e.clientY, vx: 0, vy: 0, last: performance.now(), tap: part === 'screen' && [e.clientX, e.clientY] });
  device.setPointerCapture(e.pointerId);
  wake();
});
device.addEventListener('pointermove', (e) => {
  if (drag.id !== e.pointerId) return;
  if (drag.tap && Math.hypot(e.clientX - drag.tap[0], e.clientY - drag.tap[1]) > 8) drag.tap = null;       // a drag after all
  const now = performance.now(), ms = Math.max(1, now - drag.last), { rx, ry } = drag;
  drag.ry = limit(ry + (e.clientX - drag.x) * 0.4, 150);
  drag.rx = limit(rx - (e.clientY - drag.y) * 0.3, 50);
  const blend = 1 - Math.exp(-ms / 35);
  drag.vx += ((drag.rx - rx) / ms - drag.vx) * blend;
  drag.vy += ((drag.ry - ry) / ms - drag.vy) * blend;
  Object.assign(drag, { x: e.clientX, y: e.clientY, last: now });
});
for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
  device.addEventListener(type, (e) => {
    if (pressed?.id === e.pointerId) hand(pressed.role, false), pressed = null;
    if (drag.id !== e.pointerId) return;
    if (drag.tap && type === 'pointerup') noTouch();
    const momentum = Math.exp(-(performance.now() - drag.last) / 45);
    Object.assign(drag, { id: null, vx: limit(drag.vx * momentum, 0.35), vy: limit(drag.vy * momentum, 0.35) });
    wake();
  });
}
// The opening: it stands some way off, looking aside. As you come closer it notices you, turns to face you, a little too far, and
// settles, with a small nod and the charm swinging along. It also shows, without words, that it can be turned.
const REVEAL = { ms: 3000, ry: -128, rx: 13, rz: 7, far: -760 };
let reveal = still.matches ? REVEAL.ms : 0;
const ease = (from, to) => { const t = limit((reveal - from) / (to - from) * 2 - 1, 1) / 2 + 0.5; return t < 0.5 ? 4 * t ** 3 : 1 - (2 - 2 * t) ** 3 / 2; };
function appear(ms) {
  if (drag.id !== null) reveal = REVEAL.ms;           // whoever takes hold of it goes on from here
  if (reveal >= REVEAL.ms) {
    $('model').style.opacity = $('shadow').style.opacity = '';
    away.far *= Math.exp(-ms / 120), away.rz *= Math.exp(-ms / 120);
    if (Math.abs(away.far) + Math.abs(away.rz) < 0.1) away.far = away.rz = 0;
    return false;
  }
  reveal = Math.min(REVEAL.ms, reveal + Math.min(ms, 34));      // a slow first frame must not swallow it
  const past = Math.sin(Math.PI * limit(Math.max(0, (reveal - 1550) / 1450), 1)) ** 2;
  drag.ry = REVEAL.ry * (1 - ease(350, 1950)) + 7 * past;       // the turn
  drag.rx = REVEAL.rx * (1 - ease(600, 2100)) - 2.5 * past;     // looks up a moment later, and nods
  away.rz = REVEAL.rz * (1 - ease(450, 2300));
  away.far = REVEAL.far * (1 - reveal / REVEAL.ms) ** 3;        // you come closer, fast and then gently
  $('model').style.opacity = $('shadow').style.opacity = String(Math.min(1, reveal / 500));
  strap.spinV = limit(strap.spinV, 3.5);              // a wiggle: such a wide turn would spin the charm right round
  return true;
}
function springBack(ms) {
  if (drag.id !== null || !(drag.rx || drag.ry || drag.vx || drag.vy)) return;
  if (still.matches) return void Object.assign(drag, { rx: 0, ry: 0, vx: 0, vy: 0 });
  for (let left = ms; left > 0; left -= 8) {          // short steps, so a slow frame cannot throw it
    const h = Math.min(8, left);
    drag.vx += (-drag.rx * 0.0004 - drag.vx * 0.03) * h, drag.vy += (-drag.ry * 0.0004 - drag.vy * 0.03) * h;
    drag.rx += drag.vx * h, drag.ry += drag.vy * h;
  }
  if (Math.abs(drag.rx) + Math.abs(drag.ry) + Math.abs(drag.vx) + Math.abs(drag.vy) < 0.01) Object.assign(drag, { rx: 0, ry: 0, vx: 0, vy: 0 });
}

// A tap on the charm: the next look for the case, the bead and the charm.
strap.onTap = () => {
  look = (look + 1) % FINISHES.length;
  const next = FINISHES[look];
  model.dress(next, true);
  tint(next);
  if (still.matches) strap.dress(next); else strap.reveal(next);
  wake();
};

// ---------------------------------------------------------------- run
// Frames are drawn only while something moves: an answer that plays, a picture still loading, a turn, or the charm on its cord.
let running = false, last = 0, turned = '';
function wake() {
  if (running) return;
  running = true, last = performance.now();
  requestAnimationFrame(frame);
}
function frame(now) {
  player.frame();
  const ms = Math.max(0, Math.min(100, now - last));
  last = now;
  if (!appear(ms)) springBack(ms);
  const pose = `${drag.rx} ${drag.ry} ${away.rz} ${away.far}`;
  if (pose !== turned) turned = pose, turn();
  strap.update({ tx: 0, ty: y, tz: away.far, rx: rad(POSE.rx + drag.rx), ry: rad(POSE.ry + drag.ry), rz: rad(POSE.rz + away.rz), s: 1, tilt: 90 }, ms / 1000);
  model.frame(ms, screen, strap);
  const loading = !player.edge && screen.shown !== `x${graph.states[player.state].picture}normal`;
  running = !!player.edge || loading || drag.id !== null || pose !== '0 0 0 0' || !!strap.grab || !!strap.turn || model.busy || strap.quiet < 0.35;
  if (running) requestAnimationFrame(frame);
}
$('world').addEventListener('pointerdown', wake, { capture: true });     // the charm can be pulled

player.reset();
showLabels(graph.states[0].where);
build();
let resizing = 0, size = [stage.clientWidth, stage.clientHeight].join();
new ResizeObserver(() => {
  const next = [stage.clientWidth, stage.clientHeight].join();
  if (next === size) return;
  size = next;
  clearTimeout(resizing);
  resizing = setTimeout(() => { letGo(); build(); }, 100);
}).observe(stage);

// The text at the top has said its piece once the visitor is busy with the Recorder. CSS brings it back on hover; a finger taps there.
const ENOUGH = 2;
let touched = 0;
const interacted = () => { if (++touched >= ENOUGH) $('about').classList.add('gone'); };
stage.addEventListener('pointerdown', (e) => { if (e.isPrimary) interacted(); }, { capture: true });
addEventListener('keydown', (e) => { if (roleOf(e) && !e.repeat) interacted(); });
document.querySelector('header').addEventListener('pointerdown', () => { touched = 0; $('about').classList.remove('gone'); });

// For Showcase/simulator-smoke.mjs and the curious.
window.simulator = { player, screen, strap, drag, model, get look() { return FINISHES[look].id; }, get running() { return running; } };
