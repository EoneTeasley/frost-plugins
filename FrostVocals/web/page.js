// FROST VOCALS' window: an ice cave where each effect is a thing standing in the cave (his pick, 2026-11-25: the
// ice-cave booth concept, "a realistic meshy one then make it in our 3d engine").
//   the studio mic in the middle (a Meshy model) on an ice pedestal: it glows with the voice coming in
//   TUNE    a tuning fork that shakes as hard as it is pulling the note, with the note it heard and the note it sings
//   FILTER  a frosted pane with the band the voice is cut to drawn on it
//   DOUBLE  copies of the mic carved in ice, two or four, spread as wide as WIDTH
//   ECHO    a window onto an ice canyon: a ring goes out on every repeat, at the song's tempo
//   REVERB  the gothic ice corridor behind the cave, its far gate the ice arch (a Meshy model): it fills with light, and
//           its air turns pale, as the reverb rises
//   DEEP    a tall silver mirror: the voice's light in its glass sinks lower, and the glass goes darker, the deeper the pitch
//   TELEPHONE  an old rotary phone on a block of ice: its handset rattles in the cradle with the voice
//   COMPRESSOR a bench vise with a block of ice in its jaws: the jaws close on it as hard as the voice is being squeezed,
//           the dB it is squeezed by over it
// An effect that is off goes dark (its thing in the cave dims) and its plate says OFF with an x; on, the plate is white with a dot. The one you are
// setting has a white frame and a pointer. Lightness and shape, never hue alone (he is colour-blind).
// The plugin (au/VocalsView.mm) talks to this page:
//   page -> plugin  window.webkit.messageHandlers.frostVocals.postMessage({cmd:'ready'} | {cmd:'param', id, value} |
//                   {cmd:'gesture', id, begin} | {cmd:'preset', n} | {cmd:'model', ok, why})
//   plugin -> page  frostVocals.info({params, slots, starts})   the knob table (src/frostvocals.hpp, one source)
//                   frostVocals.tick([[id, value, words]...], meters)   ~30 a second
import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { mergeVertices } from 'three/addons/utils/BufferGeometryUtils.js';   // shipped with GLTFLoader (build.sh copies it)

const native = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.frostVocals;
const post = (m) => { try { if (native) native.postMessage(m); } catch (e) { /* the plugin has gone */ } };
const $ = (id) => document.getElementById(id);
const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const noteName = (m) => { const k = Math.round(m); return NAMES[((k % 12) + 12) % 12] + (Math.floor(k / 12) - 1); };
const S = { TUNE: 0, FILTER: 1, DOUBLE: 2, ECHO: 3, REVERB: 4, DEEP: 5, PHONE: 6, COMP: 7, OUT: 9 };
const ABOUT = {   // one short line each (the knobs say the rest)
  0: 'Snaps each note to the key. INSTANT is the robot snap.',
  1: 'Cuts the voice to a band. BOOM, BOX and HONK shape its tone.',
  2: 'Copies of the voice, spread wide.',
  3: 'Repeats in time with FL.',
  4: 'The room the voice rings in.',
  5: 'The whole voice moved down, like a slowed-down record.',
  6: 'An old phone or a radio: no lows, no highs, a little broken.',
  7: 'Evens the voice out: the loud parts pressed down.',
};

let info = null, selected = S.TUNE, dragParam = -1;
const value = new Map(), words = new Map(), byId = new Map();
let meters = { in: 0, out: 0, voiced: 0, heard: 0, sung: 0, echo: 0.25, preset: -1 };
const state = { ready: false, micOk: false, archOk: false, modelOk: false, frames: 0, selected, rings: 0 };
window.frostVocalsState = state;
const idOf = (slot, name) => { if (!info) return -1; const p = info.params.find((q) => q.slot === slot && q.name === name); return p ? p.id : -1; };
const val = (slot, name, d = 0) => { const id = idOf(slot, name); return value.has(id) ? value.get(id) : d; };
// solo (Frost: Tune, Frost: Vocal Double): the one block this plugin is; every other station is not there
const solo = () => (info && info.solo >= 0 ? info.solo : -1);
const isOn = (slot) => (solo() >= 0 && slot !== solo() ? false : val(slot, 'On', solo() >= 0 ? 1 : 0) >= 0.5);

// ------------------------------------------------------------------------------------------------ the scene
const stage = $('stage');
const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
renderer.setPixelRatio(Math.min(2, window.devicePixelRatio || 1));
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.ACESFilmicToneMapping; renderer.toneMappingExposure = 1.0;
renderer.shadowMap.enabled = true; renderer.shadowMap.type = THREE.PCFSoftShadowMap;
renderer.setClearColor(0x0b0d10);
stage.prepend(renderer.domElement);
const canvas = renderer.domElement;
const scene = new THREE.Scene();
// the air: neutral grey-ice, never navy (his rule); it turns pale toward the lit corridor as the reverb rises (draw())
const FOG_DARK = new THREE.Color(0x131a21), FOG_PALE = new THREE.Color(0xafc4d5);
scene.fog = new THREE.FogExp2(0x131a21, 0.03);
const camera = new THREE.PerspectiveCamera(42, 2.5, 0.05, 80);
const HOME = { pos: new THREE.Vector3(0, 2.6, 6.6), look: new THREE.Vector3(0, 1.5, -2.2) };   // high enough that the mic stands below the corridor's light
// where each station stands (x, z): picked so no station stands over another's plate on the 1200 x 496 stage at this
// lens (checked by projecting each one's shape and plate, then in the window test's photos). Three left of the mic, four right.
const SPOT = { 0: [-3.68, 1.39], 5: [-2.64, 1.23], 1: [-1.64, 0.21], 2: [1.98, -2.65], 6: [2.76, -0.17], 3: [5.36, -2.52], 7: [5.0, 0.36] };
// each turned toward the camera; the mirror halfway between the camera and the mic, so the mic is what it shows
const facing = (slot, camX = 0, camZ = HOME.pos.z) => {
  const [x, z] = SPOT[slot], cam = Math.atan2(camX - x, camZ - z);
  if (slot !== 5) return cam * 0.85;
  const mic = Math.atan2(0 - x, 0.9 - z); return Math.atan2(Math.sin(cam) + Math.sin(mic), Math.cos(cam) + Math.cos(mic));
};
const spot = (slot) => [slot, SPOT[slot][0], SPOT[slot][1], facing(slot)];
let yaw = 0, pitch = 0;

// a small seeded noise for the ice (value noise, three octaves): the same cave every time it opens
function hash(x, y, z) { const s = Math.sin(x * 127.1 + y * 311.7 + z * 74.7) * 43758.5453; return s - Math.floor(s); }
function vnoise(x, y, z) {
  const xi = Math.floor(x), yi = Math.floor(y), zi = Math.floor(z), xf = x - xi, yf = y - yi, zf = z - zi;
  const f = (t) => t * t * (3 - 2 * t), u = f(xf), v = f(yf), w = f(zf); let r = 0;
  for (let dx = 0; dx < 2; dx++) for (let dy = 0; dy < 2; dy++) for (let dz = 0; dz < 2; dz++)
    r += hash(xi + dx, yi + dy, zi + dz) * (dx ? u : 1 - u) * (dy ? v : 1 - v) * (dz ? w : 1 - w);
  return r;
}
const fbm = (x, y, z) => vnoise(x, y, z) * 0.55 + vnoise(x * 2.1, y * 2.1, z * 2.1) * 0.3 + vnoise(x * 4.3, y * 4.3, z * 4.3) * 0.15;

// the light the ice reflects: a dark cave with a bright tunnel mouth and a cold lamp overhead, baked once (PMREM)
function caveEnvironment() {
  const env = new THREE.Scene();
  const sky = new THREE.Mesh(new THREE.SphereGeometry(10, 32, 16), new THREE.MeshBasicMaterial({ side: THREE.BackSide, color: 0x121518 }));
  env.add(sky);
  const lamp = (w, h, x, y, z, c) => { const m = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ color: c, side: THREE.DoubleSide })); m.position.set(x, y, z); m.lookAt(0, 0, 0); env.add(m); };
  lamp(5, 3, 0, 2, -9, 0xf2f6f9); lamp(6, 2, 0, 9, 0, 0xc6d0d8); lamp(3, 6, -9, 1, 2, 0x3c444c); lamp(3, 6, 9, 1, 2, 0x3c444c); lamp(8, 2, 0, -9, 0, 0x0e141b);
  const pm = new THREE.PMREMGenerator(renderer), rt = pm.fromScene(env, 0.02); pm.dispose();
  return rt.texture;
}
scene.environment = caveEnvironment();

// ice: pale and glossy where the light catches it, deep blue-grey in the hollows (vertex colours from the carving)
const iceMat = (o = {}) => new THREE.MeshPhysicalMaterial({ color: 0xc3d7e7, roughness: 0.24, metalness: 0, clearcoat: 1, clearcoatRoughness: 0.12,
  envMapIntensity: 1.5, emissive: 0x0d1114, ...o });
// polished silver: the cave is dark, so full chrome only mirrors the dark and reads black; part metal, part glaze
const chrome = new THREE.MeshPhysicalMaterial({ color: 0xe9eff5, metalness: 0.7, roughness: 0.26, clearcoat: 1, clearcoatRoughness: 0.08, envMapIntensity: 2.8 });

// the vault: a half-ellipse arch of ice carried back into the hill, closed at the back, carved by noise
const W = 7.4, H = 5.0, BACK = -8.2, FRONT = 7.5;
function buildVault() {
  const cols = 150, rows = 70, pos = [], col = [], idx = [];
  for (let r = 0; r <= rows; r++) {
    const z = FRONT + (BACK - FRONT) * (r / rows);
    for (let c = 0; c <= cols; c++) {
      const t = Math.PI * (c / cols), nx = Math.cos(t), ny = Math.sin(t);
      let x = W * nx, y = H * ny;
      const n = fbm(x * 0.55, y * 0.35 + z * 0.1, z * 0.55), drip = fbm(x * 1.6, y * 0.18, z * 1.6);
      const d = (n - 0.5) * 1.5 + (drip - 0.5) * 0.9 * ny;   // icy lumps, and drips running down
      x -= nx * d; y -= ny * d * 0.8; y = Math.max(0, y);
      pos.push(x, y, z);
      const k = Math.pow(THREE.MathUtils.clamp(0.34 + (n - 0.5) * 2.2 + (drip - 0.5) * 1.0, 0.02, 1), 1.6);   // dark rock under pale frost
      col.push(0.08 + 0.7 * k, 0.11 + 0.76 * k, 0.16 + 0.8 * k);   // colder than before: concept B's frost leans to ice
    }
  }
  for (let r = 0; r < rows; r++) for (let c = 0; c < cols; c++) { const a = r * (cols + 1) + c, b = a + cols + 1; idx.push(a, b, a + 1, b, b + 1, a + 1); }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3)); g.setIndex(idx);
  g.computeVertexNormals();
  const vault = new THREE.Mesh(g, iceMat({ vertexColors: true, side: THREE.BackSide, roughness: 0.32 })); vault.receiveShadow = true;
  scene.add(vault);
  // the back wall: a dense grid (so the noise is smooth, not long creased triangles), with the corridor's pointed mouth
  // cut out of it: the triangles whose middle falls inside the mouth are left out
  const cols2 = 170, rows2 = 70, WW = 2 * W + 2, HH = H + 1, wp = [], wc = [], wi = [];
  for (let r = 0; r <= rows2; r++) for (let c = 0; c <= cols2; c++) {
    const x = -WW / 2 + WW * c / cols2, y = HH * r / rows2, n = fbm(x * 0.6, y * 0.6, 3.3), m = fbm(x * 2.2, y * 1.1, 8.1), kk = Math.pow(THREE.MathUtils.clamp(0.3 + (n - 0.5) * 2.2 + (m - 0.5) * 0.9, 0.02, 1), 1.6);
    const rim = Math.max(0, 1 - Math.abs(mouthEdge(x, y)) / 0.6);   // held flat at the mouth so it meets the corridor
    wp.push(x, y, ((n - 0.5) * 1.1 + (m - 0.5) * 0.35) * (1 - rim)); wc.push(0.09 + 0.74 * kk, 0.11 + 0.77 * kk, 0.14 + 0.8 * kk);
  }
  // the cut: inside corners move onto the edge (straight out from the mouth's middle) and a triangle is left out only
  // when all three corners were inside, so the edge is smooth, not stair-stepped
  const inside = []; for (let i = 0; i < wp.length / 3; i++) inside.push(mouthEdge(wp[i * 3], wp[i * 3 + 1]) < 0);
  for (let i = 0; i < inside.length; i++) if (inside[i]) {
    const x = wp[i * 3], y = wp[i * 3 + 1], ox = 0, oy = 1.2; let lo = 0, hi = 4;
    for (let it = 0; it < 30; it++) { const t = (lo + hi) / 2; if (mouthEdge(ox + (x - ox) * t, oy + (y - oy) * t) < 0) lo = t; else hi = t; }
    const px = ox + (x - ox) * hi, py = Math.max(0, oy + (y - oy) * hi);
    if (Math.hypot(px - x, py - y) < 0.35) { wp[i * 3] = px; wp[i * 3 + 1] = py; wp[i * 3 + 2] = 0; }
  }
  const tri = (p, q, r) => { if (!(inside[p] && inside[q] && inside[r])) wi.push(p, q, r); };
  for (let r = 0; r < rows2; r++) for (let c = 0; c < cols2; c++) { const a = r * (cols2 + 1) + c, b = a + cols2 + 1; tri(a, a + 1, b); tri(b, a + 1, b + 1); }
  const wg = new THREE.BufferGeometry(); wg.setAttribute('position', new THREE.Float32BufferAttribute(wp, 3)); wg.setAttribute('color', new THREE.Float32BufferAttribute(wc, 3)); wg.setIndex(wi); wg.computeVertexNormals();
  const wall = new THREE.Mesh(wg, iceMat({ vertexColors: true, roughness: 0.3, side: THREE.DoubleSide })); wall.position.z = BACK + 0.3; wall.receiveShadow = true; scene.add(wall);
}
// the corridor's cross-section: straight ice walls, then a pointed (gothic) vault. MOUTH_A is the half width, MOUTH_S
// where the walls turn into the vault, MOUTH_TOP its peak. mouthEdge(x, y) < 0 inside the mouth, > 0 outside (in metres,
// roughly), so the wall can be cut and held flat along it.
const MOUTH_A = 2.15, MOUTH_S = 2.5, MOUTH_TOP = 4.55, CORRIDOR = 17;
function vaultY(ax) { const t = (2 / Math.PI) * Math.acos(Math.min(1, Math.pow(Math.min(1, ax / MOUTH_A), 1 / 0.85))); return MOUTH_S + (MOUTH_TOP - MOUTH_S) * Math.sin(t * Math.PI / 2); }
function mouthEdge(x, y) {
  const ax = Math.abs(x); if (ax >= MOUTH_A) return ax - MOUTH_A;
  const top = vaultY(ax); return y < top ? -Math.min(MOUTH_A - ax, top - y) : y - top;
}
function profile(n) {   // points along the cross-section, left floor -> peak -> right floor
  const pts = [];
  for (let i = 0; i <= n; i++) {
    const u = i / n, side = u < 0.5 ? -1 : 1, v = u < 0.5 ? u * 2 : (1 - u) * 2;   // v: 0 at the floor, 1 at the peak
    if (v < 0.4) pts.push([side * MOUTH_A, MOUTH_S * v / 0.4]);
    else { const t = (v - 0.4) / 0.6; pts.push([side * MOUTH_A * Math.pow(Math.cos(t * Math.PI / 2), 0.85), MOUTH_S + (MOUTH_TOP - MOUTH_S) * Math.sin(t * Math.PI / 2)]); }
  }
  return pts;
}
// THE CORRIDOR behind the cave: a long gothic hall of ice (concept B), ribbed every 1.7 m, its far end full of light.
// The REVERB lights it: the light down it, and the fog in it turning pale, follow the reverb's WET and ROOM SIZE.
let corridorLights = [], corridorGlow, corridorGlowMat, corridorParts = [];
function buildCorridor() {
  const z0 = BACK + 0.3, z1 = BACK - CORRIDOR, prof = profile(90), rows = 80, pos = [], col = [], idx = [];
  for (let r = 0; r <= rows; r++) {
    const z = z0 + (z1 - z0) * r / rows;
    prof.forEach(([x, y], i) => {
      const n = fbm(x * 0.8 + 11, y * 0.6, z * 0.5), inward = (n - 0.5) * 0.35 * Math.min(1, y / 0.5 + 0.2);
      const len = Math.hypot(x, y - MOUTH_S * 0.6) || 1;
      pos.push(x - x / len * inward, Math.max(0, y - (y - MOUTH_S * 0.6) / len * inward), z);
      const k = 0.55 + n * 0.45; col.push(0.66 + 0.34 * k, 0.72 + 0.28 * k, 0.78 + 0.22 * k);
    });
  }
  const pc = prof.length;
  for (let r = 0; r < rows; r++) for (let i = 0; i < pc - 1; i++) { const a = r * pc + i, b = a + pc; idx.push(a, b, a + 1, b, b + 1, a + 1); }
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3)); g.setIndex(idx); g.computeVertexNormals();
  const hall = new THREE.Mesh(g, iceMat({ vertexColors: true, side: THREE.DoubleSide, roughness: 0.2 })); hall.receiveShadow = true; scene.add(hall); corridorParts.push(hall);
  // the ribs: an ice tube along the cross-section, and a pillar foot each side
  const rib = iceMat({ roughness: 0.12, emissive: 0x1a2026 });
  for (let z = z0 - 0.9; z > z1 + 0.5; z -= 1.7) {
    const curve = new THREE.CatmullRomCurve3(profile(40).map(([x, y]) => new THREE.Vector3(x * 0.96, Math.min(y, MOUTH_TOP - 0.06), z)));
    const t = new THREE.Mesh(new THREE.TubeGeometry(curve, 60, 0.09, 8, false), rib); scene.add(t); corridorParts.push(t);
    for (const s of [-1, 1]) { const f = new THREE.Mesh(new THREE.CylinderGeometry(0.16, 0.22, 0.5, 10), rib); f.position.set(s * MOUTH_A * 0.94, 0.25, z); scene.add(f); }
  }
  // its floor: the cave's polished ice runs on down it (darker, 2026-11-25 review: the lit floor read as a white sheet)
  const fl = new THREE.Mesh(new THREE.PlaneGeometry(2 * MOUTH_A, CORRIDOR), new THREE.MeshPhysicalMaterial({ color: 0x5f6a74, roughness: 0.16, clearcoat: 1, clearcoatRoughness: 0.04, envMapIntensity: 1.0 }));
  fl.rotation.x = -Math.PI / 2; fl.position.set(0, 0.004, (z0 + z1) / 2); fl.receiveShadow = true; scene.add(fl); corridorParts.push(fl);
  // the light at the far end
  const c = document.createElement('canvas'); c.width = c.height = 256; const gc = c.getContext('2d');
  const rg = gc.createRadialGradient(128, 150, 4, 128, 150, 140); rg.addColorStop(0, '#ffffff'); rg.addColorStop(0.35, '#e8f0f6'); rg.addColorStop(0.75, '#9eabb6'); rg.addColorStop(1, '#4c565f');
  gc.fillStyle = rg; gc.fillRect(0, 0, 256, 256);
  corridorGlowMat = new THREE.MeshBasicMaterial({ map: new THREE.CanvasTexture(c), fog: false });
  corridorGlowMat.map.colorSpace = THREE.SRGBColorSpace;
  corridorGlow = new THREE.Mesh(new THREE.PlaneGeometry(2 * MOUTH_A + 0.4, MOUTH_TOP + 0.3), corridorGlowMat); corridorGlow.position.set(0, (MOUTH_TOP + 0.3) / 2, z1 + 0.05); scene.add(corridorGlow);
  for (const [z, base] of [[z0 - 2.5, 1], [z0 - 8, 1.3], [z1 + 2, 1.8]]) { const l = new THREE.PointLight(0xe9f1f7, 8, 11, 1.4); l.position.set(0, 3.2, z); l.userData.base = base; scene.add(l); corridorLights.push(l); }
}
// the floor: polished ice over pale stone (concept B), cracks frozen into it; it mirrors the cave (its environment is
// the cave itself, baked once the models are in: see the end of the build)
function buildFloor() {
  const c = document.createElement('canvas'); c.width = c.height = 1024; const g = c.getContext('2d');
  g.fillStyle = '#343c44'; g.fillRect(0, 0, 1024, 1024);
  for (let i = 0; i < 2600; i++) { const v = 44 + Math.floor(hash(i, 1, 2) * 44); g.fillStyle = `rgba(${v},${v + 6},${v + 11},0.45)`; const r = 4 + hash(i, 3, 4) * 30; g.beginPath(); g.arc(hash(i, 5, 6) * 1024, hash(i, 7, 8) * 1024, r, 0, 7); g.fill(); }
  g.strokeStyle = 'rgba(214,226,236,0.42)'; g.lineWidth = 2;
  for (let k = 0; k < 46; k++) { let x = hash(k, 9, 1) * 1024, y = hash(k, 2, 9) * 1024; g.beginPath(); g.moveTo(x, y); for (let s = 0; s < 9; s++) { x += (hash(k, s, 3) - 0.5) * 120; y += (hash(k, s, 4) - 0.5) * 120; g.lineTo(x, y); } g.stroke(); }
  const tex = new THREE.CanvasTexture(c); tex.colorSpace = THREE.SRGBColorSpace; tex.wrapS = tex.wrapT = THREE.RepeatWrapping; tex.repeat.set(3, 3); tex.anisotropy = 8;
  const floor = new THREE.Mesh(new THREE.PlaneGeometry(2 * W + 2, FRONT - BACK + 2), new THREE.MeshPhysicalMaterial({ map: tex, roughness: 0.16, metalness: 0, clearcoat: 1, clearcoatRoughness: 0.02, envMapIntensity: 1.7 }));
  floor.rotation.x = -Math.PI / 2; floor.position.z = (FRONT + BACK) / 2; floor.receiveShadow = true; scene.add(floor);
  // the rug under the mic: dark, a silver border and a lattice (concept B)
  const rc = document.createElement('canvas'); rc.width = 768; rc.height = 512; const r = rc.getContext('2d');
  r.fillStyle = '#1c2125'; r.fillRect(0, 0, 768, 512);
  r.strokeStyle = 'rgba(200,210,218,0.55)'; r.lineWidth = 3;
  for (const m of [14, 34]) r.strokeRect(m, m, 768 - 2 * m, 512 - 2 * m);
  r.strokeStyle = 'rgba(170,182,192,0.3)'; r.lineWidth = 2;
  for (let x = -512; x < 768 + 512; x += 48) { r.beginPath(); r.moveTo(x, 48); r.lineTo(x + 416, 464); r.stroke(); r.beginPath(); r.moveTo(x + 416, 48); r.lineTo(x, 464); r.stroke(); }
  r.clearRect(0, 0, 768, 46); r.clearRect(0, 466, 768, 46); r.clearRect(0, 0, 46, 512); r.clearRect(722, 0, 46, 512);
  r.fillStyle = '#1c2125'; r.fillRect(0, 0, 768, 46); r.fillRect(0, 466, 768, 46); r.fillRect(0, 0, 46, 512); r.fillRect(722, 0, 46, 512);
  r.strokeStyle = 'rgba(200,210,218,0.55)'; r.lineWidth = 3; for (const m of [14, 34]) r.strokeRect(m, m, 768 - 2 * m, 512 - 2 * m);
  const rt = new THREE.CanvasTexture(rc); rt.colorSpace = THREE.SRGBColorSpace; rt.anisotropy = 8;
  const rug = new THREE.Mesh(new THREE.PlaneGeometry(3.3, 2.2), new THREE.MeshStandardMaterial({ map: rt, roughness: 0.95 }));
  rug.rotation.x = -Math.PI / 2; rug.position.set(0, 0.006, 1.05); rug.receiveShadow = true; scene.add(rug);
}
// icicles: one instanced cone. A thick fringe hangs from the cave's roof and the front of the vault (concept B), and a
// row along the corridor's ribs
function buildIcicles() {
  // a carrot, root at y = 0 and tip at y = -1: fat where it hangs, a long thin drip, rippled like ice that froze in runs
  const prof = []; for (let i = 0; i <= 14; i++) { const t = i / 14; prof.push(new THREE.Vector2(Math.max(0.002, Math.pow(1 - t, 1.7) * (1 + 0.14 * Math.sin(t * 26))), -t)); }
  const geo = new THREE.LatheGeometry(prof.reverse(), 9);
  const pa = geo.attributes.position; for (let i = 0; i < pa.count; i++) { const y = pa.getY(i); pa.setX(i, pa.getX(i) * (1 + 0.18 * Math.sin(y * 19))); pa.setZ(i, pa.getZ(i) * (1 + 0.15 * Math.cos(y * 13))); }
  geo.computeVertexNormals();
  const n = 1100, mesh = new THREE.InstancedMesh(geo, iceMat({ roughness: 0.08, transparent: true, opacity: 0.93, emissive: 0x1b2127 }), n), m = new THREE.Matrix4();
  let k = 0;
  const put = (x, y, z, len, r) => { if (k < n) { m.compose(new THREE.Vector3(x, y, z), new THREE.Quaternion(), new THREE.Vector3(r, len, r)); mesh.setMatrixAt(k++, m); } };
  for (let i = 0; i < 12000 && k < 760; i++) {   // the cave's roof: thicker and longer toward the front
    const t = 0.05 + 0.9 * hash(i, 11, 3), z = BACK + 0.6 + (FRONT - 1.2 - BACK) * Math.pow(hash(i, 4, 17), 0.7);
    // only where the roof is overhead: on the steep sides a root 4% in from the wall floated in the air, its flat top showing
    if (Math.sin(Math.PI * t) < 0.72) continue;
    const x = W * Math.cos(Math.PI * t) * 0.975, y = H * Math.sin(Math.PI * t) * 0.975 - 0.05;
    const front = Math.max(0, (z - 1) / (FRONT - 1));
    // tips stay up in the roof, higher the nearer the camera (long ones in front hung to the floor as pillars, 2026-11-25)
    const len = Math.min(0.35 + Math.pow(hash(i, 8, 2), 1.5) * (1.3 + 1.2 * front), y - (2.3 + 1.6 * front));
    if (len < 0.2) continue; put(x, y, z, len, 0.05 + 0.08 * hash(i, 6, 6) * (1 + 0.3 * front));
  }
  for (let i = 0; i < 500 && k < 920; i++) {   // the top edge of the back wall and round the corridor's mouth
    const x = (hash(i, 21, 5) - 0.5) * 2 * (W + 0.5), top = Math.abs(x) < MOUTH_A ? vaultY(Math.abs(x)) : H * Math.sqrt(Math.max(0, 1 - (x / W) ** 2)) - 0.1;
    if (top < 1.6) continue;
    put(x, top, BACK + 0.45 + hash(i, 22, 5) * 0.3, 0.25 + Math.pow(hash(i, 23, 5), 1.5) * 1.3, 0.06 + 0.08 * hash(i, 24, 5));
  }
  for (let z = BACK - 0.9; z > BACK - CORRIDOR + 1; z -= 1.7) for (let j = 0; j < 9 && k < n; j++) {   // along the ribs
    const u = (j + 0.5) / 9, ax = MOUTH_A * 0.92 * Math.abs(1 - 2 * u), x = (u < 0.5 ? -1 : 1) * ax;
    put(x, vaultY(ax) - 0.08, z, 0.2 + hash(j, Math.round(z * 10), 7) * 0.5, 0.035 + 0.03 * hash(j, 3, Math.round(z * 10)));
  }
  mesh.count = k; scene.add(mesh);
}
// lights: a cold lamp over the mic (the one that casts shadows), soft fills, and the corridor's own (buildCorridor)
function buildLights() {
  scene.add(new THREE.HemisphereLight(0xd3e2ef, 0x13181d, 0.5));
  const key = new THREE.SpotLight(0xf4f8fb, 80, 16, 0.55, 0.6, 1.5); key.position.set(0.6, 6.2, 3.4); key.target.position.set(0, 0.8, 0.6);
  key.castShadow = true; key.shadow.mapSize.set(1024, 1024); key.shadow.bias = -0.0004; scene.add(key, key.target);
  const fillL = new THREE.PointLight(0xc3ccd4, 8, 12, 1.8); fillL.position.set(-4.5, 3.2, 3.5); scene.add(fillL);
  const fillR = new THREE.PointLight(0xc3ccd4, 8, 12, 1.8); fillR.position.set(4.5, 3.2, 3.5); scene.add(fillR);
}
// a low block of ice for a station to stand on
function plinth(w, h, d) {
  const g = new THREE.BoxGeometry(w, h, d, 10, 4, 10), p = g.attributes.position;
  for (let i = 0; i < p.count; i++) { const x = p.getX(i), y = p.getY(i), z = p.getZ(i), n = fbm(x * 3 + 7, y * 3, z * 3) - 0.5; p.setXYZ(i, x + n * 0.06, y + (y > 0 ? n * 0.04 : 0), z + n * 0.06); }
  g.computeVertexNormals(); g.translate(0, h / 2, 0);
  const m = new THREE.Mesh(g, iceMat({ color: 0x9fadb9, roughness: 0.2, emissive: 0x080a0c })); m.castShadow = m.receiveShadow = true; m.userData.plinth = true;
  // frozen drips over its top edge, down the front and sides (concept B's blocks); seeded by its size
  const dg = new THREE.ConeGeometry(1, 1, 6); dg.rotateX(Math.PI); dg.translate(0, -0.5, 0);   // base at 0, tip at -1
  const drip = iceMat({ color: 0xdfe7ee, roughness: 0.06, emissive: 0x1b2127 }), seed = Math.round(w * 13 + d * 7 + h * 3);
  for (let i = 0; i < 26; i++) {
    const side = i % 3, u = hash(i, seed, 1) - 0.5, len = 0.05 + Math.pow(hash(i, seed, 2), 2) * Math.min(h * 0.75, 0.28), r = 0.016 + 0.018 * hash(i, seed, 3);
    const c = new THREE.Mesh(dg, drip); c.scale.set(r, len, r);
    if (side === 0) c.position.set(u * w * 0.94, h, d / 2 + 0.012); else c.position.set((side === 1 ? -1 : 1) * (w / 2 + 0.012), h, u * d * 0.94);
    m.add(c);
  }
  return m;
}

// ------------------------------------------------------------------------------------------------ the stations
const stations = {};   // slot -> {group, base: Vector3 (where the plate hangs), parts}
function station(slot, x, z, ry = 0) {
  const g = new THREE.Group(); g.position.set(x, 0, z); g.rotation.y = ry; g.userData.slot = slot; scene.add(g);
  const ring = new THREE.Mesh(new THREE.RingGeometry(0.95, 1.07, 64), new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0.95, side: THREE.DoubleSide }));
  ring.rotation.x = -Math.PI / 2; ring.position.y = 0.015; ring.visible = false; g.add(ring);
  if (Math.abs(x) > 3) ring.scale.setScalar(0.82);   // the outer two: whole in the frame
  stations[slot] = { group: g, ring, base: new THREE.Vector3(x, 0, z), dim: [] };
  return stations[slot];
}
// TUNE: a tuning fork on a block of ice
function buildFork() {
  const st = station(...spot(S.TUNE)); st.group.add(plinth(0.9, 0.42, 0.7));
  const silver = chrome.clone(); st.silver = silver; const fork = new THREE.Group(); fork.position.y = 0.42; st.group.add(fork);
  const ball = new THREE.Mesh(new THREE.SphereGeometry(0.12, 32, 16), silver); ball.position.y = 0.1; fork.add(ball);
  const stem = new THREE.Mesh(new THREE.CylinderGeometry(0.04, 0.05, 0.62, 24), silver); stem.position.y = 0.48; fork.add(stem);
  const u = new THREE.Mesh(new THREE.TorusGeometry(0.17, 0.045, 16, 40, Math.PI), silver); u.rotation.z = Math.PI; u.position.y = 0.95; fork.add(u);
  const prongs = [-1, 1].map((sgn) => { const p = new THREE.Mesh(new THREE.CylinderGeometry(0.045, 0.045, 1.05, 24), silver); p.position.set(sgn * 0.17, 1.47, 0); fork.add(p); return p; });
  fork.traverse((o) => { if (o.isMesh) o.castShadow = true; });
  st.prongs = prongs; st.top = new THREE.Vector3(0, 2.25, 0);
}
// FILTER: a frosted pane in a silver frame, the band drawn on it
let paneTex, paneCanvas, paneKey = '';
function buildPane() {
  const st = station(...spot(S.FILTER)); st.group.add(plinth(1.5, 0.3, 0.6));
  paneCanvas = document.createElement('canvas'); paneCanvas.width = 640; paneCanvas.height = 420;
  paneTex = new THREE.CanvasTexture(paneCanvas); paneTex.colorSpace = THREE.SRGBColorSpace; paneTex.anisotropy = 8;
  const face = new THREE.Mesh(new THREE.PlaneGeometry(1.5, 0.985), new THREE.MeshPhysicalMaterial({ map: paneTex, roughness: 0.35, clearcoat: 1, clearcoatRoughness: 0.1, emissive: 0xffffff, emissiveMap: paneTex, emissiveIntensity: 0.55 }));
  face.position.set(0, 0.95, 0.03); st.group.add(face); st.face = face;
  const bar = (w, h, x, y) => { const b = new THREE.Mesh(new THREE.BoxGeometry(w, h, 0.08), chrome); b.position.set(x, y, 0); b.castShadow = true; st.group.add(b); };
  bar(1.62, 0.07, 0, 1.47); bar(1.62, 0.07, 0, 0.43); bar(0.07, 1.1, -0.78, 0.95); bar(0.07, 1.1, 0.78, 0.95);
  drawPane(true);
}
let paneFont = 70, paneFontDrawn = 0;   // paneFontDrawn: the size the last drawing really used (read back off the canvas)
function drawPane(force) {
  if (!paneCanvas || !info) return;
  const lo = val(S.FILTER, 'Low cut', 20), hi = val(S.FILTER, 'High cut', 20000), sl = Math.round(val(S.FILTER, 'Slope', 1)), on = isOn(S.FILTER);
  // BOOM, BOX and HONK (2026-11-26): three bells drawn on the same band, a boost rising over the 0 dB line, a cut under it
  const bells = [[val(S.FILTER, 'Boom', 0), val(S.FILTER, 'Boom Hz', 200), 0.9], [val(S.FILTER, 'Box', 0), val(S.FILTER, 'Box Hz', 350), 1.6], [val(S.FILTER, 'Honk', 0), val(S.FILTER, 'Honk Hz', 1400), 1.2]];
  const key = [lo, hi, sl, on, ...bells.flat()].join(); if (!force && key === paneKey) return; paneKey = key;
  const g = paneCanvas.getContext('2d'), Wc = paneCanvas.width, Hc = paneCanvas.height;
  const bg = g.createLinearGradient(0, 0, 0, Hc); bg.addColorStop(0, '#6f8597'); bg.addColorStop(1, '#2e3d4b'); g.fillStyle = bg; g.fillRect(0, 0, Wc, Hc);
  for (let i = 0; i < 900; i++) { g.fillStyle = `rgba(255,255,255,${0.04 + hash(i, 2, 7) * 0.08})`; g.beginPath(); g.arc(hash(i, 1, 1) * Wc, hash(i, 3, 3) * Hc, 1 + hash(i, 5, 5) * 5, 0, 7); g.fill(); }
  // top = the 0 dB line: 14 dB of room over it for a boost, under the reading (its words end at y 70)
  const X = (f) => 24 + (Wc - 48) * Math.log(f / 20) / Math.log(1000), top = 150, base = Hc - 30, db = [12, 24, 48][sl] || 24, perDb = (base - top) / 60;
  // a peaking bell's gain in dB at f (the analogue prototype of Frost EQ's Bell)
  const bellDb = (f, g, f0, q) => { if (Math.abs(g) < 0.05) return 0; const A = Math.pow(10, g / 40), w = f / f0, re = 1 - w * w;
    return 10 * Math.log10((re * re + Math.pow(w * A / q, 2)) / (re * re + Math.pow(w / (A * q), 2))); };
  g.strokeStyle = 'rgba(255,255,255,0.25)'; g.lineWidth = 2;   // 100 Hz, 1 kHz, 10 kHz (lines only: words that small could not be read)
  for (const f of [100, 1000, 10000]) { g.beginPath(); g.moveTo(X(f), top - 10); g.lineTo(X(f), base); g.stroke(); }
  // the band: full between the cuts, falling away at the slope outside them (60 dB shown)
  g.beginPath();
  for (let i = 0; i <= 300; i++) {
    const f = 20 * Math.pow(1000, i / 300); let a = 0;
    if (on && lo > 20.5 && f < lo) a += Math.log2(lo / f) * db; if (on && hi < 19950 && f > hi) a += Math.log2(f / hi) * db;
    if (on) for (const [bg, bf, bq] of bells) a -= bellDb(f, bg, bf, bq);
    const y = top + Math.max(-14, Math.min(60, a)) * perDb;
    if (i) g.lineTo(X(f), y); else g.moveTo(X(f), y);
  }
  g.lineTo(X(20000), base); g.lineTo(X(20), base); g.closePath();
  g.fillStyle = on ? 'rgba(255,255,255,0.55)' : 'rgba(255,255,255,0.12)'; g.fill(); g.strokeStyle = on ? '#ffffff' : 'rgba(255,255,255,0.35)'; g.lineWidth = 5; g.stroke();
  // the 0 dB line, dashed, so a boost reads as standing over it and a cut as a dip under it
  g.save(); g.setLineDash([14, 10]); g.strokeStyle = 'rgba(0,0,0,0.45)'; g.lineWidth = 3; g.beginPath(); g.moveTo(24, top); g.lineTo(Wc - 24, top); g.stroke(); g.restore();
  // the reading, big enough to read on screen (paneFont px on a 640 px canvas: the window test measures it)
  g.font = `900 ${paneFont}px -apple-system, sans-serif`; paneFontDrawn = parseFloat(g.font.match(/([\d.]+)px/)[1]); g.fillStyle = '#ffffff'; g.strokeStyle = 'rgba(0,0,0,0.55)'; g.lineWidth = 8; g.lineJoin = 'round';
  const w = (id) => words.get(id) || '', say = (t, x, al) => { g.textAlign = al; g.strokeText(t, x, 70); g.fillText(t, x, 70); };
  if (!on) say('OFF', Wc / 2, 'center');
  else { say(lo > 20.5 ? w(idOf(S.FILTER, 'Low cut')) : 'LOWS', 26, 'left'); say(hi < 19950 ? w(idOf(S.FILTER, 'High cut')) : 'HIGHS', Wc - 26, 'right'); }
  paneTex.needsUpdate = true;
}
// ECHO: a window cut in the ice onto a canyon; rings go out through it on each repeat
let echoRings = [];
function buildEchoWindow() {
  const st = station(...spot(S.ECHO)); st.group.add(plinth(1.5, 0.3, 0.6));
  // the canyon in four layers set back at different depths inside a recess cut into an ice slab (concept B: a window in
  // the ice onto a lit canyon), so it has real depth: the sky and far peaks at the back, two cliff walls receding to a
  // frozen river, the nearest rocks at the front. 2026-11-25 review round 2: one flat picture in a dark blob read as an
  // old TV.
  const W = 1.42, H = 1.0, CY = 0.97;
  const layer = (paint) => { const c = document.createElement('canvas'); c.width = 512; c.height = 360; const g = c.getContext('2d'); paint(g); const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; return t; };
  const jag = (g, pts, fill, edge, seed = 0) => {   // a polygon whose long edges are broken up like rock
    g.beginPath(); g.moveTo(pts[0][0], pts[0][1]);
    for (let i = 1; i < pts.length; i++) {
      const [ax, ay] = pts[i - 1], [bx, by] = pts[i], n = Math.max(1, Math.round(Math.hypot(bx - ax, by - ay) / 14));
      for (let k = 1; k <= n; k++) { const t = k / n, j = k < n ? (hash(i * 31 + k + seed, ax | 0, by | 0) - 0.5) * 12 : 0; g.lineTo(ax + (bx - ax) * t + j, ay + (by - ay) * t + j * 0.5); }
    }
    g.closePath(); g.fillStyle = fill; g.fill(); if (edge) { g.strokeStyle = edge; g.lineWidth = 2.5; g.stroke(); }
  };
  const layers = [
    [-0.95, layer((g) => {   // the lit sky, the far peaks and the river running off into the distance
      const sky = g.createLinearGradient(0, 0, 0, 360); sky.addColorStop(0, '#ffffff'); sky.addColorStop(0.5, '#dfe6ec'); sky.addColorStop(1, '#a9b3bc'); g.fillStyle = sky; g.fillRect(0, 0, 512, 360);
      const sun = g.createRadialGradient(256, 120, 0, 256, 120, 170); sun.addColorStop(0, 'rgba(255,255,255,0.95)'); sun.addColorStop(1, 'rgba(255,255,255,0)'); g.fillStyle = sun; g.fillRect(0, 0, 512, 360);
      jag(g, [[0, 220], [80, 170], [150, 200], [215, 150], [262, 185], [320, 140], [400, 190], [470, 165], [512, 200], [512, 360], [0, 360]], '#c3cbd2', 'rgba(255,255,255,0.8)', 1);
      g.beginPath(); g.moveTo(250, 250); g.lineTo(262, 250); g.lineTo(330, 360); g.lineTo(182, 360); g.closePath(); g.fillStyle = '#f4f7f9'; g.fill();
    })],
    [-0.1, layer((g) => {   // the rocks right at the window's foot
      jag(g, [[0, 250], [70, 280], [140, 330], [170, 360], [0, 360]], '#4a5158', 'rgba(240,244,247,0.6)', 6);
      jag(g, [[512, 240], [450, 285], [372, 335], [350, 360], [512, 360]], '#454c53', 'rgba(240,244,247,0.55)', 7);
    })],
  ];
  // the back layer is a picture of a real-looking frozen canyon (Meshy, made from words 2026-11-25: meshy/canyon/, cooled
  // to the ice palette) once it loads; the painted sky above stands in until then. Review round 3: four painted grey
  // layers read as paper cut-outs beside concept B's lit canyon. The rocks at its foot stay in front for depth; the
  // painted cliff walls went (they covered the picture's own).
  new THREE.TextureLoader().load('./models/canyon.jpg', (t) => { t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 4; st.views[0].material.map = t; st.views[0].material.needsUpdate = true; state.canyonPic = true; });
  st.views = [];
  for (const [z, tex] of layers) {
    const m = new THREE.Mesh(new THREE.PlaneGeometry(W, H), new THREE.MeshBasicMaterial({ map: tex, fog: false, toneMapped: false, transparent: z > -0.9, depthWrite: z <= -0.9 })   /* untoned: the renderer's tone curve greyed the lit sky */);
    m.position.set(0, CY, z); m.renderOrder = 1; st.group.add(m); st.views.push(m);
  }
  st.view = st.views[0];
  // the window's outline: a rounded rectangle, a little rough (the hole), and the slab around it, pale ice and flat-faced
  const sq = (w, h, p, rough, seed, n = 128, dir = 1) => { const pts = []; for (let i = 0; i <= n; i++) { const a = dir * i / n * Math.PI * 2, r = 1 + (fbm(Math.cos(a) * 3 + seed, Math.sin(a) * 3, seed) - 0.5) * rough;
    pts.push([Math.sign(Math.cos(a)) * Math.pow(Math.abs(Math.cos(a)), p) * w * r, CY + Math.sign(Math.sin(a)) * Math.pow(Math.abs(Math.sin(a)), p) * h * r]); } return pts; };
  const toShape = (pts, S2 = THREE.Shape) => { const sh = new S2(); pts.forEach(([x, y], i) => (i ? sh.lineTo(x, y) : sh.moveTo(x, y))); return sh; };
  const holePts = sq(W / 2, H / 2, 0.22, 0.04, 9, 128, -1);
  const slab = toShape(sq(1.0, 0.76, 0.3, 0.07, 5, 160)); slab.holes.push(toShape(holePts, THREE.Path));
  let fg = new THREE.ExtrudeGeometry(slab, { depth: 0.2, bevelEnabled: true, bevelThickness: 0.05, bevelSize: 0.05, bevelSegments: 5, curveSegments: 4 });
  fg.deleteAttribute('uv'); fg.deleteAttribute('normal'); fg = mergeVertices(fg, 1e-4);
  { const fp = fg.attributes.position; for (let i = 0; i < fp.count; i++) { const x = fp.getX(i), y = fp.getY(i), z = fp.getZ(i), n = fbm(x * 4 + 3, y * 4, z * 4) - 0.5; fp.setXYZ(i, x + n * 0.03, y + n * 0.03, z + n * 0.05); } fg.computeVertexNormals(); }
  const frame = new THREE.Mesh(fg, iceMat({ color: 0x98a2ab, roughness: 0.38, clearcoat: 0.6, emissive: 0x14181c })); frame.position.z = -0.14; frame.castShadow = frame.receiveShadow = true; st.group.add(frame);
  // the recess: the window's sides running back into the ice to the sky layer, so the canyon sits INSIDE the wall
  const sleeve = toShape(sq(W / 2 + 0.05, H / 2 + 0.05, 0.22, 0, 9, 128)); sleeve.holes.push(toShape(holePts, THREE.Path));
  const sg = new THREE.ExtrudeGeometry(sleeve, { depth: 0.84, bevelEnabled: false, curveSegments: 4 });
  const sm = new THREE.Mesh(sg, iceMat({ color: 0x8e9aa4, roughness: 0.35, clearcoat: 0.5, emissive: 0x0c0f12, side: THREE.DoubleSide })); sm.position.z = -0.98; st.group.add(sm);
  // no icicles on this frame: hung at the opening they read as teeth in a mouth (2026-11-25 photo)
  for (let i = 0; i < 10; i++) {
    // ice-blue and added onto the canyon (a white ring on a white sky could not be seen: review round 3), in front of the
    // canyon's nearest layer and inside the window's hole all its life, never hidden by the slab
    const r = new THREE.Mesh(new THREE.TorusGeometry(0.2, 0.02, 10, 72), new THREE.MeshBasicMaterial({ color: 0x9fd0ff, transparent: true, opacity: 0, fog: false, depthWrite: false, toneMapped: false, blending: THREE.AdditiveBlending }));
    r.position.set(0, 0.97, -0.05); r.renderOrder = 2; r.visible = false; st.group.add(r); echoRings.push({ mesh: r, age: 99, life: 1, amp: 0, side: 0 });
  }
}
let lastEchoAt = 0, echoCount = 0, echoLoud = 0;
function emitRings(now, dt) {
  const st = stations[S.ECHO]; if (!st) return;
  const on = isOn(S.ECHO), period = Math.max(0.06, meters.echo || 0.25), fb = val(S.ECHO, 'Feedback', 45) / 100, mode = Math.round(val(S.ECHO, 'Feedback mode', 0));
  echoLoud = Math.max(echoLoud * Math.exp(-dt / (period * 2.5)), on ? Math.min(1, meters.out * 3) : 0);
  if (on && echoLoud > 0.03 && now - lastEchoAt >= period) {
    lastEchoAt = now; echoCount++;
    const r = echoRings.reduce((a, b) => (b.age > a.age ? b : a));
    // two or three rings out at once: six stacked into a bullseye that hid the canyon
    r.age = 0; r.life = Math.min(1.6, period * 3.5); r.amp = echoLoud * (0.5 + 0.5 * fb); r.side = mode === 2 ? (echoCount % 2 ? -1 : 1) : 0; r.mesh.visible = true;
    state.rings++;
  }
  for (const r of echoRings) {
    if (r.age > r.life) { r.mesh.visible = false; continue; }
    r.age += dt; const t = r.age / r.life;
    const sc = 0.35 + t * 1.85;   // to 2.2: 0.44 m tall and 0.62 m wide, inside the 0.5 by 0.71 hole
    r.mesh.scale.set(sc * 1.4, sc, 1); r.mesh.position.x = r.side * 0.06 * t; r.mesh.material.opacity = (1 - t) * Math.max(0.5, Math.min(0.85, r.amp * 1.4));
  }
}
// REVERB: the arch and the tunnel (the arch is a Meshy model, made solid ice here)
function placeReverb() { const st = station(S.REVERB, 0, BACK + 1.4); st.ring.scale.setScalar(1.55); st.top = new THREE.Vector3(0, 0, 0); }

// a soft round light (the mic's glow)
function glowTexture() {
  const c = document.createElement('canvas'); c.width = c.height = 128; const gc = c.getContext('2d');
  const rg = gc.createRadialGradient(64, 64, 0, 64, 64, 64); rg.addColorStop(0, 'rgba(255,255,255,1)'); rg.addColorStop(0.35, 'rgba(220,238,255,0.45)'); rg.addColorStop(1, 'rgba(220,238,255,0)');
  gc.fillStyle = rg; gc.fillRect(0, 0, 128, 128); return new THREE.CanvasTexture(c);
}
// an upright with a round top (a mirror's glass), inset from the outside by `inset`
function archPath(P, w, h, inset) { const r = w / 2 - inset; P.moveTo(-r, inset); P.lineTo(r, inset); P.lineTo(r, h); P.absarc(0, h, r, 0, Math.PI, false); P.lineTo(-r, inset); return P; }
// a real mirror: the cave drawn again from behind the glass into a small picture, the way three.js's Reflector does it
// (examples/jsm/objects/Reflector.js; the site's copy of three.js does not carry that file, so its sums are here). The
// picture is tinted (TINT) and slid down the glass (SINK, a share of its height) by the DEEP block. Drawn every other frame,
// and only the part of the view the glass covers: its lens is narrowed to the glass's box as the mirrored camera sees it
// (flipped left to right from the real camera's), so a small picture is sharp.
function mirrorGlass(geometry, w, h) {
  const rt = new THREE.WebGLRenderTarget(w, h, { type: THREE.HalfFloatType }), vcam = new THREE.PerspectiveCamera();
  const mat = new THREE.ShaderMaterial({
    uniforms: { map: { value: rt.texture }, tm: { value: new THREE.Matrix4() }, tint: { value: new THREE.Color(1, 1, 1) }, sink: { value: 0 } },
    vertexShader: 'uniform mat4 tm; varying vec4 vUv; void main() { vUv = tm * vec4(position, 1.0); gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }',
    fragmentShader: `uniform sampler2D map; uniform vec3 tint; uniform float sink; varying vec4 vUv;
      void main() { vec2 uv = vUv.xy / vUv.w; uv.y += sink; vec3 c = uv.y > 1.0 ? vec3(0.0) : texture2D(map, uv).rgb;
        gl_FragColor = vec4(c * tint, 1.0);
        #include <tonemapping_fragment>
        #include <colorspace_fragment>
      }`,
  });
  const mesh = new THREE.Mesh(geometry, mat);
  const plane = new THREE.Plane(), n = new THREE.Vector3(), mp = new THREE.Vector3(), cp = new THREE.Vector3(), rot = new THREE.Matrix4(), look = new THREE.Vector3(),
    clip = new THREE.Vector4(), view = new THREE.Vector3(), target = new THREE.Vector3(), q = new THREE.Vector4();
  let frame = 0; geometry.computeBoundingBox(); const bb = geometry.boundingBox, corner = new THREE.Vector3(), zoom = new THREE.Matrix4();
  mesh.onBeforeRender = (r, sc, cam) => {
    if (cam === vcam || (frame++ & 1)) return;
    mp.setFromMatrixPosition(mesh.matrixWorld); cp.setFromMatrixPosition(cam.matrixWorld);
    rot.extractRotation(mesh.matrixWorld); n.set(0, 0, 1).applyMatrix4(rot);
    view.subVectors(mp, cp); if (view.dot(n) > 0) return;   // seen from behind
    view.reflect(n).negate().add(mp);
    rot.extractRotation(cam.matrixWorld); look.set(0, 0, -1).applyMatrix4(rot).add(cp);
    target.subVectors(mp, look).reflect(n).negate().add(mp);
    vcam.position.copy(view); vcam.up.set(0, 1, 0).applyMatrix4(rot).reflect(n); vcam.lookAt(target);
    vcam.far = cam.far; vcam.updateMatrixWorld(); vcam.projectionMatrix.copy(cam.projectionMatrix);
    let x0 = 1, x1 = -1, y0 = 1, y1 = -1;   // the glass's box in the mirrored camera's view (NDC), a little wider
    for (const [cx, cy] of [[bb.min.x, bb.min.y], [bb.max.x, bb.min.y], [bb.min.x, bb.max.y], [bb.max.x, bb.max.y]]) {
      corner.set(cx, cy, 0).applyMatrix4(mesh.matrixWorld).project(vcam); x0 = Math.min(x0, corner.x); x1 = Math.max(x1, corner.x); y0 = Math.min(y0, corner.y); y1 = Math.max(y1, corner.y);
    }
    const px = (x1 - x0) * 0.04, py = (y1 - y0) * 0.04; x0 -= px; x1 += px; y0 -= py; y1 += py;
    zoom.set(2 / (x1 - x0), 0, 0, -(x1 + x0) / (x1 - x0), 0, 2 / (y1 - y0), 0, -(y1 + y0) / (y1 - y0), 0, 0, 1, 0, 0, 0, 0, 1);
    vcam.projectionMatrix.premultiply(zoom);
    mat.uniforms.tm.value.set(0.5, 0, 0, 0.5, 0, 0.5, 0, 0.5, 0, 0, 0.5, 0.5, 0, 0, 0, 1).multiply(vcam.projectionMatrix).multiply(vcam.matrixWorldInverse).multiply(mesh.matrixWorld);
    // an oblique near plane on the glass, so nothing behind the mirror shows in it
    plane.setFromNormalAndCoplanarPoint(n, mp).applyMatrix4(vcam.matrixWorldInverse);
    clip.set(plane.normal.x, plane.normal.y, plane.normal.z, plane.constant);
    const e = vcam.projectionMatrix.elements;
    q.set((Math.sign(clip.x) + e[8]) / e[0], (Math.sign(clip.y) + e[9]) / e[5], -1, (1 + e[10]) / e[14]);
    clip.multiplyScalar(2 / clip.dot(q)); e[2] = clip.x; e[6] = clip.y; e[10] = clip.z + 1; e[14] = clip.w;
    mesh.visible = false; const was = r.getRenderTarget(), shadows = r.shadowMap.autoUpdate; r.shadowMap.autoUpdate = false;
    r.setRenderTarget(rt); r.state.buffers.depth.setMask(true); if (r.autoClear === false) r.clear();
    r.render(sc, vcam); r.shadowMap.autoUpdate = shadows; r.setRenderTarget(was); mesh.visible = true;
  };
  return mesh;
}
// DEEP: a tall silver mirror turned to face the mic. The deeper the pitch, the darker the glass and the lower the mic
// sinks in it (up a pitch: brighter and higher)
function buildMirror() {
  const st = station(...spot(S.DEEP)); st.group.add(plinth(0.95, 0.3, 0.6));
  const silver = chrome.clone(); st.silver = silver;
  const m = new THREE.Group(); m.position.set(0, 0.3, 0); st.group.add(m);
  // the frame leans back on its foot like a standing mirror, so the camera, looking down into it, sees up to the mic's head
  const f = new THREE.Group(); f.rotation.x = -0.2; m.add(f);
  const W2 = 0.88, HR = 1.02;   // the frame's width and the height where its round top starts
  const shape = archPath(new THREE.Shape(), W2, HR, 0); shape.holes.push(archPath(new THREE.Path(), W2, HR, 0.075));
  const fg = new THREE.ExtrudeGeometry(shape, { depth: 0.05, bevelEnabled: true, bevelThickness: 0.025, bevelSize: 0.02, bevelSegments: 3, curveSegments: 40 });
  const frame = new THREE.Mesh(fg, silver); frame.position.set(0, 0.06, -0.025); frame.castShadow = true; f.add(frame);
  const glass = mirrorGlass(new THREE.ShapeGeometry(archPath(new THREE.Shape(), W2, HR, 0.07), 40), 320, 480); glass.position.set(0, 0.06, 0.012); f.add(glass);
  // its feet, a crest and two curls at the shoulders (concept B's ornate frame)
  const foot = new THREE.Mesh(new THREE.BoxGeometry(W2 + 0.14, 0.06, 0.24), silver); foot.position.y = 0.03; foot.castShadow = true; m.add(foot);
  const crest = new THREE.Mesh(new THREE.SphereGeometry(0.055, 24, 12), silver); crest.position.y = 0.06 + HR + W2 / 2 + 0.06; f.add(crest);
  const spire = new THREE.Mesh(new THREE.ConeGeometry(0.03, 0.12, 16), silver); spire.position.y = crest.position.y + 0.09; f.add(spire);
  for (const sgn of [-1, 1]) {
    const curl = new THREE.Mesh(new THREE.TorusGeometry(0.06, 0.016, 10, 28, Math.PI * 1.5), silver);
    curl.position.set(sgn * (W2 / 2 + 0.02), 0.06 + HR + 0.02, 0.01); curl.rotation.z = sgn > 0 ? -0.6 : Math.PI + 0.6; f.add(curl);
  }
  st.glass = glass.material.uniforms;
}
// TELEPHONE: an old black rotary phone on a taller block of ice; the handset rattles in its cradle with the voice
function buildPhone() {
  const st = station(...spot(S.PHONE)); st.group.add(plinth(0.82, 0.46, 0.86));   // a small ice table, deeper than the phone
  const bak = new THREE.MeshPhysicalMaterial({ color: 0x15181c, roughness: 0.26, metalness: 0.1, clearcoat: 1, clearcoatRoughness: 0.05, envMapIntensity: 1.6 });
  const silver = chrome.clone(); st.silver = silver;
  // stood ON the table: its rounded edges reach 3 cm under the profile and the table's top is rough by 2 cm, so it sits 6 cm up
  const ph = new THREE.Group(); ph.position.set(0, 0.46 + 0.06, -0.05); ph.scale.setScalar(1.3); st.group.add(ph);
  // the body, a side profile (front at +z) pulled across 40 cm, its edges rounded
  const prof = new THREE.Shape([[0.2, 0], [-0.2, 0], [-0.17, 0.19], [0.1, 0.155]].map(([z, y]) => new THREE.Vector2(z, y)));
  const bg = new THREE.ExtrudeGeometry(prof, { depth: 0.36, bevelEnabled: true, bevelThickness: 0.03, bevelSize: 0.03, bevelSegments: 4 });
  bg.translate(0, 0, -0.18); bg.rotateY(-Math.PI / 2);
  const body = new THREE.Mesh(bg, bak); body.castShadow = true; ph.add(body);
  // the dial on its sloping front: a silver ring, ten finger holes, a white card in the middle
  // the front face runs from (z 0.2, y 0) up to (z 0.1, y 0.155): the dial's axis is that face's normal, tipped forward
  const slope = Math.atan2(0.155, 0.1), dial = new THREE.Group();
  dial.position.set(0, 0.1, 0.185); dial.rotation.x = slope; ph.add(dial);
  dial.add(new THREE.Mesh(new THREE.CylinderGeometry(0.1, 0.1, 0.018, 48), silver));
  const hole = new THREE.MeshStandardMaterial({ color: 0x050607, roughness: 0.6 });
  for (let i = 0; i < 10; i++) { const a = -0.6 + i / 10 * Math.PI * 1.6, h = new THREE.Mesh(new THREE.CylinderGeometry(0.017, 0.017, 0.022, 16), hole); h.position.set(Math.cos(a) * 0.066, 0.002, Math.sin(a) * 0.066); dial.add(h); }
  const card = new THREE.Mesh(new THREE.CircleGeometry(0.034, 32), new THREE.MeshStandardMaterial({ color: 0xe9edf1, roughness: 0.7 })); card.rotation.x = -Math.PI / 2; card.position.y = 0.0105; dial.add(card); st.card = card.material;
  // the cradle's two prongs and the handset lying across them
  for (const sgn of [-1, 1]) { const p = new THREE.Mesh(new THREE.CylinderGeometry(0.018, 0.022, 0.07, 16), bak); p.position.set(sgn * 0.12, 0.2, -0.04); ph.add(p); }
  const hs = new THREE.Group(); hs.position.set(0, 0.25, -0.04); ph.add(hs);
  const grip = new THREE.CatmullRomCurve3([new THREE.Vector3(-0.21, -0.015, 0), new THREE.Vector3(-0.12, 0.03, 0), new THREE.Vector3(0.12, 0.03, 0), new THREE.Vector3(0.21, -0.015, 0)]);
  hs.add(new THREE.Mesh(new THREE.TubeGeometry(grip, 30, 0.026, 12, false), bak));
  for (const sgn of [-1, 1]) { const cup = new THREE.Mesh(new THREE.CylinderGeometry(0.058, 0.045, 0.07, 24), bak); cup.position.set(sgn * 0.215, -0.03, 0); cup.castShadow = true; hs.add(cup); }
  // the coiled cord, from the handset round the side of the body
  const path = new THREE.CatmullRomCurve3([new THREE.Vector3(-0.24, 0.2, -0.04), new THREE.Vector3(-0.33, 0.08, 0.02), new THREE.Vector3(-0.34, -0.02, 0.14), new THREE.Vector3(-0.24, 0.04, 0.16)]);
  const fr = path.computeFrenetFrames(200, false), coil = [];
  for (let i = 0; i <= 200; i++) { const u = i / 200, a = u * Math.PI * 2 * 26, c = path.getPointAt(u); coil.push(c.add(fr.normals[i].clone().multiplyScalar(Math.cos(a) * 0.016)).add(fr.binormals[i].clone().multiplyScalar(Math.sin(a) * 0.016))); }
  ph.add(new THREE.Mesh(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(coil), 800, 0.005, 5, false), bak));
  ph.traverse((o) => { if (o.isMesh) o.castShadow = true; });
  st.handset = hs; st.bak = bak; st.ph = ph; st.phY = ph.position.y; st.cup = new THREE.Vector3(); st.kick = 0; st.slow = -80;
}
// COMPRESSOR: a bench vise on a block of ice, a block of clear ice in its jaws. The moving jaw closes on the block as hard
// as the voice is being squeezed, and the block flattens and bulges; the dB it is squeezed by stands over it
function buildVise() {
  const st = station(...spot(S.COMP)); st.group.add(plinth(1.2, 0.4, 0.8));   // the bench
  // cast iron painted silver-grey (concept B's vise is a big lit casting): light enough to read against the cave
  const gun = new THREE.MeshPhysicalMaterial({ color: 0xb4bcc4, metalness: 0.55, roughness: 0.42, clearcoat: 0.5, clearcoatRoughness: 0.3, envMapIntensity: 1.6 }), silver = chrome.clone();
  const groove = new THREE.MeshStandardMaterial({ color: 0x1a1e22, roughness: 0.7 });
  st.gun = gun; st.silver = silver;
  // its own lamp: the cave's right fill is 4 m away and left the casting a dark grey lump
  const lamp = new THREE.PointLight(0xe6edf3, 5, 3.2, 1.5); lamp.position.set(-0.35, 1.6, 1.0); st.group.add(lamp); st.lamp = lamp;
  // turned so its crank comes round to the front, toward you; the ice block still shows between the jaws
  const v = new THREE.Group(); v.position.y = 0.4; v.scale.setScalar(1.45); v.rotation.y = 0.62; st.group.add(v);
  // a box with rounded edges (a casting has no sharp corners)
  const rbox = (w, h, d, r) => {
    const sh = new THREE.Shape(), x0 = -w / 2 + r, y0 = -h / 2 + r, x1 = w / 2 - r, y1 = h / 2 - r;
    sh.moveTo(x0, -h / 2); sh.lineTo(x1, -h / 2); sh.quadraticCurveTo(w / 2, -h / 2, w / 2, y0); sh.lineTo(w / 2, y1); sh.quadraticCurveTo(w / 2, h / 2, x1, h / 2);
    sh.lineTo(x0, h / 2); sh.quadraticCurveTo(-w / 2, h / 2, -w / 2, y1); sh.lineTo(-w / 2, y0); sh.quadraticCurveTo(-w / 2, -h / 2, x0, -h / 2);
    const g = new THREE.ExtrudeGeometry(sh, { depth: d - 2 * r, bevelEnabled: true, bevelThickness: r, bevelSize: r * 0.6, bevelSegments: 3, curveSegments: 4 });
    g.translate(0, 0, -(d - 2 * r) / 2); return g;
  };
  const part = (geo, x, y, mat = gun, parent = v) => { const m = new THREE.Mesh(geo, mat); m.position.set(x, y, 0); m.castShadow = m.receiveShadow = true; parent.add(m); return m; };
  part(rbox(0.7, 0.06, 0.34, 0.02), 0, 0.03);                         // the base, bolted to the bench
  for (const [x, z] of [[-0.29, 0.12], [-0.29, -0.12], [0.29, 0.12], [0.29, -0.12]]) { const b = part(new THREE.CylinderGeometry(0.022, 0.022, 0.02, 6), x, 0.07, silver); b.position.z = z; }   // its bolts
  part(rbox(0.6, 0.07, 0.12, 0.02), -0.04, 0.095);                    // the slide
  part(rbox(0.12, 0.34, 0.3, 0.03), 0.26, 0.23);                       // the fixed jaw
  const face = (parent, x) => {                                        // a hard jaw face with its grip grooves
    part(new THREE.BoxGeometry(0.016, 0.085, 0.28), x, 0.335, silver, parent);
    for (let i = 0; i < 5; i++) { const gr = part(new THREE.BoxGeometry(0.018, 0.006, 0.27), x, 0.305 + i * 0.015, groove, parent); gr.position.x += x > 0.1 ? -0.001 : 0.001; }
  };
  face(v, 0.193);
  const anvil = part(rbox(0.12, 0.05, 0.16, 0.015), 0.38, 0.375);      // the little anvil on the back of the fixed jaw
  anvil.position.y = 0.36;
  const mj = new THREE.Group(); v.add(mj); st.jaw = mj;                // the moving jaw, its screw and its crank
  part(rbox(0.12, 0.34, 0.3, 0.03), -0.06, 0.23, gun, mj);
  face(mj, 0.008);
  const screw = part(new THREE.CylinderGeometry(0.022, 0.022, 0.36, 20), -0.24, 0.17, silver, mj); screw.rotation.z = Math.PI / 2;
  const boss = part(new THREE.CylinderGeometry(0.05, 0.05, 0.05, 24), -0.43, 0.17, gun, mj); boss.rotation.z = Math.PI / 2;
  const bar = part(new THREE.CylinderGeometry(0.014, 0.014, 0.4, 16), -0.43, 0.17, silver, mj); bar.rotation.x = Math.PI / 2; st.bar = bar;
  for (const sgn of [-1, 1]) { const k = part(new THREE.SphereGeometry(0.03, 16, 12), -0.43, 0.17, silver, mj); k.position.z = sgn * 0.2; }
  // the ice between the jaws: it stays clear ice when the block is off (dimmer, never gone)
  const ice = iceMat({ color: 0xf2f6f9, roughness: 0.05, transparent: true, opacity: 0.94, emissive: 0x3a434b });
  const blk = new THREE.Mesh(new THREE.BoxGeometry(1, 1, 1, 4, 4, 4), ice); blk.castShadow = true; v.add(blk);
  st.ice = ice; st.block = blk; st.face0 = 0.185; st.top = new THREE.Vector3(0, 1.05, 0);
  st.squeeze = 0;
}

// the mic (a Meshy model) on its ice pedestal, and the DOUBLE station's ice copies of it
const loader = new GLTFLoader();
let micGlow, micGroup, micGeoms = [];
function load(file) { return new Promise((ok, bad) => loader.load('./models/' + file, ok, undefined, bad)); }
function fitHeight(obj, h) { const b = new THREE.Box3().setFromObject(obj), s = h / (b.max.y - b.min.y); obj.scale.multiplyScalar(s); const b2 = new THREE.Box3().setFromObject(obj); obj.position.y -= b2.min.y; const c = b2.getCenter(new THREE.Vector3()); obj.position.x -= c.x; obj.position.z -= c.z; }
async function buildMic() {
  const ped = plinth(1.3, 0.32, 1.3); ped.position.set(0, 0, 0.9); scene.add(ped);
  const top = new THREE.Mesh(new THREE.CylinderGeometry(0.62, 0.68, 0.06, 48), iceMat({ roughness: 0.1 })); top.position.set(0, 0.35, 0.9); top.receiveShadow = true; scene.add(top);
  micGroup = new THREE.Group(); micGroup.position.set(0, 0.38, 0.9); micGroup.rotation.y = -0.35; scene.add(micGroup);
  const g = await load('studio-mic.glb');
  const m = g.scene; fitHeight(m, 1.85); micGroup.add(m);
  m.traverse((o) => { if (o.isMesh) { o.castShadow = true; o.receiveShadow = true; micGeoms.push(o); if (o.material) o.material.envMapIntensity = 1.4; } });
  // a soft light at the grille, as bright as the voice coming in
  micGlow = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTexture(), transparent: true, depthWrite: false, opacity: 0, fog: false, blending: THREE.AdditiveBlending }));
  const b = new THREE.Box3().setFromObject(m); micGlow.position.set(0, b.max.y - 0.22, 0); micGlow.scale.setScalar(1.2); micGroup.add(micGlow);
  // a pop filter in front of the grille, on a gooseneck to the stand (concept B)
  const headY = 0.38 + b.max.y - 0.42, dark = new THREE.MeshStandardMaterial({ color: 0x2b3035, metalness: 0.8, roughness: 0.35 });
  const pop = new THREE.Group(); pop.position.set(-0.34, headY, 1.32); pop.rotation.y = 0.55; scene.add(pop);
  pop.add(new THREE.Mesh(new THREE.TorusGeometry(0.21, 0.016, 10, 48), dark));
  pop.add(new THREE.Mesh(new THREE.CircleGeometry(0.205, 40), new THREE.MeshStandardMaterial({ color: 0x0c0e10, transparent: true, opacity: 0.55, side: THREE.DoubleSide, roughness: 0.9, depthWrite: false })));
  const neck = new THREE.CatmullRomCurve3([new THREE.Vector3(-0.34 + 0.1, headY - 0.2, 1.27), new THREE.Vector3(-0.3, headY - 0.55, 1.1), new THREE.Vector3(-0.1, headY - 0.85, 0.95), new THREE.Vector3(0, 0.75, 0.9)]);
  scene.add(new THREE.Mesh(new THREE.TubeGeometry(neck, 40, 0.012, 6, false), dark));
  state.micOk = true;
  buildDoubles(m);
}
let doubles = [];
function buildDoubles(model) {
  const st = station(...spot(S.DOUBLE)); st.group.add(plinth(1.6, 0.3, 0.7));
  const ice = iceMat({ roughness: 0.08, transparent: true, opacity: 0.82, emissive: 0x1c2125 });
  for (let i = 0; i < 4; i++) {
    const c = model.clone(true); c.traverse((o) => { if (o.isMesh) { o.material = ice; o.castShadow = true; } });
    const holder = new THREE.Group(); holder.add(c); holder.scale.setScalar(0.55); holder.position.y = 0.3; st.group.add(holder); doubles.push(holder);
  }
  st.ice = ice; hideOthers();
}
async function buildArch() {
  const g = await load('ice-arch.glb'), a = g.scene;
  // pale ice, standing down the corridor as its far gate: the light comes through and round it
  a.traverse((o) => { if (o.isMesh) { o.material = iceMat({ color: 0xe4ebf1, roughness: 0.1, emissive: 0x3a434b, envMapIntensity: 2.2 }); o.castShadow = true; o.receiveShadow = true; } });
  fitHeight(a, 4.1); a.position.z = BACK - 7.5; scene.add(a);
  // the REVERB plate hangs beside the arch at two thirds of its height (under it stands the mic)
  stations[S.REVERB].arch = a; stations[S.REVERB].plateAt = new THREE.Vector3(0, MOUTH_TOP - 0.25, BACK + 1.5);   // on the arch's keystone
  state.archOk = true;
}

// frost in the air: slow drifting specks, livelier when the rack is loud
let snow;
function buildSnow() {
  const n = 700, p = new Float32Array(n * 3);
  for (let i = 0; i < n; i++) { p[i * 3] = (hash(i, 1, 9) - 0.5) * 2 * W; p[i * 3 + 1] = hash(i, 2, 9) * H; p[i * 3 + 2] = BACK + hash(i, 3, 9) * (FRONT - BACK); }
  const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.BufferAttribute(p, 3));
  // each speck a soft round flake (a bare point is drawn as a hard square)
  const c = document.createElement('canvas'); c.width = c.height = 32; const gc = c.getContext('2d');
  const rg = gc.createRadialGradient(16, 16, 0, 16, 16, 16); rg.addColorStop(0, 'rgba(255,255,255,1)'); rg.addColorStop(0.4, 'rgba(255,255,255,0.7)'); rg.addColorStop(1, 'rgba(255,255,255,0)');
  gc.fillStyle = rg; gc.fillRect(0, 0, 32, 32);
  snow = new THREE.Points(g, new THREE.PointsMaterial({ color: 0xffffff, size: 0.04, map: new THREE.CanvasTexture(c), transparent: true, opacity: 0.6, depthWrite: false })); scene.add(snow);
}

buildVault(); buildCorridor(); buildFloor(); buildIcicles(); buildLights(); buildFork(); buildPane(); buildEchoWindow(); placeReverb();
buildMirror(); buildPhone(); buildVise(); buildSnow();
// the light the ice and the metal reflect is baked into textures that live only on the graphics card. When WebGL loses
// its context (a busy machine, the host hiding the window) three.js brings the context back but those come back black:
// the mic turns into a black shape and the walls go dull. So they are baked again whenever the context returns.
let envRT = null, rebakeOnRestore = true, restores = 0;
function bakeEnv() {
  const old = scene.environment; scene.environment = caveEnvironment(); if (old && old !== scene.environment) old.dispose();
  if (!state.modelOk) return;
  const pm = new THREE.PMREMGenerator(renderer), rt = pm.fromScene(scene, 0.03, 0.1, 60, { position: new THREE.Vector3(0, 1.4, 0.5) }); pm.dispose();
  scene.environment.dispose(); if (envRT) envRT.dispose(); envRT = rt; scene.environment = rt.texture;
}
canvas.addEventListener('webglcontextrestored', () => { restores++; if (rebakeOnRestore) bakeEnv(); });
Promise.all([buildMic(), buildArch()]).then(() => {
  state.modelOk = true; bakeEnv();
  $('loading').remove(); post({ cmd: 'model', ok: true });
}).catch((e) => { $('loading').textContent = 'A model would not load.'; post({ cmd: 'model', ok: false, why: String(e && e.message || e) }); });

// ------------------------------------------------------------------------------------------------ plates over the stations
const plates = {};
function makePlates() {
  for (const s of info.slots) {
    const d = document.createElement('div'); d.className = 'plate'; d.dataset.slot = s.slot; d.innerHTML = `<div class="w">${s.word}</div><div class="s"></div>`;
    d.addEventListener('click', () => select(s.slot));
    d.addEventListener('dblclick', () => toggle(s.slot));
    stage.appendChild(d); plates[s.slot] = d;
  }
}
const v3 = new THREE.Vector3();
function toScreen(p) { v3.copy(p).project(camera); const r = canvas.getBoundingClientRect(); return [(v3.x + 1) / 2 * r.width, (1 - v3.y) / 2 * r.height, v3.z]; }
function placePlates() {
  for (const [slot, d] of Object.entries(plates)) {
    const st = stations[slot]; if (!st) continue;
    // every plate is fixed to its own station, none floats (2026-11-25 review round 2): REVERB's on the arch's keystone
    // (it waits for the arch; on the floor it stacked on DOUBLE's), ECHO's on its frame's top rail (at the frame's foot it
    // covered the vise), the others at their station's foot
    if (Number(slot) === S.ECHO && !st.foot) { st.foot = new THREE.Vector3(st.base.x, st.base.y + 1.76, st.base.z - 0.02); st.onTop = true; }   // standing on the frame's top rail (its bottom edge on the rail): at the frame's foot it covered the vise
    const side = false, over = !!st.onTop, [x, y] = toScreen(st.plateAt || st.foot || st.base);
    d.style.visibility = Number(slot) === S.REVERB && !st.plateAt ? 'hidden' : '';
    d.classList.toggle('side', side); d.classList.toggle('over', over);
    d.style.left = `${x}px`; d.style.top = `${over ? y : Math.min(y + 4, stage.clientHeight - 58)}px`;
    const on = isOn(Number(slot)); d.classList.toggle('on', on); d.classList.toggle('sel', Number(slot) === selected);
    setText(d.querySelector('.s'), on ? '● ON' : '✕ OFF');
  }
}

// ------------------------------------------------------------------------------------------------ drawing a frame
function fit() {
  const w = stage.clientWidth, h = stage.clientHeight; if (!w || !h) return;
  renderer.setSize(w, h, false); camera.aspect = w / h; camera.updateProjectionMatrix();
}
new ResizeObserver(fit).observe(stage); fit();
let lastT = performance.now(), inGlow = 0;
function draw(now) {
  const dt = Math.min(0.1, Math.max(0, (now - lastT) / 1000)); lastT = now; const t = now / 1000;
  // the camera: home, turned a little by a drag
  camera.position.copy(HOME.pos); const look = HOME.look.clone();
  if (solo() >= 0 && stations[solo()]) { const b = stations[solo()].base; camera.position.x += b.x * 0.45; camera.position.z += 0.4; look.x += b.x * 0.75; look.z += (b.z - look.z) * 0.35; }
  camera.position.x += Math.sin(yaw) * 2.2; camera.position.y += pitch * 2.0; camera.lookAt(look);
  if (info) {
    // the mic: glows with the voice coming in
    inGlow = Math.max(inGlow * Math.exp(-dt / 0.18), Math.min(1, meters.in * 2.5));
    if (micGlow) { micGlow.material.opacity = 0.15 + 0.85 * inGlow; micGlow.scale.setScalar(0.9 + 0.8 * inGlow); }
    // TUNE: the fork shakes as hard as it pulls
    const fork = stations[S.TUNE], tuneOn = isOn(S.TUNE), pull = tuneOn && meters.voiced ? Math.min(1, Math.abs(meters.sung - meters.heard) * 2.5) : 0;
    if (fork) fork.silver.color.setScalar(tuneOn ? 1 : 0.3);
    if (fork) fork.prongs.forEach((p, i) => { p.position.x = (i ? 1 : -1) * (0.17 + Math.sin(t * 2 * Math.PI * 31) * 0.022 * pull); });
    // DOUBLE: how many copies, how far apart, how far out of step
    const dOn = isOn(S.DOUBLE), four = val(S.DOUBLE, 'Voices', 0) >= 0.5, width = val(S.DOUBLE, 'Width', 100) / 100, detune = val(S.DOUBLE, 'Detune', 10) / 50;
    doubles.forEach((h, i) => {
      const n = four ? 4 : 2, show = i < n; h.visible = show; if (!show) return;
      const spread = (n === 2 ? (i ? 1 : -1) * 0.38 : [-0.6, -0.2, 0.2, 0.6][i]) * (0.35 + 0.65 * width);
      h.position.x = spread; h.position.z = (i % 2 ? -0.08 : 0.08); h.rotation.y = Math.sin(t * (0.7 + i * 0.37)) * 0.25 * detune;
    });
    if (stations[S.DOUBLE] && stations[S.DOUBLE].ice) { const m = stations[S.DOUBLE].ice; m.opacity = dOn ? 0.86 : 0.3; m.emissive.setHex(dOn ? 0x2a3036 : 0x050607); }
    // FILTER: the pane redraws when its knobs move
    drawPane(false);
    if (stations[S.FILTER] && stations[S.FILTER].face) stations[S.FILTER].face.material.emissiveIntensity = isOn(S.FILTER) ? 0.6 : 0.12;
    // ECHO: rings at the song's tempo; the canyon goes dark when off
    emitRings(t, dt);
    if (stations[S.ECHO]) for (const v of stations[S.ECHO].views) v.material.color.setScalar(isOn(S.ECHO) ? 1 : 0.28);
    // REVERB: the tunnel lights up with the reverb's level, and the air thickens with the room's size
    const rOn = isOn(S.REVERB), wet = val(S.REVERB, 'Wet', 35) / 100, size = val(S.REVERB, 'Room size', 50) / 100, decay = val(S.REVERB, 'Decay', 54) / 100;
    const breathe = rOn ? Math.min(1, meters.out * 2) * (0.3 + 0.7 * decay) : 0, lit = solo() >= 0 ? 0.2 : rOn ? Math.min(1, 0.25 + wet * 1.1 + 0.25 * breathe) : 0;
    corridorGlowMat.color.setScalar(0.18 + 0.82 * lit);
    for (const l of corridorLights) l.intensity = (2 + 34 * lit) * l.userData.base;
    scene.fog.color.copy(FOG_DARK).lerp(FOG_PALE, lit * 0.3);   // a little paler: the light is the corridor's own
    scene.fog.density = 0.022 + (rOn ? 0.03 * size : solo() >= 0 ? 0.012 : 0);
    // DEEP: the glass darkens and the voice's light sinks as the pitch goes down
    const mir = stations[S.DEEP];
    if (mir) {
      const mOn = isOn(S.DEEP), semis = val(S.DEEP, 'Pitch', -5), u = (semis + 12) / 24;   // 0 = an octave down, 1 = an octave up
      mir.silver.color.setScalar(mOn ? 1 : 0.3);
      mir.glass.tint.value.setScalar(mOn ? 0.3 + 0.75 * u : 0.12);   // -5 (the Drugs pitch): 0.6; an octave down: 0.3
      mir.glass.sink.value = mOn ? (0.5 - u) * 0.36 : 0;               // an octave down: the picture sunk 18% of the glass
    }
    // TELEPHONE: the handset rattles with the voice coming out; the silver dial goes dark when off
    const tel = stations[S.PHONE];
    if (tel) {
      const pOn = isOn(S.PHONE), shake = pOn ? THREE.MathUtils.clamp((20 * Math.log10(meters.out + 1e-6) + 42) / 28, 0, 1) * (0.4 + 0.6 * val(S.PHONE, 'Crunch', 30) / 100) : 0;
      tel.silver.color.setScalar(pOn ? 1 : 0.3); tel.card.color.setScalar(pOn ? 0.92 : 0.25);
      // on each loud syllable (the output jumps 4 dB over its own last 300 ms) the handset hops off the cradle and the body
      // jumps; between them it chatters, about 0.14 rad while singing. 2026-11-25 review round 3: a 0.05 rad tilt and a 1 cm hop were 1 px at window size
      const lvl = 20 * Math.log10(meters.out + 1e-6);
      if (pOn && lvl > tel.slow + 3 && lvl > -36) tel.kick = 1;
      tel.slow += (lvl - tel.slow) * Math.min(1, dt / 0.3); tel.kick = pOn ? Math.max(0, tel.kick - dt / 0.18) : 0;
      const k2 = tel.kick * tel.kick, chat = Math.sin(t * 2 * Math.PI * 7.3) + 0.6 * Math.sin(t * 2 * Math.PI * 13.1 + 1.7);
      tel.handset.rotation.z = (0.2 * chat * shake + 0.26 * k2 * Math.sin(t * 2 * Math.PI * 5.1)) * (pOn ? 1 : 0);
      tel.handset.position.y = 0.25 + (0.016 * Math.abs(chat) * shake + 0.045 * k2) * (pOn ? 1 : 0);
      tel.ph.position.y = tel.phY + 0.012 * k2;
      // how far the handset's far cup travels on screen from where it lies at rest, in page px (the window test's measure):
      // the cup through the body's matrix at rest, and through the handset's as it is now
      tel.ph.updateMatrixWorld(true);
      const now = toScreen(tel.handset.localToWorld(tel.cup.set(0.215, -0.03, 0)));
      const rest = toScreen(tel.cup.set(0.215, 0.25 - 0.03, -0.04).applyMatrix4(tel.ph.matrixWorld).sub(new THREE.Vector3(0, tel.ph.position.y - tel.phY, 0)));
      state.handsetPx = Math.max(state.handsetPx || 0, Math.hypot(now[0] - rest[0], now[1] - rest[1]));
    }
    // COMPRESSOR: the jaws close on the ice by how many dB the voice is squeezed (12 dB = as far as they go)
    const vise = stations[S.COMP], sq = $('squeeze');
    if (vise) {
      const cOn = isOn(S.COMP), db = cOn ? Math.max(0, meters.squeeze || 0) : 0;
      vise.squeeze += (db - vise.squeeze) * Math.min(1, dt / 0.06);
      const k = Math.min(1, vise.squeeze / 12), w = 0.2 * (1 - 0.45 * k), h = 0.2 * (1 + 0.2 * k), d = 0.2 * (1 + 0.25 * k);
      vise.block.scale.set(w, h, d); vise.block.position.set(vise.face0 - w / 2, 0.13 + h / 2, 0);
      vise.jaw.position.x = vise.face0 - w - 0.016;   // its face is 1.6 cm thick
      vise.gun.color.setHex(cOn ? 0xb4bcc4 : 0x3a4148); vise.lamp.intensity = cOn ? 5 : 1.5; vise.silver.color.setScalar(cOn ? 1 : 0.4);
      vise.ice.opacity = cOn ? 0.94 : 0.7; vise.ice.emissive.setHex(cOn ? 0x3a434b + Math.round(k * 60) * 0x010101 : 0x050607);   // brighter the harder it is pressed
      if (cOn && vise.squeeze > 0.3) {
        const [x, y] = toScreen(vise.base.clone().add(new THREE.Vector3(0, 1.0, 0)));   // just over the jaws
        sq.style.left = `${x}px`; sq.style.top = `${y}px`; sq.innerHTML = `−${vise.squeeze.toFixed(1)} dB<small>squeezed</small>`;
      } else sq.innerHTML = '';
    }
    // stations that are off go dark; the one being set stands in a white ring
    for (const [slot, st] of Object.entries(stations)) st.ring.visible = Number(slot) === selected;
    // the tuner's reading over the fork
    const ro = $('readout');
    if (fork && tuneOn && meters.voiced) {
      const [x, y] = toScreen(new THREE.Vector3(fork.base.x, 2.45, fork.base.z)), cents = Math.round((meters.heard - Math.round(meters.heard)) * 100);
      ro.style.left = `${x}px`; ro.style.top = `${y}px`;
      ro.innerHTML = `${noteName(meters.sung)}<small>you sang ${noteName(meters.heard)} ${cents >= 0 ? '+' : ''}${cents}¢</small>`;
    } else ro.innerHTML = '';
    // the snow
    const p = snow.geometry.attributes.position, fall = 0.12 + 0.5 * Math.min(1, meters.out * 2);
    for (let i = 0; i < p.count; i++) { let y = p.getY(i) - fall * dt * (0.5 + hash(i, 4, 4)); if (y < 0) y += H; p.setY(i, y); p.setX(i, p.getX(i) + Math.sin(t * 0.4 + i) * 0.002); }
    p.needsUpdate = true;
    placePlates();
  }
  renderer.render(scene, camera); state.frames++;
}
// window.__filmT (seconds, set by the window test's FILM mode): draw on the sound's clock, so a film runs at real speed
function loop(now) { draw(window.__filmT != null ? window.__filmT * 1000 : now); requestAnimationFrame(loop); }
requestAnimationFrame(loop);

// ------------------------------------------------------------------------------------------------ clicking the cave
const ray = new THREE.Raycaster(), ndc = new THREE.Vector2();
function slotAt(e) {
  const r = canvas.getBoundingClientRect(); ndc.set(((e.clientX - r.left) / r.width) * 2 - 1, -((e.clientY - r.top) / r.height) * 2 + 1);
  ray.setFromCamera(ndc, camera);
  const targets = []; for (const st of Object.values(stations)) targets.push(st.group);
  if (stations[S.REVERB] && stations[S.REVERB].arch) targets.push(stations[S.REVERB].arch); targets.push(corridorGlow, ...corridorParts);
  const hit = ray.intersectObjects(targets.filter((o) => o.visible !== false), true)[0]; if (!hit) return -1;
  for (let o = hit.object; o; o = o.parent) {
    if (o.userData && o.userData.slot !== undefined) return solo() >= 0 && o.userData.slot !== solo() ? -1 : o.userData.slot;
    if (solo() >= 0) continue;
    if (o === corridorGlow || corridorParts.includes(o) || (stations[S.REVERB] && o === stations[S.REVERB].arch)) return S.REVERB;
  }
  return -1;
}
let drag = null;
canvas.addEventListener('pointerdown', (e) => { try { canvas.setPointerCapture(e.pointerId); } catch (err) { /* a made-up pointer */ } drag = { x: e.clientX, y: e.clientY, yaw, pitch, moved: false }; });
canvas.addEventListener('pointermove', (e) => {
  if (drag) { const dx = e.clientX - drag.x, dy = e.clientY - drag.y; if (Math.hypot(dx, dy) > 4) drag.moved = true;
    yaw = THREE.MathUtils.clamp(drag.yaw - dx * 0.002, -0.45, 0.45); pitch = THREE.MathUtils.clamp(drag.pitch + dy * 0.002, -0.25, 0.35); return; }
  canvas.classList.toggle('over', info && slotAt(e) >= 0);
});
canvas.addEventListener('pointerup', (e) => { if (drag && !drag.moved) { const s = slotAt(e); if (s >= 0) select(s); } drag = null; });
canvas.addEventListener('pointercancel', () => { drag = null; });
canvas.addEventListener('dblclick', (e) => { const s = slotAt(e); if (s >= 0) toggle(s); else { yaw = 0; pitch = 0; } });

// ------------------------------------------------------------------------------------------------ the controls
function setParam(id, v) { const p = byId.get(id); if (!p) return; v = Math.min(p.max, Math.max(p.min, v)); value.set(id, v); post({ cmd: 'param', id, value: v }); }
function toggle(slot) { const id = idOf(slot, 'On'); post({ cmd: 'gesture', id, begin: true }); setParam(id, isOn(slot) ? 0 : 1); post({ cmd: 'gesture', id, begin: false }); refreshPanel(); }
function select(slot) { selected = slot; state.selected = slot; buildKnobs(); }
const knobEls = new Map();
// names too wide for a knob: the knob shows the short word, its full name is the tooltip
const SHORT = { 'Feedback mode': 'Mode', 'Stereo offset': 'Offset', Sep: 'Width' };
// values too wide for a knob, said shorter (the plugin's words stay whole in FL's own view)
const compact = (w) => String(w || '').replace(/ STEPS? · /, ' × ').replace('Harmonic minor', 'Harm. minor').replace('Old telephone', 'Old phone').replace(/ semitones?$/, ' st');
// a silver knob: drag up or down (shift for fine), the wheel, double-click for its starting value
function knob(p, small) {
  const el = document.createElement('div'); el.className = 'knob' + (small ? ' small' : ''); el.dataset.id = p.id;
  el.title = p.name;
  el.innerHTML = `<div class="kl">${(SHORT[p.name] || p.name).toUpperCase()}</div><svg viewBox="-32 -32 64 64">
    <defs><radialGradient id="cap${p.id}" cx="40%" cy="32%" r="75%"><stop offset="0" stop-color="#ffffff"/><stop offset="0.45" stop-color="#c3ccd5"/><stop offset="1" stop-color="#59636e"/></radialGradient></defs>
    <path class="track" fill="none" stroke="#2b333c" stroke-width="5" stroke-linecap="round"/>
    <path class="arc" fill="none" stroke="#ffffff" stroke-width="5" stroke-linecap="round"/>
    <circle r="19" fill="#0b0e12" stroke="#7d8792" stroke-width="1.5"/><circle r="16" fill="url(#cap${p.id})"/>
    <line class="ptr" x1="0" y1="-5" x2="0" y2="-15" stroke="#0b0e12" stroke-width="3.5" stroke-linecap="round"/></svg><div class="kv"></div>`;
  const arcPath = (a0, a1) => { const r = 27, p0 = [Math.sin(a0) * r, -Math.cos(a0) * r], p1 = [Math.sin(a1) * r, -Math.cos(a1) * r]; return `M${p0[0].toFixed(2)},${p0[1].toFixed(2)} A${r},${r} 0 ${a1 - a0 > Math.PI ? 1 : 0} 1 ${p1[0].toFixed(2)},${p1[1].toFixed(2)}`; };
  const A0 = -0.75 * Math.PI, A1 = 0.75 * Math.PI;
  el.querySelector('.track').setAttribute('d', arcPath(A0, A1));
  const steps = p.choices ? p.choices.length - 1 : p.unit === 6 ? 1 : 0;   // 6: frost::Unit::Switch (ON / OFF), two steps
  const show = () => {
    const v = value.has(p.id) ? value.get(p.id) : p.def, f = (v - p.min) / (p.max - p.min || 1), a = A0 + f * (A1 - A0);
    el.querySelector('.arc').setAttribute('d', f > 0.004 ? arcPath(A0, a) : ''); el.querySelector('.ptr').setAttribute('transform', `rotate(${(a * 180 / Math.PI).toFixed(1)})`);
    el.querySelector('.kv').textContent = compact(words.get(p.id));
  };
  let d = null;
  el.addEventListener('pointerdown', (e) => { try { el.setPointerCapture(e.pointerId); } catch (err) { /* made-up pointer */ } d = { y: e.clientY, v: value.get(p.id) ?? p.def, moved: false }; dragParam = p.id; post({ cmd: 'gesture', id: p.id, begin: true }); });
  el.addEventListener('pointermove', (e) => {
    if (!d) return; if (Math.abs(d.y - e.clientY) > 3) d.moved = true; const span = p.max - p.min, px = e.shiftKey ? 900 : 220;
    // a knob of a few choices moves a choice every 18-40 px (spread over 220 px, a two-choice knob needed a 110 px drag)
    let v = steps ? d.v + Math.round((d.y - e.clientY) / Math.min(40, Math.max(18, (e.shiftKey ? 900 : 220) / steps))) : d.v + (d.y - e.clientY) / px * span; setParam(p.id, v); show();
  });
  const up = () => {
    if (d && !d.moved && steps === 1) { setParam(p.id, (value.get(p.id) ?? p.def) >= 0.5 ? p.min : p.max); show(); }   // a two-way knob flips on a click
    if (d) post({ cmd: 'gesture', id: p.id, begin: false }); d = null; dragParam = -1;
  };
  el.addEventListener('pointerup', up); el.addEventListener('pointercancel', up);
  el.addEventListener('dblclick', () => { post({ cmd: 'gesture', id: p.id, begin: true }); setParam(p.id, p.def); post({ cmd: 'gesture', id: p.id, begin: false }); show(); });
  el.addEventListener('wheel', (e) => { e.preventDefault(); const span = p.max - p.min; let v = (value.get(p.id) ?? p.def) - Math.sign(e.deltaY) * (steps ? 1 : span / 100); setParam(p.id, v); show(); }, { passive: false });
  knobEls.set(p.id, show); show();
  return el;
}
// a block with more than five knobs shows its five main ones; MORE shows the rest (2026-11-25 review: REVERB showed 11)
const MAIN = { [S.TUNE]: ['Key', 'Scale', 'Speed', 'Amount', 'Transpose'], [S.ECHO]: ['Time', 'Feedback', 'Wet', 'Feedback mode', 'Cutoff'],
  [S.FILTER]: ['Low cut', 'High cut', 'Boom', 'Box', 'Honk'],   // MORE: Slope and the three bells' Hz (2026-11-26)
  [S.REVERB]: ['Room size', 'Decay', 'Pre-delay', 'High cut', 'Wet'],
  [S.COMP]: ['Hit', 'Ride', 'Mode', 'Auto gain', 'Makeup'] };   // RIDE beside HIT: the verse's evenness (review round 3)
const moreOpen = new Set();
// the second row's order where it should line up under the first: each Hz under its own bell (null leaves a column empty)
const REST = { [S.FILTER]: ['Slope', null, 'Boom Hz', 'Box Hz', 'Honk Hz'] };
function buildKnobs() {
  const box = $('knobs'); box.innerHTML = ''; knobEls.clear();
  let list = info.params.filter((p) => p.slot === selected && p.name !== 'On' && p.name !== 'Live');
  const main = MAIN[selected], hasMore = !!main && list.length > 5, open = hasMore && moreOpen.has(selected);
  if (hasMore) {
    const rest = list.filter((p) => !main.includes(p.name)), order = REST[selected];
    const tail = order ? [...order.map((n) => n === null ? null : rest.find((p) => p.name === n)), ...rest.filter((p) => !order.includes(p.name))] : rest;
    list = [...main.map((n) => list.find((p) => p.name === n)).filter(Boolean), ...tail.filter((p) => p !== undefined)];
  }
  const shown = hasMore && !open ? list.slice(0, 5) : list;
  // open: two rows on one grid, the five main knobs and LESS on top, the rest under them column for column
  box.classList.toggle('open', open);
  for (const p of shown.slice(0, 5)) box.appendChild(knob(p, open || shown.length > 8));
  if (hasMore) {
    const b = document.createElement('button'); b.id = 'more'; b.className = 'more' + (open ? ' open' : '');
    b.textContent = open ? '‹ LESS' : `MORE (${list.filter(Boolean).length - 5}) ›`; b.title = open ? 'Show only the five main knobs' : 'Show the rest of this block\'s knobs';
    b.addEventListener('click', () => { open ? moreOpen.delete(selected) : moreOpen.add(selected); buildKnobs(); });
    box.appendChild(b);
  }
  for (const p of shown.slice(5)) box.appendChild(p ? knob(p, open || shown.length > 8) : document.createElement('div'));
  const ok = $('outKnob'); ok.innerHTML = '';   // OUTPUT, CLIP (a soft clipper: grit, 2026-11-26), then LIMIT (the rack's last step: never past -1 dB), in the rack's order
  for (const n of ['Output', 'Clip', 'Limit']) { const p = info.params.find((q) => q.slot === S.OUT && q.name === n); if (p) ok.appendChild(knob(p, true)); }
  refreshPanel();
}
// writes words only when they change: the panel is refreshed on every message from the plugin (about 30 a second), and
// a new text node under the pointer between mousedown and mouseup makes WebKit drop the click (the footer ON/OFF button
// did nothing to a real mouse until 2026-11-25; the window test's real click found it)
function setText(el, t) { if (el && el.textContent !== t) el.textContent = t; }
function refreshPanel() {
  const s = info.slots.find((x) => x.slot === selected);
  const bw = $('bWord'); if (bw.textContent !== (s ? s.word : '')) { bw.textContent = s ? s.word : ''; bw.style.fontSize = '';
    for (let f = 26; f >= 18 && bw.scrollWidth > bw.clientWidth; f -= 2) bw.style.fontSize = `${f}px`; }   // COMPRESSOR, TELEPHONE: smaller to fit the column
  setText($('bAbout'), ABOUT[selected] || '');
  const on = isOn(selected), b = $('bOn'); b.classList.toggle('on', on); setText(b, on ? 'ON' : 'OFF');
  for (const show of knobEls.values()) show();
  const live = val(S.TUNE, 'Live', 0) >= 0.5; $('live').classList.toggle('on', live);
  showOrder();
  document.querySelectorAll('#starts button').forEach((x) => x.classList.toggle('on', Number(x.dataset.n) === meters.preset));
}
$('bOn').addEventListener('click', () => toggle(selected));
$('live').addEventListener('click', () => { const id = idOf(S.TUNE, 'Live'); post({ cmd: 'gesture', id, begin: true }); setParam(id, val(S.TUNE, 'Live', 0) >= 0.5 ? 0 : 1); post({ cmd: 'gesture', id, begin: false }); refreshPanel(); });
const dB = (x) => (x > 1e-5 ? 20 * Math.log10(x) : -99);
let pkIn = 0, pkOut = 0;
function showMeters() {
  if (meters.in < 0) return;   // a solo window: the pedal has no meters (its column is hidden)
  pkIn = Math.max(pkIn * 0.9, meters.in); pkOut = Math.max(pkOut * 0.9, meters.out);
  const w = (x) => `${Math.max(0, Math.min(100, (dB(x) + 60) / 60 * 100))}%`;
  $('mIn').querySelector('i').style.width = w(pkIn); $('mOut').querySelector('i').style.width = w(pkOut);
  setText($('mTxt'), pkOut > 1e-4 ? `out ${dB(pkOut).toFixed(1)} dB${pkOut >= 1 ? ' — OVER 0 dB' : ''}` : 'out —');   // under -80 dB: a dash, not "out -98.3 dB"
}

// ------------------------------------------------------------------------------------------------ the order strip
// The plugin's Order knob numbers the 40,320 orders of the eight blocks; its words ARE the order ("TUNE > DEEP > ..."),
// sent with every tick. A drag sends the new words back ({cmd:'order', words}) and the plugin turns them into the number
// (src/frostvocals.hpp orderFromText: the one place that counts).
const orderParam = () => info && info.params.find((p) => p.slot === S.OUT && p.name === 'Order');
let orderHeld = null;
function orderNow() { const p = orderParam(); if (!p) return []; const w = words.get(p.id); return w ? w.split(' > ') : []; }
function showOrder() {
  const box = $('order'), p = orderParam(); if (!p || solo() >= 0 || orderHeld) return;
  const blocks = orderNow(), key = blocks.join() + '|' + blocks.map((w) => isOn(slotOfWord(w)) ? 1 : 0).join();   // not 'words': that is the plugin's word map, used below
  if (box.dataset.key === key) return; box.dataset.key = key;
  box.querySelectorAll('.chip, .gt').forEach((e) => e.remove());
  blocks.forEach((w, i) => {
    if (i) { const g = document.createElement('span'); g.className = 'gt'; g.textContent = '›'; box.appendChild(g); }
    const c = document.createElement('span'); c.className = 'chip' + (isOn(slotOfWord(w)) ? ' on' : ''); c.textContent = (isOn(slotOfWord(w)) ? '' : '× ') + w; c.dataset.word = w; box.appendChild(c);   // off: dark AND an x, like its plate
    c.addEventListener('pointerdown', (e) => { try { c.setPointerCapture(e.pointerId); } catch (err) { /* a made-up pointer */ } orderHeld = { chip: c, x: e.clientX, moved: false }; c.classList.add('held'); e.stopPropagation(); });
    c.addEventListener('pointermove', (e) => {
      if (!orderHeld || orderHeld.chip !== c) return; if (Math.abs(e.clientX - orderHeld.x) > 6) orderHeld.moved = true; if (!orderHeld.moved) return;
      // slide it past whichever neighbour's middle the pointer has crossed
      const chips = [...box.querySelectorAll('.chip')], at = chips.indexOf(c);
      for (const [n, dir] of [[chips[at - 1], -1], [chips[at + 1], 1]]) {
        if (!n) continue; const r = n.getBoundingClientRect(), mid = r.left + r.width / 2;
        if ((dir < 0 && e.clientX < mid) || (dir > 0 && e.clientX > mid)) { dir < 0 ? box.insertBefore(c, n) : box.insertBefore(c, n.nextSibling); }
      }
      // keep one › between each pair
      box.querySelectorAll('.gt').forEach((g) => g.remove());
      [...box.querySelectorAll('.chip')].forEach((x, i) => { if (i) { const g = document.createElement('span'); g.className = 'gt'; g.textContent = '›'; box.insertBefore(g, x); } });
    });
    const up = () => {
      if (!orderHeld || orderHeld.chip !== c) return; const moved = orderHeld.moved; orderHeld = null; c.classList.remove('held');
      if (!moved) return;   // a click: picked in the click handler below
      c.dataset.dragged = '1';
      const want = [...box.querySelectorAll('.chip')].map((x) => x.dataset.word).join(' > ');
      if (want !== orderNow().join(' > ')) { post({ cmd: 'order', words: want }); words.set(p.id, want); }   // shown at once; the next tick confirms it
      box.dataset.key = ''; showOrder();
    };
    c.addEventListener('pointerup', up); c.addEventListener('pointercancel', up);
    // a click picks the block (on click, not on the press's release: WebKit now and then drops a press, and a pick should
    // not depend on it); the click that ends a drag does not
    c.addEventListener('click', () => { if (c.dataset.dragged) { delete c.dataset.dragged; return; } select(slotOfWord(w)); box.dataset.key = ''; showOrder(); });
  });
}
// a solo window: only its own station (and the corridor) stands in the cave. Run again when a station is built later (the
// DOUBLE station waits for the mic model, and so once stood in the Tune window)
function hideOthers() {
  if (solo() < 0) return; for (const [slot, st] of Object.entries(stations)) st.group.visible = Number(slot) === solo() || Number(slot) === S.REVERB;
  // Deep Voice alone: its camera stands nearer the mirror (see draw), so the mirror turns again to show that camera the mic
  const m = stations[S.DEEP]; if (solo() === S.DEEP && m) m.group.rotation.y = facing(S.DEEP, m.base.x * 0.45, HOME.pos.z + 0.4);
}
function slotOfWord(w) { const s = info && info.slots.find((x) => x.word === w); return s ? s.slot : -1; }

// ------------------------------------------------------------------------------------------------ from the plugin
window.frostVocals = {
  info(j) {
    info = j; for (const p of j.params) { byId.set(p.id, p); if (!value.has(p.id)) value.set(p.id, p.def); }
    const st = $('starts'); st.querySelectorAll('button').forEach((b) => b.remove());
    // a starting point's button word: its name, or a short one where the name will not fit the top row (FL's preset
    // list keeps the full name; 2026-11-26: GAUNTLET NARRATOR pushed the page past the window and LIMIT out of reach)
    const START_WORD = { 'Gauntlet narrator': 'Gauntlet' };
    j.starts.forEach((s, n) => { const b = document.createElement('button'); b.textContent = (START_WORD[s.name] || s.name).toUpperCase(); b.title = s.name + ': ' + s.about; b.dataset.n = n;
      b.addEventListener('click', () => post({ cmd: 'preset', n })); st.appendChild(b); });
    if (j.solo >= 0) {   // Frost: Tune / Frost: Vocal Double: the cave with this block's station only
      selected = j.solo; state.selected = j.solo;
      document.querySelector('.title').textContent = 'FROST ' + j.slots[0].name.toUpperCase();
      document.title = 'Frost ' + j.slots[0].name;
      $('starts').style.display = 'none'; $('outCol').style.display = 'none'; $('order').style.display = 'none';
      $('live').style.display = j.solo === S.TUNE ? '' : 'none';
      document.querySelector('footer').style.gridTemplateColumns = '200px 1fr';
      hideOthers();
    }
    if (!Object.keys(plates).length) makePlates();
    buildKnobs(); state.ready = true; drawPane(true); showOrder();
  },
  tick(vals, m) {
    for (const [id, v, w] of vals) { if (id !== dragParam) value.set(id, v); words.set(id, w); }
    if (m) meters = m;
    if (info) { refreshPanel(); showMeters(); }
    draw(performance.now());
  },
};
// for the host test: where on the page (client px) a plate or a knob is
window.frostVocalsTest = {
  // the filter pane's drawn band: the highest point of the white line (canvas y, smaller = higher) between two frequencies,
  // read off the pane's own pixels (2026-11-26: BOOM must draw a rise over the 0 dB line at y 150)
  paneRise(f1, f2) { if (!paneCanvas) return -1; drawPane(true); const g = paneCanvas.getContext('2d'), Wc = paneCanvas.width;
    const X = (f) => Math.round(24 + (Wc - 48) * Math.log(f / 20) / Math.log(1000)), x1 = X(f1), x2 = X(f2), d = g.getImageData(x1, 90, x2 - x1, 220).data;
    let best = 999; for (let i = 0; i < d.length; i += 4) if (d[i] > 245 && d[i + 1] > 245 && d[i + 2] > 245 && d[i + 3] > 245) { const y = 90 + Math.floor(i / 4 / (x2 - x1)); if (y < best) best = y; }
    return best; },
  // which plates stand over ANOTHER station's object (its plinth not counted): [plate word, station slot, share of the
  // object's screen box the plate covers]. The window test wants none over 15%.
  covers() {
    const out = [], r0 = canvas.getBoundingClientRect(), p = new THREE.Vector3();
    const rects = Object.entries(plates).filter(([, d]) => d.style.visibility !== 'hidden').map(([ps, d]) => { const r = d.getBoundingClientRect(); return [ps, d, r.left - r0.left, r.top - r0.top, r.right - r0.left, r.bottom - r0.top]; });
    for (const [slot, st] of Object.entries(stations)) {
      if (!st.group.visible || Number(slot) === S.REVERB) continue;
      st.group.updateMatrixWorld(true); const pts = [];
      // the object's own points (about 300 a mesh), its plinth and floor ring left out
      st.group.traverse((o) => {
        if (!o.isMesh || o.userData.plinth || o === st.ring || (o.parent && o.parent.userData.plinth) || !o.geometry.attributes.position) return;
        const a = o.geometry.attributes.position, step = Math.max(1, Math.floor(a.count / 300));
        for (let i = 0; i < a.count; i += step) { p.fromBufferAttribute(a, i).applyMatrix4(o.matrixWorld); const [x, y] = toScreen(p); pts.push([x, y]); }
      });
      if (!pts.length) continue;
      for (const [ps, d, x0, y0, x1, y1] of rects) {
        if (ps === slot) continue;
        const n = pts.filter(([x, y]) => x >= x0 && x <= x1 && y >= y0 && y <= y1).length, share = n / pts.length;
        if (share > 0.02) out.push([d.querySelector('.w').textContent, Number(slot), Math.round(share * 100) / 100]);
      }
    }
    return out;
  },

  plate(slot) { const r = plates[slot].getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; },
  station(slot) { const st = stations[slot]; const p = slot === S.REVERB ? new THREE.Vector3(0, 2.6, BACK + 0.9) : st.base.clone().add(new THREE.Vector3(0, 0.9, 0)); const [x, y] = toScreen(p); const r = canvas.getBoundingClientRect(); return [r.left + x, r.top + y]; },
  view() { return [yaw, pitch]; },
  more(open) { open ? moreOpen.add(selected) : moreOpen.delete(selected); buildKnobs(); return document.querySelectorAll('#knobs .knob').length; },
  knob(id) { const el = document.querySelector(`.knob[data-id="${id}"] svg`); if (!el) return null; const r = el.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; },
  selected() { return selected; },
  shown() { return Object.entries(stations).filter(([, st]) => st.group.visible).map(([k]) => Number(k)).join(','); },
  wordFits() { const b = $('bWord'); return b.scrollWidth <= b.clientWidth; },
  // the new stations' moving parts: the vise's jaw (x, m), the mirror's light (y) and glass (grey), the handset's tilt
  jaw() { return stations[S.COMP].jaw.position.x; },
  mirror() { const g = stations[S.DEEP].glass; return { ref: -g.sink.value, glass: g.tint.value.r }; },
  phone() { return stations[S.PHONE].handset.rotation.z; },
  handsetPx(reset) { const v = state.handsetPx || 0; if (reset) state.handsetPx = 0; return v; },
  ringsOut() { return echoRings.filter((r) => r.mesh.visible && r.mesh.material.opacity > 0.05).length; },
  showRings(on) { for (const r of echoRings) r.mesh.material.visible = !!on; return echoRings.length; },
  // where the handset and the echo window stand on the page, and half their size there: [x, y, r] for a pixel check
  spotOf(which) {
    const st = which === 'phone' ? stations[S.PHONE] : stations[S.ECHO], r0 = canvas.getBoundingClientRect();
    const c = which === 'phone' ? st.handset.getWorldPosition(new THREE.Vector3()) : st.group.localToWorld(new THREE.Vector3(0, 0.97, 0));
    const half = which === 'phone' ? 0.3 : 0.42, a = toScreen(c), b = toScreen(c.clone().add(new THREE.Vector3(half, 0, 0)));
    return [r0.left + a[0], r0.top + a[1], Math.abs(b[0] - a[0])];
  },
  orderWords() { return orderNow().join(' > '); },
  chip(word) { const c = document.querySelector(`#order .chip[data-word="${word}"]`); if (!c) return null; const r = c.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; },
  look(y, p) { yaw = y; pitch = p; },
  // how tall the filter pane's reading stands on screen, in CSS px: the font size the last drawing used (read back off
  // the canvas), times how wide the pane stands on screen over its 640 px canvas
  setPaneFont(px) { paneFont = px; drawPane(true); return paneFontDrawn; },
  paneTextPx() { const f = stations[S.FILTER] && stations[S.FILTER].face; if (!f) return 0; const b = new THREE.Box3().setFromObject(f), y = (b.min.y + b.max.y) / 2, z = (b.min.z + b.max.z) / 2; const a = toScreen(new THREE.Vector3(b.min.x, y, z)), c = toScreen(new THREE.Vector3(b.max.x, y, z)); return paneFontDrawn * Math.abs(c[0] - a[0]) / paneCanvas.width; },
  // every knob word (name and value) wider than its knob less 8 px, so neighbours keep 12 px between them
  // mean brightness (0-255) of the mic's body and of the left wall as drawn, the grille's glow hidden so the voice
  // cannot light it: a black mic or a dull cave (see bakeEnv) reads low here
  bright() {
    if (!state.modelOk) return null;
    const glow = micGlow && micGlow.visible; if (micGlow) micGlow.visible = false; draw(performance.now()); if (micGlow) micGlow.visible = glow;
    const r = canvas.getBoundingClientRect(), k = canvas.width / r.width, c = document.createElement('canvas'); c.width = canvas.width; c.height = canvas.height;
    const g = c.getContext('2d', { willReadFrequently: true }); g.drawImage(canvas, 0, 0);
    const mean = (p, half) => { const [x, y] = toScreen(p), d = g.getImageData(Math.round((x - half) * k), Math.round((y - half) * k), Math.round(2 * half * k), Math.round(2 * half * k)).data; let t = 0; for (let i = 0; i < d.length; i += 4) t += 0.2126 * d[i] + 0.7152 * d[i + 1] + 0.0722 * d[i + 2]; return t / (d.length / 4); };
    // the wall on whichever side this camera shows (a solo window looks at its station, so one side can be off the picture)
    const onPic = (p) => { const [x, y] = toScreen(p); return x > 20 && x < r.width - 20 && y > 20 && y < r.height - 20; };
    const wallAt = [new THREE.Vector3(-W * 0.82, 2.4, -1.5), new THREE.Vector3(W * 0.82, 2.4, -1.5)].find(onPic);
    return { mic: Math.round(mean(new THREE.Vector3(0, 1.45, 0.9), 7)), wall: wallAt ? Math.round(mean(wallAt, 14)) : -1, restores };
  },
  // drop the WebGL context and give it back (the host can do this to a hidden window); rebake = false is the control
  async loseContext(rebake = true) {
    rebakeOnRestore = rebake; const x = renderer.getContext().getExtension('WEBGL_lose_context'); if (!x) return 'no extension';
    const wait = (ev, ms) => new Promise((ok) => { const t = setTimeout(() => ok('no ' + ev + ' in ' + ms + ' ms'), ms); canvas.addEventListener(ev, () => { clearTimeout(t); ok(ev); }, { once: true }); });
    const lost = wait('webglcontextlost', 3000); x.loseContext(); const a = await lost; if (a !== 'webglcontextlost') return a;
    // WebKit gives a dropped context back only when asked after the drop has finished, not in the same task
    await new Promise((ok) => setTimeout(ok, 200));
    const back = wait('webglcontextrestored', 6000); try { x.restoreContext(); } catch (e) { return 'restoreContext threw ' + e.message; } const b = await back;
    await new Promise((ok) => setTimeout(ok, 300)); rebakeOnRestore = true; return b === 'webglcontextrestored' ? 'restored' : b;
  },
  tooWide() { const out = []; for (const e of document.querySelectorAll('#knobs .kl, #knobs .kv')) { const r = document.createRange(); r.selectNodeContents(e); const w = r.getBoundingClientRect().width; if (w > e.parentElement.clientWidth - 8) out.push(e.textContent + ' ' + Math.round(w)); } return out; },
};
if (native) post({ cmd: 'ready' });
