// What the landing page (showcase.js) and the simulator (simulator.js) share: the Recorder's e-paper, its sounds, and its two keys
// playing the answers that the Recorder's own software gave (recorded/explore.json, made by Showcase/build.sh). The case is in
// case.js, its cord in strap.js and the styles of both in recorder.css.

// ---------------------------------------------------------------- the e-paper
// What the panel shows at `t` (ms) given its refreshes [start, end, picture, full], sorted by start. A full refresh flashes; a
// partial one shows the new picture early on, as the panel's pixels turn well before the refresh has settled.
const PARTIAL_SHOWS = 80;
export function panelAt(frames, t, prefix, before) {
  let last = before, look = 'normal';
  for (const [s, e, pic, full] of frames) {
    if (s > t) break;
    if (t >= e || (!full && t >= s + Math.min(PARTIAL_SHOWS, (e - s) * 0.2))) { last = prefix + pic; look = 'normal'; continue; }
    if (full) {
      const p = (t - s) / (e - s);
      look = p < 0.22 ? 'inverted' : p < 0.46 ? 'black' : p < 0.7 ? 'white' : 'inverted-next';
      if (look === 'inverted-next') return [prefix + pic, 'inverted'];
    }
    return [last, look];
  }
  return [last, look];
}

const INK = [38, 38, 40], PAPER = [233, 230, 222];
const inkPixel = [...INK, 255], paperPixel = [...PAPER, 255];
export class Screen {
  pictures = new Map();        // name → { normal, inverted } ImageData, or a promise of it
  shown = '';
  last = null;                 // drawn again on a new canvas when the Recorder is rebuilt
  ctx = null;

  attach(canvas) {
    this.ctx = canvas.getContext('2d');
    this.shown = '';
    if (this.last) this.paint(...this.last);
  }

  load(name) {
    if (this.pictures.has(name)) return this.pictures.get(name);
    const p = new Promise((resolve) => {
      const img = new Image();
      img.onload = () => {
        const c = document.createElement('canvas');
        c.width = c.height = 200;
        const g = c.getContext('2d', { willReadFrequently: true });
        g.drawImage(img, 0, 0);
        const src = g.getImageData(0, 0, 200, 200);
        const normal = new ImageData(200, 200), inverted = new ImageData(200, 200);
        for (let i = 0; i < src.data.length; i += 4) {
          const black = src.data[i] < 128;
          normal.data.set(black ? inkPixel : paperPixel, i);
          inverted.data.set(black ? paperPixel : inkPixel, i);
        }
        const ready = { normal, inverted };
        this.pictures.set(name, ready);
        resolve(ready);
      };
      img.onerror = () => resolve(null);
      img.src = `recorded/frames/${name}.png`;
    });
    this.pictures.set(name, p);
    return p;
  }

  paint(name, look = 'normal') {
    const key = name + look;
    if (!this.ctx || key === this.shown) return;
    if (look === 'black' || look === 'white') {
      this.ctx.fillStyle = `rgb(${look === 'black' ? INK : PAPER})`;
      this.ctx.fillRect(0, 0, 200, 200);
      this.shown = key;
      return;
    }
    const p = this.load(name);
    if (p instanceof Promise) return;             // still loading: the last picture stays, as on the panel
    this.ctx.putImageData(p[look], 0, 0);
    this.shown = key, this.last = [name, look];
  }
}

// ---------------------------------------------------------------- sound
// The sounds the Recorder's own code played (recorded/sounds). On from the start; browsers hold sound back until the first click or
// key on the page, so the context resumes then.
const NOTE = -1;               // the playback of a note, which has no file (Showcase/finish_capture.py)
export class Sounds {
  audio = window.AudioContext ? new AudioContext() : null;
  buffers = new Map();

  // onNote: the invented notes hold a test tone, not a voice, so their playback stays silent here and the page says so.
  constructor(onNote) {
    this.onNote = onNote;
    for (const type of ['pointerdown', 'keydown', 'touchstart']) {
      addEventListener(type, () => this.audio?.state !== 'running' && this.audio?.resume(), { capture: true });
    }
  }

  load(n) {
    if (!this.audio || n === NOTE) return Promise.resolve(null);
    if (!this.buffers.has(n)) {
      this.buffers.set(n, fetch(`recorded/sounds/s${n}.wav`).then((r) => r.arrayBuffer()).then((b) => this.audio.decodeAudioData(b)).catch(() => null));
    }
    return this.buffers.get(n);
  }

  play(n) {
    if (n === NOTE) return this.onNote();
    if (!this.audio || this.audio.state !== 'running') return;
    this.load(n).then((b) => {
      if (!b) return;
      const src = this.audio.createBufferSource();
      src.buffer = b;
      src.connect(this.audio.destination);
      src.start();
    });
  }
}

// ---------------------------------------------------------------- the keys
// What each key does where the Recorder is now: a press and a hold only, the double presses stay out of the way (`where`: from STATUS?, recorded with each step and state). Few words; a key with
// nothing to do there has no label. Places as in app/application.h.
const PLACE = { home: 0, explain: 1, note: 2, menu: 3, playing: 4, part: 6, sheet: 7 };
export function labelsFor(w) {
  if (!w || w.asleep) return { select: [['press', 'Wake']], switch: [] };
  if (w.place === undefined) return { select: [], switch: [] };
  if (w.held) return { select: [['hold', 'Release to stop']], switch: [['press', 'Mark moment']] };
  if (w.recording) return { select: [['press', 'Stop']], switch: [['press', 'Mark moment']] };
  if (w.undo) return { select: [['press', 'Undo']], switch: [['press', 'Delete now']] };
  switch (w.place) {
    case PLACE.home:
      if (w.position < 0) return { select: [['press', 'Record'], ['hold', 'Hold to record']], switch: [['press', 'Browse notes'], ['hold', 'Settings']] };
      if (w.position >= w.notes) return { select: [['press', 'Settings']], switch: [['press', 'Next']] };
      return { select: [['press', 'Open note'], ['hold', 'Hold to record']], switch: [['press', 'Next note'], ['hold', 'Home']] };
    case PLACE.note: return { select: [['press', 'Next page']], switch: [['press', 'Note menu'], ['hold', 'Home']] };
    case PLACE.menu: return { select: [['press', 'Choose']], switch: [['press', 'Next'], ['hold', 'Home']] };
    case PLACE.part: return { select: [['press', 'Next page']], switch: [['press', 'Back'], ['hold', 'Home']] };
    case PLACE.playing: return { select: [['press', 'Stop']], switch: [] };
    case PLACE.explain: return { select: [['press', 'Close']], switch: [['hold', 'Settings']] };
    case PLACE.sheet:
      return { select: [['press', w.focus < 0 ? 'Back' : 'Choose']], switch: [['press', 'Next'], ['hold', 'Home']] };
    default: return { select: [['press', 'Choose']], switch: [['press', 'Next']] };
  }
}
const WORDS = { press: 'Press', hold: 'Hold', twice: 'Press twice' };
export const labelRows = (rows) => rows.map(([g, what]) => `<dt><i class="g ${g}" title="${WORDS[g]}"></i></dt><dd>${what}</dd>`).join('');
export const KEYMAP = { ArrowUp: 'select', KeyA: 'select', ArrowDown: 'switch', KeyZ: 'switch' };

// The buttons as the Recorder reads them: a press, two presses, or a hold (input/gestures.h: 320 ms; second press within
// 360 ms for Select, 250 ms for Switch).
export const HOLD = 320;
const TWICE = { select: 360, switch: 250 };
// The recorded answers are timed from the press: the Recorder answers a press as it is let go (the tools press for 60 ms) and a
// hold once it is one. So nothing waits here: a press plays at once; if a second follows in time, the double press replaces it.
const PRESS_MS = 60;
// Times in explore.cpp. The firmware discards audio shorter than two seconds (core/audio/level.h).
const CAPTURE_RELEASE = 4000, CAPTURE_MARK = 1200, MIN_AUDIO = 2000;
const newKey = () => ({ down: false, at: 0, held: false, pending: null, first: null, holdTimer: 0 });

export class Player {
  state = 0;
  edge = null;                 // the answer that plays now
  keys = { select: newKey(), switch: newKey() };

  // on: gesture(role, kind) as one is made, state(state) once an answer is over, held(where) while Select records as it is held,
  // beyond() for a press that was not recorded: that one leads back to Home.
  constructor(graph, screen, sounds, on) {
    Object.assign(this, { graph, screen, sounds, on });
  }

  reset() {
    this.state = 0, this.edge = null;
    this.prepare();
  }

  // Lets go of both keys without an answer.
  release() {
    this.edge = null;
    for (const key of Object.values(this.keys)) {
      clearTimeout(key.pending);
      clearTimeout(key.holdTimer);
      key.pending = null;
      key.down = false;
    }
  }

  prepare() {
    const current = this.graph.states[this.state];
    this.screen.load(`x${current.picture}`);
    for (const edge of Object.values(current.edges)) {
      for (const frame of edge.frames) this.screen.load(`x${frame[2]}`);
      for (const [, cue] of edge.sounds) this.sounds.load(cue);
    }
  }

  start(edge, start, before, held = false) {
    for (const frame of edge.frames) this.screen.load(`x${frame[2]}`);
    const sounds = edge.sounds || [];
    const ms = Math.max(edge.frames.at(-1)?.[1] ?? 200, sounds.at(-1)?.[0] ?? 0);
    this.edge = { start, frames: edge.frames, to: edge.to, ms, held, sounds, nextSound: 0, before };
  }

  // Another recorded answer goes on where this one is, without its first sounds again.
  replace(edge, now, held) {
    const { before, nextSound } = this.edge;
    this.start(edge, now - CAPTURE_MARK, before, held);
    this.edge.nextSound = nextSound;
  }

  markMoment(now) {
    const marked = this.graph.states[this.state].edges['mark-recording'];
    if (!marked || this.edge.marked) return;
    this.replace(marked, now, true);
    this.edge.marked = true;
  }

  releaseRecording(now) {
    const short = now - this.keys.select.at < HOLD + MIN_AUDIO && this.graph.states[this.state].edges['short-recording'];
    if (short) return this.replace(short, now, false);
    this.edge.held = false;
    this.edge.start = now - CAPTURE_RELEASE;
  }

  hand(role, down) {
    const k = this.keys[role];
    if (k.down === down) return;
    k.down = down;
    const now = performance.now();
    if (role === 'switch' && down && this.edge?.held) {
      k.held = true;
      this.markMoment(now);
      return;
    }
    if (down) {
      k.at = now;
      k.held = false;
      k.holdTimer = setTimeout(() => { if (k.down) { k.held = true; this.gesture(role, 'hold', k.at); } }, HOLD);
      return;
    }
    clearTimeout(k.holdTimer);
    if (k.held) {
      if (role === 'select' && this.edge?.held) this.releaseRecording(now);
      return;
    }
    if (k.pending) {
      // The second press in time: back to where the first one started, and the double press from there.
      clearTimeout(k.pending), k.pending = null;
      this.state = k.first.state, this.edge = null;
      this.gesture(role, 'twice', k.first.at);
      return;
    }
    k.first = { state: this.edge ? this.edge.to : this.state, at: now - PRESS_MS };
    this.gesture(role, 'press', k.first.at);
    if (!this.graph.states[k.first.state].recording) {
      k.pending = setTimeout(() => { k.pending = null; }, TWICE[role]);
    }
  }

  gesture(role, kind, at) {
    // A press while the last answer still plays does not wait for it: that one is over, the new one starts from where it led.
    if (this.edge) this.state = this.edge.to, this.edge = null;
    const from = this.graph.states[this.state];
    const edge = from.edges[{ press: role, hold: `hold-${role}`, twice: `double-${role}` }[kind]];
    this.on.gesture(role, kind);
    if (!edge) {
      this.on.beyond();
      this.edge = { start: at, frames: [[0, 2140, this.graph.states[0].picture, 1]], to: 0, ms: 2400, before: `x${from.picture}` };
      return;
    }
    const held = role === 'select' && kind === 'hold' && !!from.edges['short-recording'];
    this.start(edge, at, `x${from.picture}`, held);
    if (held) this.on.held({ ...from.where, held: true });
  }

  frame() {
    const edge = this.edge;
    if (!edge) return this.screen.paint(`x${this.graph.states[this.state].picture}`);
    const elapsed = performance.now() - edge.start;
    const t = edge.held ? Math.min(elapsed, CAPTURE_RELEASE - 1) : elapsed;
    // Cues follow the same clock as the panel. Replacing an edge drops its future cues.
    while (edge.sounds?.[edge.nextSound]?.[0] <= t) this.sounds.play(edge.sounds[edge.nextSound++][1]);
    this.screen.paint(...panelAt(edge.frames, t, 'x', edge.before));
    if (!edge.held && t >= edge.ms) {
      this.state = edge.to;
      this.edge = null;
      this.prepare();
      this.on.state(this.graph.states[this.state]);
    }
  }
}
