// The Recorder as a 3D model, for the simulator: the real case from its printable design (model/case.bin, made by
// Showcase/case_model.py), the e-paper in its window, and the cord, bead and charm where strap.js puts them. Plain WebGL 2.
// The case is a modified version of "Waveshare ESP32-S3 ePaper 1.54 Case – Chaya2MQTT" by EyJunge1; model/case.bin is under
// CC BY-SA 4.0, see Device/Case/README.md.
//
// Lengths are millimetres. In the model x goes right, y down and z towards the viewer from the back face; in the view the same,
// from the middle of the world. The perspective is the stage's own in CSS, so the parts of the page that catch the taps on the
// charm (strap.js) sit exactly on the picture.
import { rotate } from './case.js';
import { charmPicture } from './charms.js';

const DEPTH = 16.26;                              // of the case, front to back
const PAPER = { x: 0, y: 2.3, z: 15.05, half: 13.8, edge: 14.7 };      // the 27.6 mm e-paper, and the panel around it
const PRESS = 0.5, PRESS_MS = 90;                 // how far a key goes in, and how fast
const BLEND_MS = 700;                             // from one look's colours to the next
const CORD = 0.72, SIDES = 12, BEND = 5;          // the cord's radius, its corners, and pieces between two of its points
const STOPPER = [2.05, 1.3, 1.15];                // half of the rounded piece that gathers the cord's two strands: wide, high, deep
const ENAMEL = 1.2, LAYERS = 9;                   // the charm's thickness, drawn as a stack
const LIGHT = [0.356, 0.196, 0.914];               // towards the light: in front, from the right and a little below, so that the shadow falls
                                                  // to the left and shows above the case
const WALL = 10, SHADOW = 0.16, BLUR = 2.6;         // how far behind the case its shadow falls, how dark, and how soft, in mm
const KIND = { solid: 0, cord: 1, gloss: 2, metal: 3, paper: 4, picture: 5, shadow: 6, pick: 7 };

const LIGHT_GLSL = `const vec3 LIGHT = vec3(${LIGHT.map((n) => n.toFixed(3))});`;
const VERTEX = `#version 300 es
${LIGHT_GLSL}
layout(location=0) in vec3 position; layout(location=1) in vec3 normal; layout(location=2) in vec4 extra;
uniform mat3 turn; uniform vec3 origin, shift; uniform float mm, far, wall; uniform bool flat_; uniform vec2 size, middle, eye;
out vec3 n, at, local; out vec4 e;
void main() {
  local = position + shift;
  at = origin + turn * local;
  if (flat_) at = vec3(at.xy - LIGHT.xy / LIGHT.z * max(at.z - wall, 0.), wall);      // where its shadow falls
  n = turn * normal; e = extra;
  vec3 p = at * mm;                                // px from the middle of the world
  float w = (far - p.z) / far;                     // CSS perspective: the page's plane is z = 0
  vec2 s = eye * w + middle + p.xy - eye;          // px on the canvas, times w
  gl_Position = vec4(s.x * 2. / size.x - w, w - s.y * 2. / size.y, -p.z / 1000., w);
}`;
const FRAGMENT = `#version 300 es
precision highp float;
in vec3 n, at, local; in vec4 e;
uniform int kind; uniform vec3 color; uniform float mm, far, shade, glitter; uniform vec2 middle, eye; uniform sampler2D picture;
out vec4 result;
${LIGHT_GLSL}
const vec3 FILL = vec3(-.86, -.3, .42);
vec3 light(vec3 c, vec3 n, float open, float gloss, float tight) {
  vec3 v = normalize(vec3((eye - middle) / mm, far / mm) - at);
  if (dot(n, v) < 0.) n = -n;
  float key = max(dot(n, LIGHT), 0.), up = .5 - .5 * n.y;
  float mine = .16 * max(dot(n, v), 0.);           // from where the viewer is, so that the back is not lost in the dark
  vec3 lit = c * (open * mine + open * mix(vec3(.40, .37, .35), vec3(.62, .64, .67), up) + mix(.35, 1., open) * (.68 * key + .14 * max(dot(n, FILL), 0.)));
  float s = pow(max(dot(n, normalize(LIGHT + v)), 0.), tight);
  return lit + gloss * s * open;
}
vec3 random(vec3 p) {
  p = fract(p * vec3(.1031, .1030, .0973));
  p += dot(p, p.yxz + 33.33);
  return fract((p.xxy + p.yxx) * p.zyx);
}
// Flakes in the plastic, one in most cells of a grid. Each lies at its own angle, so they flash one after another as the case turns.
vec3 flakes(float cell, vec3 n) {
  float a = cell * 5.;                             // each layer turned its own way, so that no rows show
  vec3 p = vec3(mat2(cos(a), sin(a), -sin(a), cos(a)) * local.xy, local.z) / cell, id = floor(p), dice = random(id + 40.), lie = random(id + 90.) - .5;
  float there = step(.35, dice.z) * smoothstep(.34, .2, length(fract(p) - .5 - (dice - .5) * .42));
  vec3 v = normalize(vec3((eye - middle) / mm, far / mm) - at);
  float flash = pow(max(dot(normalize(n + lie * 1.1), normalize(LIGHT + v)), 0.), 40.);
  return there * (flash * 1.5 + .16 * lie.x) * mix(vec3(1., .72, 1.), vec3(1., .97, .9), dice.x);
}
vec4 page(vec3 linear) { return vec4(pow(clamp(linear, 0., 1.), vec3(1. / 2.2)), 1.); }
void main() {
  if (kind == ${KIND.pick}) { result = vec4(color, 1.); return; }
  if (kind == ${KIND.shadow}) {
    if (shade > 0. && texture(picture, e.xy).a < .5) discard;      // the charm has the outline of its picture
    result = vec4(vec3(.09, .12, .11) * ${SHADOW}, ${SHADOW});
    return;
  }
  vec3 N = normalize(n);
  if (kind == ${KIND.solid}) {
    // Printed plastic: matte, with a wide soft shine. The light that reaches a recess is in the model.
    vec3 c = light(color, N, mix(.25, 1., e.x), .05, 14.);
    if (glitter > 0.) c += glitter * e.x * (flakes(.62, N) + flakes(.41, N));
    result = page(c * .8);                         // so that a face turned to the viewer has the colour that was chosen
  } else if (kind == ${KIND.cord}) {
    // Three strands, twisted.
    float strand = abs(sin(e.y * 1.5 + e.z * 1.9));
    result = page(light(color * mix(.5, 1.05, smoothstep(0., .75, strand)), N, e.x, .02, 8.));
  } else if (kind == ${KIND.gloss}) result = page(light(color, N, 1., .5, 60.));
  else if (kind == ${KIND.metal}) result = page(light(color, N, 1., .9, 24.));
  else if (kind == ${KIND.paper}) {
    // Each of the panel's 200 × 200 dots stays crisp at any size and angle.
    vec2 uv = (local.xy - vec2(${PAPER.x.toFixed(2)}, ${PAPER.y.toFixed(2)})) / ${(2 * PAPER.half).toFixed(2)} + .5;
    vec2 t = uv * 200., f = fwidth(t), dot0 = floor(t) + .5;
    vec2 sharp = (dot0 + clamp((t - dot0) / max(f, 1e-4), -.5, .5) * step(f, vec2(1.)) + (t - dot0) * step(vec2(1.), f)) / 200.;
    vec2 off = abs(uv - .5);
    vec3 c = max(off.x, off.y) < .5 ? textureGrad(picture, sharp, dFdx(uv), dFdy(uv)).rgb : vec3(.84, .82, .77);
    // The window's edge shades the panel a little, from the side of the light.
    vec2 rim = vec2(14., 16.3) - local.xy;
    float soft = mix(.8, 1., smoothstep(0., 1.6, min(rim.x, rim.y * 1.3)));
    result = vec4(c * soft * mix(.93, 1.02, clamp(N.z, 0., 1.)), 1.);
  } else if (kind == ${KIND.picture}) {
    vec4 c = texture(picture, e.xy);
    result = vec4(c.rgb * mix(1., .45, shade), 1.) * c.a;
    if (shade > 0.) result.rgb = color * c.a;      // the side of the plastic ring
  }
}`;

const linear = (hex) => [1, 3, 5].map((i) => (parseInt(hex.slice(i, i + 2), 16) / 255) ** 2.2);
const add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const unit = (a) => { const l = Math.hypot(...a) || 1; return a.map((n) => n / l); };
const STILL = { turn: [1, 0, 0, 0, 1, 0, 0, 0, 1], origin: [0, 0, 0] };

export class Model {

  // `file`: model/case.bin. `wake`: called when something has arrived that has to be drawn.
  // `shade`: a second canvas behind the first, for the shadow.
  constructor(canvas, shade, file, colors, wake) {
    this.soft = shade.getContext('2d');
    this.canvas = canvas, this.wake = wake, this.colors = colors;
    const head = new DataView(file).getUint32(0, true);
    const info = JSON.parse(new TextDecoder().decode(new Uint8Array(file, 4, head)));
    this.parts = info.parts;
    this.corners = new Uint8Array(file, 4 + head, info.corners * 12);
    this.faces = new Uint8Array(file, 4 + head + info.corners * 12);
    this.keys = { select: { down: false, in: 0 }, switch: { down: false, in: 0 } };
    this.pictures = {};
    canvas.addEventListener('webglcontextlost', (e) => { e.preventDefault(); this.gl = null; });
    canvas.addEventListener('webglcontextrestored', () => { this.setup(); wake(); });
    this.setup();
  }

  setup() {
    const gl = this.gl = this.canvas.getContext('webgl2', { antialias: true, alpha: true });
    if (!gl) throw new Error('no WebGL 2');
    const program = gl.createProgram();
    for (const [type, text] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]]) {
      const s = gl.createShader(type);
      gl.shaderSource(s, text), gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s) || 'shader');
      gl.attachShader(program, s);
    }
    gl.linkProgram(program), gl.useProgram(program);
    this.u = Object.fromEntries(['turn', 'origin', 'shift', 'mm', 'far', 'size', 'middle', 'eye', 'kind', 'color', 'shade', 'glitter', 'flat_', 'wall'].map((n) => [n, gl.getUniformLocation(program, n)]));

    // The case: millimetres × 1000 and a normal with the openness of the sky, 12 bytes a corner.
    this.body = gl.createVertexArray();
    gl.bindVertexArray(this.body);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    // Unpacked once: whole numbers would need their own scale in the shader.
    const n = this.corners.length / 12, view = new DataView(this.corners.buffer, this.corners.byteOffset), data = new Float32Array(n * 10);
    for (let i = 0; i < n; i++) {
      for (let k = 0; k < 3; k++) data[i * 10 + k] = view.getInt16(i * 12 + k * 2, true) / 1000, data[i * 10 + 3 + k] = view.getInt8(i * 12 + 8 + k) / 127;
      data[i * 10 + 6] = view.getUint8(i * 12 + 11) / 255;
    }
    gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, this.faces, gl.STATIC_DRAW);
    this.layout();
    // Everything else is small and written anew when it is drawn.
    this.loose = gl.createVertexArray();
    gl.bindVertexArray(this.loose);
    this.looseData = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.looseData);
    this.layout();

    this.paper = this.texture();
    this.paperShown = null;
    for (const p of Object.values(this.pictures)) p.texture = null;
    gl.enable(gl.DEPTH_TEST), gl.depthFunc(gl.LEQUAL), gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }

  layout() {
    const gl = this.gl;
    for (const [i, count, at] of [[0, 3, 0], [1, 3, 12], [2, 4, 24]]) gl.enableVertexAttribArray(i), gl.vertexAttribPointer(i, count, gl.FLOAT, false, 40, at);
  }

  texture() {
    const gl = this.gl, t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    for (const [k, v] of [[gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
    return t;
  }

  // The charm's picture; it is there from the frame after it has loaded.
  charm(id) {
    const p = this.pictures[id] ||= { ...charmPicture(id), image: new Image(), texture: null };
    if (!p.image.src) p.image.onload = this.wake, p.image.src = p.src;
    if (!p.texture && p.image.complete && p.image.naturalWidth) {
      p.texture = this.texture();
      this.gl.texImage2D(this.gl.TEXTURE_2D, 0, this.gl.RGBA, this.gl.RGBA, this.gl.UNSIGNED_BYTE, p.image);
      this.gl.generateMipmap(this.gl.TEXTURE_2D);
    }
    return p;
  }

  // The look's two colours, at once or as a blend.
  dress(look, blend) {
    const to = { front: linear(look.front), back: linear(look.back), glitter: [look.glitter ? 1 : 0] };
    this.from = blend ? this.now : to, this.to = to, this.mixed = blend ? 0 : 1;
    if (!blend) this.now = to;
    this.charm(look.charm);
  }

  // The canvas covers the whole page, so the shadow and a swinging charm are never cut off. `page`: its size, and `left` and `top` of
  // the stage on it, in px; `width` and `height` of the stage, `mm` px per millimetre, `middle` where the world's origin is, `eye` and `far` its CSS perspective.
  resize({ page, left, top, mm, middle, eye, far }) {
    const ratio = Math.min(devicePixelRatio || 1, 3);
    this.view = { mm, far, size: page, left, top, middle: [middle[0] + left, middle[1] + top], eye: [eye[0] + left, eye[1] + top] };
    this.canvas.width = Math.round(this.view.size[0] * ratio), this.canvas.height = Math.round(this.view.size[1] * ratio);
    Object.assign(this.canvas.style, { width: `${page[0]}px`, height: `${page[1]}px` });
    // The shadow needs few pixels, and CSS blurs it: that works in every browser and costs little.
    const { canvas: shade } = this.soft;
    shade.width = Math.ceil(page[0] / 3), shade.height = Math.ceil(page[1] / 3);
    Object.assign(shade.style, { width: `${page[0]}px`, height: `${page[1]}px`, filter: `blur(${(BLUR * mm).toFixed(1)}px)` });
  }

  // How the case is held: angles in radians, the rest in px.
  pose({ rx, ry, rz, ty, tz = 0 }) {
    const X = rotate([1, 0, 0], rx, ry, rz), Y = rotate([0, 1, 0], rx, ry, rz), Z = rotate([0, 0, 1], rx, ry, rz);
    this.held = { turn: [...X, ...Y, ...Z], origin: add([0, ty / this.view.mm, tz / this.view.mm], Z, -DEPTH / 2), wall: tz / this.view.mm - WALL };
  }

  // Where a point of the model is, in px on the stage.
  project([x, y, z]) {
    const { turn: t, origin: o } = this.held, { mm, far, middle, eye, left, top } = this.view;
    const at = [0, 1, 2].map((i) => (o[i] + t[i] * x + t[3 + i] * y + t[6 + i] * z) * mm), w = far / (far - at[2]);
    return [0, 1].map((i) => eye[i] + (middle[i] + at[i] - eye[i]) * w - [left, top][i]);
  }

  get busy() { return this.mixed < 1 || Object.values(this.keys).some((k) => k.in !== (k.down ? 1 : 0)); }

  step(ms) {
    for (const k of Object.values(this.keys)) k.in = Math.max(0, Math.min(1, k.in + (k.down ? ms : -ms) / PRESS_MS));
    if (this.mixed < 1) {
      this.mixed = Math.min(1, this.mixed + ms / BLEND_MS);
      const t = this.mixed * this.mixed * (3 - 2 * this.mixed);
      this.now = Object.fromEntries(Object.keys(this.to).map((side) => [side, this.from[side].map((c, i) => c + (this.to[side][i] - c) * t)]));
    }
  }

  begin() {
    const { gl, u, view } = this;
    gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    gl.clearColor(0, 0, 0, 0), gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.uniform1f(u.mm, view.mm), gl.uniform1f(u.far, view.far);
    gl.uniform2fv(u.size, view.size), gl.uniform2fv(u.middle, view.middle), gl.uniform2fv(u.eye, view.eye);
  }

  place({ turn, origin }, shift = [0, 0, 0]) {
    this.gl.uniformMatrix3fv(this.u.turn, false, turn), this.gl.uniform3fv(this.u.origin, origin), this.gl.uniform3fv(this.u.shift, shift);
  }

  part(p, kind, color) {
    const { gl, u } = this, key = this.keys[p.name];
    this.place(this.held, [key ? key.in * PRESS : 0, 0, 0]);
    gl.uniform1i(u.kind, kind), gl.uniform3fv(u.color, color);
    gl.drawElements(gl.TRIANGLES, p.count, gl.UNSIGNED_SHORT, p.start * 2);
  }

  // `data`: ten numbers a corner, as in layout().
  draw(data, kind, color = [1, 1, 1], mode = this.gl.TRIANGLES) {
    const { gl, u } = this;
    gl.uniform1i(u.kind, kind), gl.uniform3fv(u.color, color);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(data), gl.DYNAMIC_DRAW);
    gl.drawArrays(mode, 0, data.length / 10);
  }

  frame(ms, screen, strap) {
    const { gl } = this;
    if (!gl) return;
    this.step(ms);
    this.begin();
    const s = strap.drawn, size = strap.form.strap;
    const cordColor = linear(strap.look.cord || '#f1ebdc');
    const cord = s && [
      [tube(loop(strap.p.slice(0, 2 * strap.knot + 1).map((q) => q.x)), CORD), KIND.cord, cordColor],
      // The stopper, and under it both strands on their way into the charm: the same on every look.
      [stopper(s), KIND.gloss, linear(strap.look.bead)],
      ...[-1, 1].map((side) => [tube([s.knot, add(s.mount, s.Y, 0.15)].map((p) => add(p, s.X, side * CORD * 1.12)), CORD), KIND.cord, cordColor]),
    ];
    gl.disable(gl.BLEND);
    this.shadow(cord, s, size, strap.look.charm);
    gl.depthMask(true);
    gl.bindVertexArray(this.body);
    for (const p of this.parts) {
      gl.uniform1f(this.u.glitter, p.name === 'front' ? this.now.glitter[0] : 0);
      this.part(p, KIND.solid, this.now[p.name] || linear(this.colors[p.name]));
    }
    gl.uniform1f(this.u.glitter, 0);

    gl.bindVertexArray(this.loose);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.looseData);
    this.place(this.held);
    this.draw(inside, KIND.solid, [0.006, 0.007, 0.008]);
    this.draw(socket, KIND.metal, linear('#aeb2b6'));
    gl.bindTexture(gl.TEXTURE_2D, this.paper);
    if (this.paperShown !== screen.shown) {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, screen.ctx.canvas), gl.generateMipmap(gl.TEXTURE_2D);
      this.paperShown = screen.shown;
    }
    this.draw(sheet(PAPER.x - PAPER.edge, PAPER.y - PAPER.edge, PAPER.x + PAPER.edge, PAPER.y + PAPER.edge, PAPER.z), KIND.paper);

    this.place(STILL);
    for (const piece of cord || []) this.draw(...piece);
    // See-through edges last, over what is behind them.
    gl.enable(gl.BLEND), gl.depthMask(false);
    if (s) this.enamel(s, size.charm, strap.look.charm);
    gl.depthMask(true);
  }

  // Everything once more, flattened along the light onto a wall behind, and copied to the canvas of the shadow. Each piece replaces
  // what is there instead of adding to it, so that the shadow stays even where several things cast it.
  shadow(cord, s, size, worn) {
    const { gl, u } = this;
    gl.depthMask(false);
    gl.uniform1i(u.flat_, 1), gl.uniform1f(u.wall, this.held.wall), gl.uniform1f(u.shade, 0);
    gl.bindVertexArray(this.body);
    for (const p of this.parts) this.part(p, KIND.shadow, [0, 0, 0]);
    gl.bindVertexArray(this.loose), gl.bindBuffer(gl.ARRAY_BUFFER, this.looseData);
    this.place(this.held);
    this.draw(inside, KIND.shadow);                    // no light comes through the openings
    this.place(STILL);
    for (const [data] of cord || []) this.draw(data, KIND.shadow);
    if (s) this.enamel(s, size.charm, worn, true);
    gl.uniform1i(u.flat_, 0);
    const { canvas: shade } = this.soft;
    this.soft.clearRect(0, 0, shade.width, shade.height);
    this.soft.drawImage(this.canvas, 0, 0, shade.width, shade.height);
    gl.clear(gl.COLOR_BUFFER_BIT);
  }

  enamel({ X, Y, Z, charm }, size, worn, shadow = false) {
    const { gl, u } = this, p = this.charm(worn);
    if (!p.texture) return;
    gl.bindTexture(gl.TEXTURE_2D, p.texture);
    const side = [1, 3, 5].map((i) => (parseInt(p.ring.slice(i, i + 2), 16) / 255) * 0.72), k = size / 20, near = Z[2] > 0 ? 1 : -1;
    for (let i = 0; i < LAYERS; i++) {
      const depth = near * ENAMEL * (i / (LAYERS - 1) - 0.5), corners = [];
      for (const [a, b] of [[0, 0], [1, 0], [0, 1], [1, 0], [1, 1], [0, 1]]) {
        const at = add(add(add(charm, X, (p.left + a * p.width) * k), Y, (p.top + b * p.height) * k), Z, depth);
        corners.push(...at, ...Z, a, b, 0, 0);
      }
      gl.uniform1f(u.shade, shadow || i < LAYERS - 1 ? 1 : 0);
      this.draw(corners, shadow ? KIND.shadow : KIND.picture, side);
    }
  }

  // Which part is under a point of the stage: 'select', 'switch', 'screen', 'case' or null. Read from a drawing of its own, which the next
  // frame replaces. A finger is allowed to miss a key by a few px.
  pick(x, y, slack = 0) {
    const { gl } = this;
    if (!gl) return null;
    this.begin();
    gl.disable(gl.BLEND);
    gl.bindVertexArray(this.body);
    for (const p of this.parts) this.part(p, KIND.pick, { select: [1, 0, 0], switch: [0, 1, 0] }[p.name] || [0, 0, 1]);
    gl.bindVertexArray(this.loose), gl.bindBuffer(gl.ARRAY_BUFFER, this.looseData);
    this.place(this.held);
    this.draw(sheet(-16, -13, 16, 18, PAPER.z), KIND.pick, [1, 0, 1]);
    const ratio = this.canvas.width / this.view.size[0], pixel = new Uint8Array(4);
    const read = (dx, dy) => {
      gl.readPixels(Math.round((x + dx + this.view.left) * ratio), Math.round((this.view.size[1] - (y + dy + this.view.top)) * ratio), 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
      return pixel[0] > 127 ? (pixel[2] > 127 ? 'screen' : 'select') : pixel[1] > 127 ? 'switch' : pixel[2] > 127 ? 'case' : null;
    };
    const here = read(0, 0);
    if (!slack || here === 'select' || here === 'switch') return here;
    for (let r = 4; r <= slack; r += 4) {
      for (let i = 0; i < 8; i++) {
        const near = read(r * Math.cos(i * Math.PI / 4), r * Math.sin(i * Math.PI / 4));
        if (near === 'select' || near === 'switch') return near;
      }
    }
    return here;
  }
}

function sheet(x0, y0, x1, y1, z) {
  return [[x0, y0], [x1, y0], [x0, y1], [x1, y0], [x1, y1], [x0, y1]].flatMap(([x, y]) => [x, y, z, 0, 0, 1, 1, 0, 0, 0]);
}

// What stands inside the case, dark behind its openings.
const inside = (() => {
  const out = [];
  // The board, the speaker behind the three holes, and the tongue of the USB-C socket.
  for (const [lo, hi] of [[[-16.5, -22.5, 9], [16.5, 18, 14.6]], [[-7.5, 18, 9], [7.5, 23.2, 14]], [[-3.3, -24.4, 9.75], [3.3, -22, 10.45]]]) for (let k = 0; k < 3; k++) {
    const [a, b] = [0, 1, 2].filter((i) => i !== k);
    for (const side of [lo, hi]) {
      const n = [0, 0, 0];
      n[k] = side === hi ? 1 : -1;
      for (const [s, t] of [[lo, lo], [hi, lo], [lo, hi], [hi, lo], [hi, hi], [lo, hi]]) {
        const p = [0, 0, 0];
        p[k] = side[k], p[a] = s[a], p[b] = t[b];
        out.push(...p, ...n, 0.4, 0, 0, 0);
      }
    }
  }
  return out;
})();

// The metal shell of the USB-C socket, 8.9 × 3.2 mm: outside, lip and inside.
const socket = (() => {
  const outline = (r) => Array.from({ length: 41 }, (_, i) => {
    const a = (i / 40) * 2 * Math.PI, c = Math.cos(a), s = Math.sin(a);
    return [c * r + Math.sign(Math.round(c * 1e6)) * 2.85, s * r + 10.1, c, s];
  });
  const ring = (r, y, side, lip) => outline(r).map(([x, z, c, s]) => [x, y, z, ...(lip ? [0, -1, 0] : [c * side, 0, s * side]), 1, 0, 0, 0]);
  return [[ring(1.6, -22, 1), ring(1.6, -25, 1)], [ring(1.6, -25, 0, true), ring(1.3, -25, 0, true)], [ring(1.3, -25, -1), ring(1.3, -22, -1)]].flatMap(mesh);
})();

// A smooth closed curve through the cord's points: out of one opening, round the knot, into the other and back through the case.
function loop(points) {
  const n = points.length, out = [];
  for (let i = 0; i < n; i++) {
    const [a, b, c, d] = [-1, 0, 1, 2].map((k) => points[(i + k + n) % n]);
    for (let j = 0; j < BEND; j++) {
      const t = j / BEND, t2 = t * t, t3 = t2 * t;
      out.push([0, 1, 2].map((k) => 0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t2 + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t3)));
    }
  }
  return [...out, out[0]];
}

function tube(points, r) {
  const rings = [], n = points.length;
  let side = null, along = 0;
  for (let i = 0; i < n; i++) {
    const d = unit(add(points[Math.min(i + 1, n - 1)], points[Math.max(i - 1, 0)], -1));
    // The side is carried along the curve, so the strands do not jump.
    if (!side) side = unit(cross(d, Math.abs(d[2]) < 0.9 ? [0, 0, 1] : [0, 1, 0]));
    side = unit(add(side, d, -(side[0] * d[0] + side[1] * d[1] + side[2] * d[2])));
    const up = cross(d, side);
    if (i) along += Math.hypot(...add(points[i], points[i - 1], -1));
    rings.push(Array.from({ length: SIDES + 1 }, (_, k) => {
      const a = (k / SIDES) * 2 * Math.PI, normal = add(side.map((c) => c * Math.cos(a)), up, Math.sin(a));
      return [...add(points[i], normal, r), ...normal, 1, a, along, 0];
    }));
  }
  return mesh(rings);
}

function ball(at, r) {
  const across = 20, down = 12;
  return mesh(Array.from({ length: down + 1 }, (_, i) => Array.from({ length: across + 1 }, (_, k) => {
    const a = (i / down) * Math.PI, b = (k / across) * 2 * Math.PI;
    const n = [Math.sin(a) * Math.cos(b), Math.cos(a), Math.sin(a) * Math.sin(b)];
    return [...add(at, n, r), ...n, 1, 0, 0, 0];
  })));
}

// A rounded block, lying across the cord: a ball pulled apart to the sides and a little up and down.
function stopper({ knot, X, Y, Z }) {
  const [w, h, d] = STOPPER, flat = ball([0, 0, 0], 1), pull = (n, by) => n * d + Math.max(-1, Math.min(1, n * 2.5)) * (by - d);
  const turn = ([x, y, z]) => add(add(X.map((c) => c * x), Y, y), Z, z);
  for (let i = 0; i < flat.length; i += 10) {
    const n = flat.slice(i + 3, i + 6), at = add(knot, turn([pull(n[0], w), pull(n[1], h), n[2] * d]));
    flat.splice(i, 6, ...at, ...turn(n));
  }
  return flat;
}

function mesh(rings) {
  const out = [];
  for (let i = 0; i + 1 < rings.length; i++) {
    for (let k = 0; k + 1 < rings[i].length; k++) {
      const a = rings[i][k], b = rings[i][k + 1], c = rings[i + 1][k], d = rings[i + 1][k + 1];
      out.push(...a, ...b, ...c, ...b, ...d, ...c);
    }
  }
  return out;
}
