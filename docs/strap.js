import { rotate } from './case.js';
import { CHARM_MOUNT, charmSvg } from './charms.js';

// A short cord through the corner of the case, with a bead and a charm, dangling under gravity.
//
// Verlet particles in millimetres, in the view's space (x right, y down, z towards the viewer). The two ends of the loop follow
// the tunnel openings of the case as it moves; gravity is the room's down, which is screen-down while the Recorder is held and
// points into the desk while it lies there. The cord stays out of the case and, on the desk, above the desk.

const G = 9810;                      // mm/s²
const STEP = 1 / 240;
const ITERATIONS = 14;
const SETTLE = Math.exp(-9 * STEP);   // how fast the table rises under a hanging charm: most of the way in a quarter second
const TURN = 0.9;                    // seconds for the charm's turn that reveals the next look
const CORD = 1.8;                    // cord thickness, mm
const BEND = 0.08;                   // how firmly the cord keeps its curve; 0 hangs like a chain
const WIRE = 1.4;                    // the cord between the stopper and the charm, mm
const ENAMEL_DEPTH = 1.2;            // mm between the two painted faces
const DRAG_SLOP = 6;                 // screen pixels before a tap becomes a drag

const v = {
  add: (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]],
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
  mul: (a, k) => [a[0] * k, a[1] * k, a[2] * k],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
  cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  len: (a) => Math.hypot(a[0], a[1], a[2]),
  unit: (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; },
};

// A matrix3d that maps the element's x, y and z axes to the given world vectors and its centre to `at` (all in px).
const matrix = (X, Y, Z, at) =>
  `matrix3d(${X[0]},${X[1]},${X[2]},0,${Y[0]},${Y[1]},${Y[2]},0,${Z[0]},${Z[1]},${Z[2]},0,${at[0]},${at[1]},${at[2]},1)`;

export class Strap {
  constructor(world) {
    this.root = document.createElement('div');
    this.root.className = 'strap';
    world.appendChild(this.root);
    this.form = null;
  }

  // Rebuilds for a form of the case. `mm`: pixels per millimetre.
  build(form, mm) {
    const look = this.turn?.look || this.look;
    this.form = form, this.mm = mm;
    this.grab = null;
    this.root.innerHTML = '';
    const s = form.strap;
    if (!s) return;
    const n = s.segments;
    // Particles: A … knot … B, then the charm below the knot.
    this.p = [];
    const total = 2 * n;
    for (let i = 0; i <= total; i++) this.p.push({ x: [0, 0, 0], o: [0, 0, 0], w: i === 0 || i === total ? 0 : 1 });
    this.knot = n;
    this.charm = this.p.length;
    this.p.push({ x: [0, 0, 0], o: [0, 0, 0], w: 0.35 });
    this.links = [];
    for (let i = 0; i < total; i++) this.links.push([i, i + 1, s.loop / n, 1]);
    this.links.push([this.knot, this.charm, s.drop, 1]);
    // A soft brace across every second particle, so the cord bends in a curve rather than kinks; not across the knot.
    for (let i = 0; i + 2 <= total; i++) if (i + 1 !== this.knot) this.links.push([i, i + 2, (2 * s.loop) / n, BEND]);
    this.links = this.links.map(([i, j, rest, stiff]) => {
      const a = this.p[i], b = this.p[j], gain = stiff / (a.w + b.w);
      return { a, b, rest, wa: gain * a.w, wb: gain * b.w };
    });
    this.moving = this.p.filter(q => q.w);
    this.moving.forEach(q => {
      q.r = q === this.p[this.charm] ? s.charm * 0.35 : q === this.p[this.knot] ? s.bead / 2 : CORD / 2;
      q.floor = q === this.p[this.charm] ? 0.6 : q.r;
    });
    this.placed = false;
    this.acc = 0, this.flat = 0, this.quiet = 0, this.last = null;
    this.spin = 0, this.spinV = 0, this.extra = 0, this.turn = null;

    this.segments = [];
    for (const [start, end] of [[0, n], [n, total]]) {
      for (let i = start; i < end; i += 2) this.segments.push([i, Math.min(i + 2, end), this.ribbon('cord')]);
    }
    this.hook = this.ribbon('hook', WIRE);
    this.bead = this.el('bead', s.bead, s.bead);
    this.tag = this.el('charm', s.charm, s.charm);
    this.tagBack = this.el('charm back', s.charm, s.charm);
    this.rim = Array.from({ length: 5 }, () => this.el('charm-rim', s.charm, s.charm));
    for (const t of [this.tag, this.tagBack]) {
      t.addEventListener('pointerdown', (e) => {
        e.stopPropagation();
        if (!e.isPrimary || e.button !== 0 || this.grab || !this.placed) return;
        const [x, y] = this.p[this.charm].x;
        this.grab = { id: e.pointerId, x, y, startX: e.clientX, startY: e.clientY, to: null };
        t.setPointerCapture(e.pointerId);
      });
      t.addEventListener('pointermove', (e) => {
        const g = this.grab;
        if (g?.id !== e.pointerId) return;
        const dx = e.clientX - g.startX, dy = e.clientY - g.startY;
        if (!g.to && Math.hypot(dx, dy) < DRAG_SLOP) return;
        g.to = [g.x + dx / this.mm, g.y + dy / this.mm];
        this.root.classList.add('grabbing');
      });
      const release = (e) => {
        const g = this.grab;
        if (g?.id !== e.pointerId) return;
        e.stopPropagation();
        this.grab = null;
        this.root.classList.remove('grabbing');
        this.onRelease?.();
        if (e.type === 'pointerup' && !g.to && Math.hypot(e.clientX - g.startX, e.clientY - g.startY) < DRAG_SLOP) this.onTap?.();
      };
      for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) t.addEventListener(type, release);
      t.addEventListener('click', (e) => e.stopPropagation());
    }
    this.root.classList.remove('grabbing');
    this.dress(look || {});
  }

  // A look: which charm hangs on the cord, and the colour of its bead. Printed on both sides, like an enamel charm.
  dress(look) {
    this.look = look;
    if (!this.tag) return;
    this.tag.innerHTML = charmSvg(look.charm);
    this.tagBack.innerHTML = charmSvg(look.charm, true);
    for (const layer of this.rim) layer.innerHTML = this.tag.innerHTML;
    this.bead.style.setProperty('--bead', look.bead || '#b9783d');
    this.root.style.setProperty('--cord', look.cord || '#f1ebdc');
  }

  // A new look shown by turning: the charm makes one full turn on its cord, and while it is edge-on the next charm and bead
  // take its place. A look asked for in the middle of a turn is taken at the next edge-on moment.
  reveal(look) {
    if (!this.tag || !this.placed) return this.dress(look);
    const from = this.extra % (2 * Math.PI);
    this.turn = { look, t: 0, from, span: 2 * Math.PI * (from > Math.PI ? 2 : 1) - from, swapped: false };
  }

  el(cls, w, h, html = '') {
    const e = document.createElement('div');
    e.className = cls;
    e.style.width = `${w * this.mm}px`, e.style.height = `${h * this.mm}px`;
    e.style.marginLeft = `${(-w / 2) * this.mm}px`, e.style.marginTop = `${(-h / 2) * this.mm}px`;
    e.innerHTML = html;
    this.root.appendChild(e);
    return e;
  }

  // Two crossed strips, so that a cord seen edge-on does not disappear.
  ribbon(cls, thick = CORD) {
    const a = this.el(cls, 1, thick), b = this.el(cls, 1, thick);
    return [a, b, thick];
  }

  // `pose`: rx, ry, rz in radians, tx and ty in px, s the scale, tilt in degrees (90: held upright, less: lying on a desk at that view angle).
  update(pose, dt) {
    if (!this.form?.strap) return;
    const f = this.form, s = f.strap, mm = this.mm;
    const last = this.last;
    const moved = !last || last.tx !== pose.tx || last.ty !== pose.ty || last.tz !== pose.tz ||
      last.rx !== pose.rx || last.ry !== pose.ry || last.rz !== pose.rz || last.s !== pose.s || last.tilt !== pose.tilt;
    const pull = this.grab?.to;
    if (moved || this.turn || pull) this.quiet = 0;
    else if (this.quiet >= 0.35) return;
    this.last = pose;
    const k = pose.s;                          // lengths scale with the Recorder
    const t = (pose.tilt * Math.PI) / 180;
    const down = [0, Math.sin(t), -Math.cos(t)];
    const X = rotate([1, 0, 0], pose.rx, pose.ry, pose.rz);
    const Y = rotate([0, 1, 0], pose.rx, pose.ry, pose.rz);
    const Z = rotate([0, 0, 1], pose.rx, pose.ry, pose.rz);
    const origin = [pose.tx / mm || 0, pose.ty / mm, pose.tz / mm || 0];
    const toView = ([x, y, z]) => origin.map((o, i) => o + k * (x * X[i] + y * Y[i] + (z - f.depth / 2) * Z[i]));
    const A = toView([s.a[0], s.a[1], s.a[2] ?? s.z]), B = toView([s.b[0], s.b[1], s.b[2] ?? s.z]);

    if (!this.placed) {                        // start hanging straight down from the openings
      const n = this.knot;
      // At rest the cord runs along the table, clear of the rounded corner.
      const direction = pose.tilt < 75 ? v.unit(v.add(v.mul(X, 0.65), Y)) : down;
      this.p.forEach((q, i) => {
        const from = i <= n ? A : B;
        const j = i <= n ? i : i === this.charm ? n : 2 * n - i;
        const at = i === this.charm ? v.add(v.mul(v.add(A, B), 0.5), v.mul(direction, (s.loop + s.drop) * k)) : v.add(from, v.mul(direction, (j * s.loop * k) / n));
        q.x = at, q.o = at.slice();
      });
      this.placed = true;
    }

    // The desk: the plane of the back face, while the Recorder lies there.
    const onDesk = pose.tilt < 75;
    const deskPoint = toView([0, 0, 0]), up = v.mul(down, -1);
    const floor = v.dot(deskPoint, up);
    // As the Recorder is laid down the table comes up from below, where the charm still hangs. The table starts under the
    // lowest part and rises to its place, so it lifts the charm; at once, it would throw it over the case.
    if (!onDesk) this.sink = null;
    else {
      const deepest = Math.max(0, ...this.moving.map((q) => floor + q.floor * k - v.dot(q.x, up)));
      this.sink = this.sink == null ? deepest : Math.min(this.sink, deepest);
    }
    const [gx, gy, gz] = v.mul(down, G * k * STEP * STEP);
    const damp = moved ? 0.996 : 0.94;
    const iw = f.width / 2 - f.corner, ih = f.height / 2 - f.corner, inv = 1 / k;
    this.acc = (this.acc || 0) + Math.min(dt, 0.1);
    while (this.acc >= STEP) {
      this.acc -= STEP;
      if (this.sink) this.sink *= SETTLE;
      this.p[0].x = A, this.p[this.p.length - 2].x = B;
      for (const { x, o } of this.moving) {
        const a = x[0], b = x[1], c = x[2];
        x[0] += (a - o[0]) * damp + gx;
        x[1] += (b - o[1]) * damp + gy;
        x[2] += (c - o[2]) * damp + gz;
        o[0] = a, o[1] = b, o[2] = c;
      }
      if (pull) {
        // Pull the charm without pinning it, so the cord and collisions still limit its reach.
        const { x, o } = this.p[this.charm];
        for (let i = 0; i < 2; i++) {
          const d = pull[i] - x[i];
          x[i] += Math.max(-1, Math.min(1, d * 0.12)) - (x[i] - o[i]) * 0.35;
        }
      }
      for (let it = 0; it < ITERATIONS; it++) {
        for (const { a, b, rest, wa, wb } of this.links) {
          const x = a.x, y = b.x;
          const dx = y[0] - x[0], dy = y[1] - x[1], dz = y[2] - x[2];
          const l = Math.sqrt(dx * dx + dy * dy + dz * dz) || 1e-6;
          const c = (l - rest * k) / l, ca = c * wa, cb = c * wb;
          x[0] += dx * ca, x[1] += dy * ca, x[2] += dz * ca;
          y[0] -= dx * cb, y[1] -= dy * cb, y[2] -= dz * cb;
        }
        for (const { x, o, r, floor: thickness } of this.moving) {
          const ax = x[0] - origin[0], ay = x[1] - origin[1], az = x[2] - origin[2];
          const z = (Z[0] * ax + Z[1] * ay + Z[2] * az) * inv + f.depth / 2;
          if (z >= -r && z <= f.depth + r) {
            const u = (X[0] * ax + X[1] * ay + X[2] * az) * inv;
            const w = (Y[0] * ax + Y[1] * ay + Y[2] * az) * inv;
            const dx = Math.abs(u) - iw, dy = Math.abs(w) - ih;
            const ox = Math.max(dx, 0), oy = Math.max(dy, 0);
            const outside = Math.sqrt(ox * ox + oy * oy);
            const push = r + f.corner - outside - Math.min(Math.max(dx, dy), 0);
            if (push > 0) {
              const back = z < f.depth / 2;
              const dz = back ? -r - z : f.depth + r - z;
              if (Math.abs(dz) < push && !(onDesk && back)) {
                const step = dz * k;
                x[0] += Z[0] * step, x[1] += Z[1] * step, x[2] += Z[2] * step;
              } else {
                const step = push * k;
                const px = Math.sign(u) * step * (outside ? ox / outside : +(dx > dy));
                const py = Math.sign(w) * step * (outside ? oy / outside : +(dx <= dy));
                x[0] += X[0] * px + Y[0] * py;
                x[1] += X[1] * px + Y[1] * py;
                x[2] += X[2] * px + Y[2] * py;
              }
            }
          }
          if (onDesk) {
            const h = v.dot(x, up) - floor - thickness * k + this.sink;
            if (h < 0) {
              x[1] -= up[1] * h, x[2] -= up[2] * h;
              const sy = x[1] - o[1], sz = x[2] - o[2], normal = sy * up[1] + sz * up[2];
              o[0] += (x[0] - o[0]) * 0.12;
              o[1] += (sy - up[1] * normal) * 0.12;
              o[2] += (sz - up[2] * normal) * 0.12;
            }
          }
        }
      }
      // On the desk the charm tips over and lies flat; lifted, it hangs again.
      const ground = onDesk && v.dot(v.sub(this.p[this.charm].x, deskPoint), up) < 1.2 * k ? 1 : 0;
      this.flat = (this.flat ?? 0) + (ground - (this.flat ?? 0)) * Math.min(1, STEP * 7);
      // The charm turns on its cord; sideways motion gives it a twist.
      const c = this.p[this.charm], side = v.sub(c.x, c.o);
      this.spinV += (-26 * this.spin - (moved ? 2.2 : 9) * this.spinV) * STEP + side[0] * (moved ? 0.9 : 0.3);
      this.spin += this.spinV * STEP;
      if (this.turn) {
        const turn = this.turn, before = this.extra;
        turn.t = Math.min(1, turn.t + STEP / TURN);
        const e = turn.t < 0.5 ? 4 * turn.t ** 3 : 1 - (-2 * turn.t + 2) ** 3 / 2;
        this.extra = turn.from + turn.span * e;
        const edge = (a) => Math.floor((a - Math.PI / 2) / Math.PI);
        if (!turn.swapped && edge(this.extra) > edge(before)) this.dress(turn.look), turn.swapped = true;
        if (turn.t >= 1) {
          if (!turn.swapped) this.dress(turn.look);
          this.extra = 0, this.turn = null;
        }
      }
    }
    this.draw(mm, down, up, k);
    if (!moved && !this.turn && Math.abs(this.spinV) < 0.05 &&
      this.moving.every(({ x, o }) => Math.abs(x[0] - o[0]) + Math.abs(x[1] - o[1]) + Math.abs(x[2] - o[2]) < 0.015)) {
      this.quiet += dt;
    } else this.quiet = 0;
  }

  draw(mm, down, up, k = 1) {
    const px = (a) => v.mul(a, mm);
    for (const [a, b, cord] of this.segments) this.place(cord, this.p[a].x, this.p[b].x, mm, k);
    const knot = this.p[this.knot].x, charm = this.p[this.charm].x;
    const axis = v.unit(v.sub(charm, knot));
    this.bead.style.transform = `translate3d(${knot[0] * mm}px, ${knot[1] * mm}px, ${knot[2] * mm}px) scale(${k})`;
    const flat = this.flat ?? 0;
    const project = (a, normal) => v.sub(a, v.mul(normal, v.dot(a, normal)));
    let side = project([1, 0, 0], axis);
    if (v.len(side) < 1e-4) side = v.cross(axis, down);
    const across = v.unit(side);
    const facing = v.cross(across, axis);
    const lying = v.unit(v.add(v.mul(facing, 1 - flat), v.mul(up, flat)));
    let Y = flat > 0 ? v.unit(project(axis, lying)) : axis;
    if (v.len(Y) < 1e-4) Y = v.unit(v.cross(lying, across));
    const base = v.unit(v.cross(Y, lying)), normal = v.cross(base, Y);
    const angle = this.spin * (1 - flat) + this.extra;
    const X = v.add(v.mul(base, Math.cos(angle)), v.mul(normal, Math.sin(angle)));
    const Z = v.cross(X, Y);
    const mount = v.add(charm, v.mul(Y, this.form.strap.charm * (CHARM_MOUNT / 20) * k));
    this.place(this.hook, knot, mount, mm, k);
    this.drawn = { knot, charm, mount, X, Y, Z };          // for model.js, which draws it in 3D
    const offset = v.mul(Z, ENAMEL_DEPTH * k / 2);
    this.rim.forEach((layer, i) => {
      const depth = ((i + 1) / (this.rim.length + 1) - 0.5) * ENAMEL_DEPTH * k;
      layer.style.transform = matrix(v.mul(X, k), v.mul(Y, k), v.mul(Z, k), px(v.add(charm, v.mul(Z, depth))));
    });
    this.tag.style.transform = matrix(v.mul(X, k), v.mul(Y, k), v.mul(Z, k), px(v.add(charm, offset)));
    this.tagBack.style.transform = matrix(v.mul(X, -k), v.mul(Y, k), v.mul(Z, -k), px(v.sub(charm, offset)));
  }

  place([a, b, thick], from, to, mm, k = 1) {
    const d = v.sub(to, from), l = v.len(d) || 1e-6, X = v.mul(d, 1 / l);
    let Y = v.cross(X, [0, 0, 1]);
    if (v.len(Y) < 0.1) Y = v.cross(X, [0, 1, 0]);
    Y = v.unit(Y);
    const Z = v.cross(X, Y), mid = v.mul(v.add(from, to), 0.5 * mm);
    // One millimetre wide, stretched to the piece's length by its matrix: a change of width would cost a layout every frame.
    const along = v.mul(X, l + thick * 0.6 * k), wide = v.mul(Y, k), cross = v.mul(Z, k);
    a.style.transform = matrix(along, wide, cross, mid);
    b.style.transform = matrix(along, cross, v.mul(wide, -1), mid);
  }
}
