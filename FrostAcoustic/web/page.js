// FROST ACOUSTIC's window: the checkerboard guitar in 3D, played by clicking a string at a fret.
// The strings are laid on the model by js/guitar-neck.js, the same code Woodshed's STRUM view uses (one copy, from
// FrostMilano origin/main). The plugin (au/AcousticView.mm) talks to this page:
//   page -> plugin  window.webkit.messageHandlers.frostAcoustic.postMessage({cmd:'ready'} | {cmd:'note', key, vel}
//                   (vel 0 lets go) | {cmd:'param', id, value} | {cmd:'gesture', id, begin} | {cmd:'model', ok, why})
//   plugin -> page  frostAcoustic.info(json)  what the body is and what is on which key (bodies.hpp, through the plugin)
//                   frostAcoustic.tick(levels[128], params[5])  ~30 a second: what is sounding, and the knobs
// A sounding string turns white and thicker and shakes, with a white dot on its fret: lightness and shape, never hue alone
// (he is colour-blind).
import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { readNeck, stringLayout, CHECKERBOARD_PAINTED_FRETS } from './guitar-neck.js';
const PAINTED = { 'checkerboard-guitar.glb': CHECKERBOARD_PAINTED_FRETS };   // a model's own painted frets, where measured

const native = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.frostAcoustic;
const post = (m) => { try { if (native) native.postMessage(m); } catch (e) { /* the plugin has gone */ } };
const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const STRING_NAMES = ['low E', 'A', 'D', 'G', 'B', 'high E'];
const noteName = (k) => NAMES[((k % 12) + 12) % 12] + (Math.floor(k / 12) - 1);
const noteNumber = (s) => { const m = /^([A-G])(#?)(-?\d)$/.exec(s); return m ? (Number(m[3]) + 1) * 12 + NAMES.indexOf(m[1] + m[2]) : -1; };
const LIT = 0.012;   // a key this loud (0..1) is sounding

const $ = (id) => document.getElementById(id);
let info = null, touch = 80, levels = new Float32Array(128), params = [0, 0.35, 0.5, 0, 1], dragParam = -1;
const placed = new Map();   // key -> {s, f}: where the window last played it (a note from FL takes the lowest fret)
const state = { modelOk: false, lastKey: -1, plays: 0 };
window.frostAcousticState = state;   // the host test reads it

// ---------------------------------------------------------------- the scene
const stage = $('stage');
const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
renderer.setPixelRatio(Math.min(2, window.devicePixelRatio || 1));
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.setClearColor(0x101217);   // the window's own background
stage.prepend(renderer.domElement);
const canvas = renderer.domElement;
const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(28, 1, 0.01, 50);
scene.add(new THREE.HemisphereLight(0xffffff, 0x2a3340, 1.6));
const sun = new THREE.DirectionalLight(0xffffff, 1.8); sun.position.set(-0.4, 1.2, 1.5); scene.add(sun);
const turn = new THREE.Group(); scene.add(turn);    // the drag turns this
const lay = new THREE.Group(); turn.add(lay);        // the guitar's neck (+y in its own frame) to the left
lay.rotation.z = Math.PI / 2;
const FACE = { yaw: -0.16, pitch: 0.05 };
let yaw = FACE.yaw, pitch = FACE.pitch, fitSize = null;
let neck = null, layout = null, mesh = null, painted = null;
const strings = [];   // {mesh, a, b, r, mat, dot}

const steel = new THREE.Color(0x8d9aa5), white = new THREE.Color(0xffffff);
function buildStrings() {
  const ends = (s) => [new THREE.Vector3(layout.sx(s, neck.bridgeY), neck.bridgeY, layout.sz(neck.bridgeY)),
                       new THREE.Vector3(layout.sx(s, neck.nutY), neck.nutY, layout.sz(neck.nutY))];
  for (let s = 0; s < 6; s++) {
    const [a, b] = ends(s), d = b.clone().sub(a), r = 0.0021 - s * 0.00022;
    const mat = new THREE.MeshBasicMaterial({ color: steel.clone() });
    const m = new THREE.Mesh(new THREE.CylinderGeometry(r, r, d.length(), 10, 1), mat);
    m.position.copy(a).add(b).multiplyScalar(0.5);
    m.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), d.clone().normalize());
    m.userData.home = m.position.clone();
    // the dot on the fret being played: a white disc in a dark ring, drawn over everything
    const dot = new THREE.Group();
    dot.add(new THREE.Mesh(new THREE.CircleGeometry(0.0095, 24), new THREE.MeshBasicMaterial({ color: 0x05070a, depthTest: false })));
    const core = new THREE.Mesh(new THREE.CircleGeometry(0.0064, 24), new THREE.MeshBasicMaterial({ color: 0xffffff, depthTest: false }));
    core.position.z = 0.0002; dot.add(core); dot.renderOrder = 10; dot.children.forEach((c) => (c.renderOrder = 10)); dot.visible = false;
    mesh.add(m); mesh.add(dot);
    strings.push({ mesh: m, a, b, r, mat, dot });
  }
}
// fret f's wire as t (0 the strings' start, 1 the bridge): the painted one where the model's frets were measured, else the ideal one
function wireT(f) {
  if (painted) return f <= 0 ? painted.nut : painted.wires[Math.min(f, painted.wires.length) - 1];
  return (neck.nutY - layout.fretY(f)) / layout.scale;
}
function fretSpot(s, f) {   // where a finger goes for fret f (just behind its wire)
  const t = f <= 0 ? wireT(0) : wireT(f) - 0.3 * (wireT(f) - wireT(f - 1)), y = neck.nutY - t * layout.scale;
  return new THREE.Vector3(layout.sx(s, y), y, layout.sz(y) + 0.003);
}

function fit() {
  const w = stage.clientWidth, h = stage.clientHeight; if (!w || !h) return;
  renderer.setSize(w, h, false); camera.aspect = w / h;
  if (fitSize) {
    const t = Math.tan(THREE.MathUtils.degToRad(camera.fov / 2));
    const dist = Math.max(fitSize.x / (2 * t * camera.aspect), fitSize.y / (2 * t)) * 1.22 + fitSize.z / 2;
    camera.position.set(0, 0, dist); camera.lookAt(0, 0, 0);
  }
  camera.updateProjectionMatrix();
}
new ResizeObserver(fit).observe(stage);

function loadModel(file) {
  painted = PAINTED[file] || null;
  new GLTFLoader().load('./' + file, (g) => {
    g.scene.traverse((o) => { if (!mesh && o.isMesh) mesh = o; });
    if (!mesh) { post({ cmd: 'model', ok: false, why: 'the model has no mesh' }); return; }
    lay.add(g.scene);
    neck = readNeck(mesh.geometry.attributes.position); layout = stringLayout(neck);
    buildStrings();
    turn.rotation.set(0, 0, 0); turn.updateMatrixWorld(true);
    const box = new THREE.Box3().setFromObject(lay), c = box.getCenter(new THREE.Vector3());
    lay.position.sub(c); fitSize = box.getSize(new THREE.Vector3());
    fit();
    $('loading').remove();
    state.modelOk = true; post({ cmd: 'model', ok: true });
  }, undefined, (e) => { $('loading').textContent = 'The guitar model would not load.'; post({ cmd: 'model', ok: false, why: String(e && e.message || e) }); });
}

// ---------------------------------------------------------------- what is sounding, drawn
function placeOf(key) {
  if (!info || !neck) return null;
  if (placed.has(key)) return placed.get(key);
  const h = (info.harmonics || []).find((x) => x.key === key);
  if (h) {   // a harmonic: the string and fret (12, 7 or 5) that make that pitch
    const want = noteNumber(h.label);
    for (let s = 0; s < 6; s++) for (const [f, up] of [[12, 12], [7, 19], [5, 24]]) if (info.tuning[s] + up === want) return { s, f, harmonic: true };
    return null;
  }
  if (key < info.lowKey || key > info.highKey) return null;
  for (let s = 5; s >= 0; s--) { const f = key - info.tuning[s]; if (f >= 0 && f <= info.frets) return { s, f }; }
  return null;
}
function draw(now) {
  if (neck) {
    const loudest = new Array(6).fill(null);
    for (let k = 0; k < 128; k++) {
      if (levels[k] < LIT) continue;
      const p = placeOf(k); if (!p) continue;
      if (!loudest[p.s] || levels[k] > levels[loudest[p.s].key]) loudest[p.s] = { key: k, ...p };
    }
    const t = now / 1000;
    strings.forEach((st, s) => {
      const on = loudest[s], lv = on ? Math.min(1, levels[on.key] * 4) : 0;
      st.mat.color.copy(on ? white : steel);
      const thick = on ? 1.9 : 1; st.mesh.scale.set(thick, 1, thick);
      st.mesh.position.copy(st.mesh.userData.home);
      if (on) st.mesh.position.x += Math.sin(t * 2 * Math.PI * 23 + s) * st.r * 2.2 * lv;   // it shakes while it rings
      st.dot.visible = !!(on && on.f > 0);
      if (st.dot.visible) st.dot.position.copy(fretSpot(s, on.f));
    });
    let top = -1; for (let k = 0; k < 128; k++) if (levels[k] >= LIT && (top < 0 || levels[k] > levels[top])) top = k;
    const n = $('note');
    if (top >= 0) {
      const p = placeOf(top), ex = info && (info.extras || []).find((x) => x.key === top);
      n.innerHTML = ex ? `${ex.label}` : p ? `${noteName(top)}<small>${p.harmonic ? 'harmonic, ' : ''}${STRING_NAMES[p.s]} string, ${p.f ? 'fret ' + p.f : 'open'}</small>` : noteName(top);
    } else n.textContent = '';
  }
  turn.rotation.set(pitch, yaw, 0);
  renderer.render(scene, camera);
}
function loop(now) { draw(now); requestAnimationFrame(loop); }
requestAnimationFrame(loop);

// ---------------------------------------------------------------- clicking a string
const tmp = new THREE.Vector3();
function toScreen(v) { tmp.copy(v); mesh.localToWorld(tmp); tmp.project(camera); const r = canvas.getBoundingClientRect(); return [(tmp.x + 1) / 2 * r.width, (1 - tmp.y) / 2 * r.height]; }
// the string under the pointer (within 12 px of it on screen) and the fret there; null when none
function stringAt(px, py) {
  if (!neck) return null;
  let best = null;
  // each string sampled along its length in 3D and projected: with the guitar turned, the screen is not linear along a string
  const n = 400, p = new THREE.Vector3();
  strings.forEach((st, s) => {
    for (let i = 0; i <= n; i++) {
      const t = i / n, [x, y] = toScreen(p.copy(st.b).lerp(st.a, t)), d = Math.hypot(x - px, y - py);
      if (d < 12 && (!best || d < best.d)) best = { s, t, d };
    }
  });
  if (!best) return null;
  const t = best.t;   // 0 where the strings start (st.b, the nut end), 1 the bridge
  let f = 0;              // past the nut toward the headstock, or over the body: the open string
  if (t > wireT(0) && t <= (painted ? painted.end : wireT(info.frets))) { f = 1; while (f < info.frets && t > wireT(f)) f++; }
  return { s: best.s, f };
}
let playing = -1, drag = null;
function local(e) { const r = canvas.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; }
canvas.addEventListener('pointerdown', (e) => {
  try { canvas.setPointerCapture(e.pointerId); } catch (err) { /* a made-up pointer (the host test) */ }
  const hit = info && info.state === 'ready' ? stringAt(...local(e)) : null;
  if (hit) {
    const key = info.tuning[hit.s] + hit.f;
    placed.set(key, hit); playing = key; state.lastKey = key; state.plays++;
    post({ cmd: 'note', key, vel: touch });
  } else drag = { x: e.clientX, y: e.clientY, yaw, pitch };
});
canvas.addEventListener('pointermove', (e) => {
  if (drag) { yaw = drag.yaw + (e.clientX - drag.x) * 0.008; pitch = Math.max(-1.3, Math.min(1.3, drag.pitch + (e.clientY - drag.y) * 0.008)); return; }
  if (playing < 0) canvas.classList.toggle('over-string', !!(info && stringAt(...local(e))));
});
const letGo = () => { if (playing >= 0) post({ cmd: 'note', key: playing, vel: 0 }); playing = -1; drag = null; };
canvas.addEventListener('pointerup', letGo);
canvas.addEventListener('pointercancel', letGo);
canvas.addEventListener('dblclick', () => { yaw = FACE.yaw; pitch = FACE.pitch; });
// for the host test: where on the page (client px) the finger for string s, fret f goes, and the turn
window.frostAcousticTest = {
  spot(s, f) {   // the middle of fret f's space, on the string itself
    const t = f <= 0 ? 0.85 : (wireT(f) + wireT(f - 1)) / 2, yy = neck.nutY - t * layout.scale;
    const [x, y] = toScreen(new THREE.Vector3(layout.sx(s, yy), yy, layout.sz(yy))), r = canvas.getBoundingClientRect(); return [r.left + x, r.top + y]; },
  turn() { return [yaw, pitch]; },
  table() { return painted; },
  face(y, p) { yaw = y; pitch = p; },
  // a small dark-ringed dot on every computed fret wire of the low and high E strings (to check them against the frets painted on the model)
  // the frets PAINTED on the model, read off a face-on frame: brightness along two lanes between strings (E-A, B-e), where no
  // inlay reaches; a fret wire is a narrow bright line across both. Returns each wire as t (0 = nut, 1 = bridge) and the profile.
  painted() {
    yaw = 0; pitch = 0; draw(performance.now());
    const gl = renderer.getContext(), W = gl.drawingBufferWidth, H = gl.drawingBufferHeight, px = new Uint8Array(W * H * 4);
    gl.readPixels(0, 0, W, H, gl.RGBA, gl.UNSIGNED_BYTE, px);
    const r = canvas.getBoundingClientRect(), k = W / r.width, n = 1600, prof = [];
    const lum = (v) => { tmp.copy(v); mesh.localToWorld(tmp); tmp.project(camera); const x = Math.round((tmp.x + 1) / 2 * W), y = Math.round((tmp.y + 1) / 2 * H); if (x < 0 || y < 0 || x >= W || y >= H) return 0; const i = (y * W + x) * 4; return (px[i] + px[i + 1] + px[i + 2]) / 3; };
    for (let i = 0; i <= n; i++) {
      const t = i / n * 0.8, y = neck.nutY - t * layout.scale;
      prof.push([t, Math.min(lum(new THREE.Vector3(layout.sx(0.5, y), y, layout.sz(y))), lum(new THREE.Vector3(layout.sx(4.5, y), y, layout.sz(y))))]);
    }
    const wires = [], w = Math.round(n * 0.004);
    for (let i = w; i < prof.length - w; i++) {
      let bg = 0; for (let j = -3 * w; j <= 3 * w; j++) bg += prof[Math.max(0, Math.min(prof.length - 1, i + j))][1]; bg /= 6 * w + 1;
      let isMax = true; for (let j = -w; j <= w; j++) if (prof[i + j][1] > prof[i][1]) isMax = false;
      if (isMax && prof[i][1] > bg + 25 && (!wires.length || prof[i][0] - wires[wires.length - 1] > 0.008)) wires.push(+prof[i][0].toFixed(4));
    }
    return { wires, k };
  },
  marks() {
    for (const s of [0, 5]) for (let f = 1; f <= info.frets; f++) {
      const y = neck.nutY - wireT(f) * layout.scale, m = new THREE.Mesh(new THREE.CircleGeometry(f % 12 ? 0.0028 : 0.0045, 12), new THREE.MeshBasicMaterial({ color: f % 12 ? 0xff00ff : 0x00ffff, depthTest: false }));
      m.position.set(layout.sx(s, y), y, layout.sz(y) + 0.004); m.renderOrder = 11; mesh.add(m);
    }
  },
};

// ---------------------------------------------------------------- the controls
document.querySelectorAll('[data-touch]').forEach((b) => b.addEventListener('click', () => {
  touch = Number(b.dataset.touch); document.querySelectorAll('[data-touch]').forEach((x) => x.classList.toggle('on', x === b));
}));
const shown = [(v) => `${v > 0 ? '+' : ''}${v.toFixed(1)} dB`, (v) => `${v.toFixed(2)} s`, (v) => `${Math.round(v * 100)}%`];
document.querySelectorAll('input[data-param]').forEach((inp) => {
  const id = Number(inp.dataset.param);
  inp.addEventListener('pointerdown', () => { dragParam = id; post({ cmd: 'gesture', id, begin: true }); });
  inp.addEventListener('input', () => { params[id] = Number(inp.value); post({ cmd: 'param', id, value: params[id] }); showParams(); });
  inp.addEventListener('change', () => { if (dragParam === id) post({ cmd: 'gesture', id, begin: false }); dragParam = -1; });
});
$('ring').addEventListener('click', () => { params[3] = params[3] >= 0.5 ? 0 : 1; post({ cmd: 'param', id: 3, value: params[3] }); showParams(); });
// IN TUNE (2026-11-23, "keep the untuned as a version"): on, each recording is nudged onto its note; off, exactly as he recorded it
$('tune').addEventListener('click', () => { params[4] = params[4] >= 0.5 ? 0 : 1; post({ cmd: 'param', id: 4, value: params[4] }); showParams(); });
function showParams() {
  document.querySelectorAll('input[data-param]').forEach((inp) => { const id = Number(inp.dataset.param); if (id !== dragParam) inp.value = params[id]; });
  document.querySelectorAll('output[data-out]').forEach((o) => { const id = Number(o.dataset.out); o.textContent = shown[id](params[id]); });
  $('ring').classList.toggle('on', params[3] >= 0.5);
  $('tune').classList.toggle('on', params[4] >= 0.5);
}
showParams();
function keyButtons(row, list) {
  const el = $(row); el.querySelectorAll('button').forEach((b) => b.remove());
  for (const x of list) {
    const b = document.createElement('button'); b.textContent = x.label; b.dataset.key = x.key;
    b.title = noteName(x.key);
    let down = false;
    b.addEventListener('pointerdown', () => { down = true; post({ cmd: 'note', key: x.key, vel: touch }); state.lastKey = x.key; state.plays++; });
    const up = () => { if (down) post({ cmd: 'note', key: x.key, vel: 0 }); down = false; };
    b.addEventListener('pointerup', up); b.addEventListener('pointerleave', up);
    el.appendChild(b);
  }
}

// ---------------------------------------------------------------- from the plugin
window.frostAcoustic = {
  info(j) {
    const first = !info; info = j;
    $('bodyName').textContent = String(j.name || '').toUpperCase();
    const st = $('status'); st.classList.toggle('bad', j.state === 'missing');
    const where = j.folder ? j.folder.replace(/^.*?\/Music\//, '~/Music/') : '';
    st.textContent = j.state === 'ready' ? `${j.files} of his recordings, ${Math.round(j.seconds)} s, from ${where}`
      : j.state === 'loading' ? 'Loading his recordings…' : `⚠ ${j.why || 'The recordings did not load.'}`;
    if (first) { keyButtons('extras', j.extras || []); keyButtons('harmonics', j.harmonics || []); loadModel(j.model || 'checkerboard-guitar.glb'); }
  },
  tick(lv, ps) {
    for (let k = 0; k < 128; k++) levels[k] = lv[k] || 0;
    if (ps) { for (let i = 0; i < ps.length; i++) if (i !== dragParam) params[i] = ps[i]; showParams(); }
    document.querySelectorAll('button[data-key]').forEach((b) => b.classList.toggle('lit', levels[Number(b.dataset.key)] >= LIT));
    draw(performance.now());
  },
};
if (native) post({ cmd: 'ready' });
else { $('status').textContent = 'Open it in FL Studio to play (this is the page on its own).'; loadModel('checkerboard-guitar.glb');
  info = { state: 'page', tuning: [40, 45, 50, 55, 59, 64], frets: 20, lowKey: 36, highKey: 95, extras: [], harmonics: [] }; }
