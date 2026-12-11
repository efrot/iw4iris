// Runs an IW4Iris After Effects export (.jsx) against a model of the parts of
// After Effects' scripting objects it uses, then checks what it built:
//
//   * the composition (size, frame rate, duration, first frame),
//   * the camera rig (position > yaw > pitch > camera, one axis each,
//     anchor points at 0, no auto-orient) and its keyframes,
//   * that the 3D camera projects every 3D null exactly onto the null's 2D
//     track (AE camera model: looks along local +Z, X right, Y down;
//     right-handed rotations; a child's transform applies inside its
//     parent's),
//   * that no value is NaN or infinite.
//
//   node tests/js/test_ae_export.js [file.jsx]
// Without an argument it reads the sample the C++ tests write
// (<temp>/iw4iris-sample-motion.jsx).
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const vm = require('vm');

const file = process.argv[2] || path.join(os.tmpdir(), 'iw4iris-sample-motion.jsx');
const source = fs.readFileSync(file, 'utf8');

let failures = 0;
function check(cond, what) {
  if (!cond) {
    failures++;
    console.error('FAIL ' + what);
  }
}

// ------------------------------------------------------------ AE model

class Property {
  constructor(matchName, value) {
    this.matchName = matchName;
    this.value = value;
    this.keys = null;  // [{time, value}]
  }
  setValue(v) { this.value = v; this.keys = null; }
  setValuesAtTimes(times, values) {
    if (!Array.isArray(times) || !Array.isArray(values) || times.length !== values.length)
      throw new Error(this.matchName + ': setValuesAtTimes needs two arrays of the same length');
    this.keys = times.map((t, i) => ({time: t, value: values[i]}));
  }
  valueAtTime(t) {
    if (!this.keys) return this.value;
    // Every frame is keyed: exact match expected.
    const k = this.keys.find(k => Math.abs(k.time - t) < 1e-9);
    if (!k) throw new Error(this.matchName + ': no key at ' + t);
    return k.value;
  }
}

class Group {
  constructor(props) { this.props = props; }
  property(name) {
    if (!(name in this.props)) throw new Error('no property ' + name);
    return this.props[name];
  }
}

let layerCount = 0;
class Layer {
  constructor(kind, name, comp) {
    this.kind = kind;
    this.name = name;
    this.comp = comp;
    this.index = ++layerCount;
    this.parent = null;
    this.threeDLayer = kind === 'camera';
    this.label = 0;
    this.locked = false;
    this.startTime = 0;
    this.autoOrient = 'ALONG_PATH';
    const isNull = kind === 'null';
    this.groups = {
      'ADBE Transform Group': new Group({
        'ADBE Anchor Point': new Property('ADBE Anchor Point', isNull ? [50, 50, 0] : [comp.width / 2, comp.height / 2, 0]),
        'ADBE Position': new Property('ADBE Position', [comp.width / 2, comp.height / 2, 0]),
        'ADBE Orientation': new Property('ADBE Orientation', [0, 0, 0]),
        'ADBE Rotate X': new Property('ADBE Rotate X', 0),
        'ADBE Rotate Y': new Property('ADBE Rotate Y', 0),
        'ADBE Rotate Z': new Property('ADBE Rotate Z', 0),
      }),
    };
    if (kind === 'camera')
      this.groups['ADBE Camera Options Group'] = new Group({
        'ADBE Camera Zoom': new Property('ADBE Camera Zoom', 1000),
        'ADBE Camera Focus Distance': new Property('ADBE Camera Focus Distance', 1000),
      });
  }
  property(name) {
    if (!(name in this.groups)) throw new Error(this.name + ': no group ' + name);
    return this.groups[name];
  }
  moveToEnd() { this.movedToEnd = true; }
}

class Comp {
  constructor(name, w, h, pa, duration, fps) {
    Object.assign(this, {name, width: w, height: h, pixelAspect: pa, duration, frameRate: fps});
    const comp = this;
    this.all = [];
    this.layers = {
      addCamera(name, centre) { const l = new Layer('camera', name, comp); comp.all.push(l); return l; },
      addNull(duration) { const l = new Layer('null', 'Null', comp); l.duration = duration; comp.all.push(l); return l; },
      add(item) { const l = new Layer('footage', item.name, comp); comp.all.push(l); return l; },
    };
  }
  openInViewer() { this.opened = true; }
}

const created = {comps: [], imports: [], alerts: [], undo: 0};
const sandbox = {
  app: {
    project: {
      items: { addComp(...a) { const c = new Comp(...a); created.comps.push(c); return c; } },
      importFile(io) { created.imports.push(io); return {name: 'footage', mainSource: {conformFrameRate: 0}}; },
    },
    beginUndoGroup() { created.undo++; },
    endUndoGroup() { created.undo--; },
  },
  AutoOrientType: {NO_AUTO_ORIENT: 'NO_AUTO_ORIENT', CAMERA_OR_POINT_OF_INTEREST: 'POI', ALONG_PATH: 'ALONG_PATH'},
  ImportOptions: function (f) { this.file = f; this.sequence = false; },
  File: function (p) { this.fsName = p; this.exists = fs.existsSync(p); },
  alert(m) { created.alerts.push(m); },
};
vm.createContext(sandbox);
vm.runInContext(source, sandbox, {filename: path.basename(file)});

// ------------------------------------------------------------ checks

check(created.comps.length === 1, 'one composition');
const comp = created.comps[0];
check(created.undo === 0, 'undo group closed');
check(comp.opened, 'comp opened');
const m = /width = (\d+), height = (\d+), fps = ([\d.]+), duration = ([\d.]+), firstFrame = (-?\d+)/.exec(source);
check(m && comp.width === +m[1] && comp.height === +m[2] && comp.frameRate === +m[3] && comp.duration === +m[4],
      'comp size, rate, duration');
check(comp.displayStartFrame === (m ? +m[5] : NaN), 'comp starts at the first recorded frame');

const byName = n => comp.all.find(l => l.name === n);
const rigPos = byName('IW4Iris camera position');
const rigYaw = byName('IW4Iris camera yaw');
const rigPitch = byName('IW4Iris camera pitch');
const cam = comp.all.find(l => l.kind === 'camera');
check(rigPos && rigYaw && rigPitch && cam, 'rig layers exist');
check(rigYaw.parent === rigPos && rigPitch.parent === rigYaw && cam.parent === rigPitch, 'rig parenting');
check(cam.autoOrient === 'NO_AUTO_ORIENT', 'one-node camera');
for (const l of [rigPos, rigYaw, rigPitch]) {
  const a = l.property('ADBE Transform Group').property('ADBE Anchor Point').value;
  check(l.threeDLayer && a[0] === 0 && a[1] === 0 && a[2] === 0, l.name + ': 3D, anchor at 0');
}
const tr = l => l.property('ADBE Transform Group');
for (const [l, p] of [[rigYaw, 'ADBE Position'], [rigPitch, 'ADBE Position'], [cam, 'ADBE Position']]) {
  const v = tr(l).property(p).value;
  check(v[0] === 0 && v[1] === 0 && v[2] === 0, l.name + ': at its parent');
}
check(tr(cam).property('ADBE Orientation').value.every(v => v === 0), 'camera orientation 0');
// One axis per layer.
check(!tr(rigYaw).property('ADBE Rotate X').keys && !tr(rigYaw).property('ADBE Rotate Z').keys, 'yaw only turns about Y');
check(!tr(rigPitch).property('ADBE Rotate Y').keys && !tr(rigPitch).property('ADBE Rotate Z').keys, 'pitch only about X');
check(!tr(cam).property('ADBE Rotate X').keys && !tr(cam).property('ADBE Rotate Y').keys, 'camera only rolls');

const times = tr(rigPos).property('ADBE Position').keys.map(k => k.time);
check(times.length > 0, 'camera keys');
check(times.every((t, i) => i === 0 || t > times[i - 1]), 'key times ascending');

// Every value finite.
function allFinite(v) { return Array.isArray(v) ? v.every(allFinite) : Number.isFinite(v); }
for (const l of comp.all)
  for (const g of Object.values(l.groups))
    for (const p of Object.values(g.props))
      if (p.keys) check(p.keys.every(k => Number.isFinite(k.time) && allFinite(k.value)), l.name + ' ' + p.matchName + ' finite');

// Right-handed rotations in AE's frame (X right, Y down, Z away); matrices as
// arrays of columns.
const rad = d => d * Math.PI / 180;
function rotX(d) { const c = Math.cos(rad(d)), s = Math.sin(rad(d)); return [[1, 0, 0], [0, c, s], [0, -s, c]]; }
function rotY(d) { const c = Math.cos(rad(d)), s = Math.sin(rad(d)); return [[c, 0, -s], [0, 1, 0], [s, 0, c]]; }
function rotZ(d) { const c = Math.cos(rad(d)), s = Math.sin(rad(d)); return [[c, s, 0], [-s, c, 0], [0, 0, 1]]; }
function mulV(m, v) { return [0, 1, 2].map(i => m[0][i] * v[0] + m[1][i] * v[1] + m[2][i] * v[2]); }
function mulM(a, b) { return b.map(col => mulV(a, col)); }
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

// The camera's world transform at time t, from the rig layers.
function cameraAt(t) {
  const pos = tr(rigPos).property('ADBE Position').valueAtTime(t);
  const r = mulM(mulM(rotY(tr(rigYaw).property('ADBE Rotate Y').valueAtTime(t)),
                      rotX(tr(rigPitch).property('ADBE Rotate X').valueAtTime(t))),
                 rotZ(tr(cam).property('ADBE Rotate Z').valueAtTime(t)));
  const zoom = cam.property('ADBE Camera Options Group').property('ADBE Camera Zoom').valueAtTime(t);
  return {pos, r, zoom};
}

// 3D nulls and their 2D tracks.
let compared = 0, worst = 0;
const twoD = comp.all.filter(l => l.kind === 'null' && / \(2D\)$/.test(l.name));
for (const n2 of twoD) {
  const n3 = byName(n2.name.replace(/ \(2D\)$/, ''));
  check(n3 && n3.threeDLayer, n2.name + ': its 3D null exists');
  if (!n3) continue;
  check(!n2.threeDLayer, n2.name + ': a 2D layer');
  for (const k of tr(n2).property('ADBE Position').keys) {
    const p = tr(n3).property('ADBE Position').valueAtTime(k.time);
    const c = cameraAt(k.time);
    const d = [p[0] - c.pos[0], p[1] - c.pos[1], p[2] - c.pos[2]];
    const local = [dot(d, c.r[0]), dot(d, c.r[1]), dot(d, c.r[2])];
    check(local[2] > 0, n2.name + ': in front of the camera at ' + k.time);
    const sx = comp.width / 2 + c.zoom * local[0] / local[2];
    const sy = comp.height / 2 + c.zoom * local[1] / local[2];
    worst = Math.max(worst, Math.abs(sx - k.value[0]), Math.abs(sy - k.value[1]));
    compared++;
  }
}
check(worst < 0.01, 'the 3D camera puts the nulls on their 2D tracks (worst ' + worst.toFixed(6) + ' px)');

console.log(path.basename(file) + ': ' + comp.all.length + ' layers, ' + times.length + ' frames, ' + compared +
            ' track positions compared, worst ' + worst.toExponential(2) + ' px' +
            (created.alerts.length ? ', alerts: ' + JSON.stringify(created.alerts) : ''));
if (failures) {
  console.error(failures + ' check(s) failed');
  process.exit(1);
}
console.log('OK');
