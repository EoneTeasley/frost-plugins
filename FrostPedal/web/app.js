// FROST PEDAL -- the phone page. Every name, knob, unit and choice on this page comes from the pedal's own table
// (/api/rig); nothing about the rig is typed here. The pictures are Frost Cab's, placed by its own layout.json.
const $ = s => document.querySelector(s);
const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; };
let RIG = null, ST = null, LAYOUT = null;
let sel = { kind: 'cab' };            // what the strip shows: {kind:'pedal', i} | {kind:'amp'} | {kind:'cab'}
let dragging = false, lastKey = '', shownSound = -1;

async function api(path, post) { const r = await fetch(path, { method: post ? 'POST' : 'GET' }); return r.json(); }
async function act(path) { const s = await api(path, true); if (!s.error) ST = s; render(true); }

const param = id => RIG.params.find(p => p.id === id);
const val = id => ST.v[id];
const knobsOf = code => RIG.params.filter(p => p.owner === code && !p.isOn);

// ---- how a number is shown and stepped, by the knob's own unit
function fmt(p, v) {
  if (p.unit === 'percent') return Math.round(v) + '%';
  if (p.unit === 'db') return (v >= 0 ? '+' : '') + v.toFixed(1) + ' dB';
  if (p.unit === 'hz') return Math.round(v) + ' Hz';
  if (p.unit === 'ms') return Math.round(v) + ' ms';
  if (p.unit === 's') return v.toFixed(2) + ' s';
  return (p.max - p.min <= 20) ? v.toFixed(1) : String(Math.round(v));
}
const stepOf = p => p.unit === 'db' ? 0.5 : p.unit === 's' ? 0.01 : (p.unit === 'number' && p.max - p.min <= 20) ? 0.1 : 1;
const snap = (p, v) => { const s = stepOf(p); return Math.min(p.max, Math.max(p.min, Math.round(v / s) * s)); };

// ---- sending a knob: at most one call every 60 ms while a finger is turning it
const pending = new Map(); let sendTimer = null;
function sendSet(id, v, path) {
  pending.set(id, path || `/api/set?id=${id}&v=${v}`);
  if (sendTimer) return;
  sendTimer = setTimeout(async () => {
    sendTimer = null;
    const calls = [...pending.values()]; pending.clear();
    for (const c of calls) { const s = await api(c, true); if (!dragging && !s.error) { ST = s; render(); } }
  }, 60);
}

// ---- the picked piece's knobs
function dial(p, get, send) {
  const k = el('div', 'knob'), d = el('div', 'dial'), l = el('div', 'lbl', p.knob), t = el('div', 'val');
  const show = v => { d.style.setProperty('--a', (-135 + 270 * (v - p.min) / (p.max - p.min)) + 'deg'); t.textContent = fmt(p, v); };
  show(get());
  let y0 = 0, v0 = 0;
  d.addEventListener('pointerdown', e => { dragging = true; y0 = e.clientY; v0 = get(); d.setPointerCapture(e.pointerId); e.preventDefault(); });
  d.addEventListener('pointermove', e => { if (!d.hasPointerCapture(e.pointerId)) return; const v = snap(p, v0 + (y0 - e.clientY) / 150 * (p.max - p.min)); show(v); send(v); });
  const up = e => { if (!d.hasPointerCapture(e.pointerId)) return; d.releasePointerCapture(e.pointerId); dragging = false; };
  d.addEventListener('pointerup', up); d.addEventListener('pointercancel', up);
  d.addEventListener('dblclick', () => { show(p.def); send(p.def); });
  k.append(d, l, t); return k;
}
function control(p) {
  if (p.unit === 'choice') {
    const c = el('div', 'choice'), row = el('div', 'row');
    const step = n => { const span = p.max - p.min + 1; const v = p.min + ((val(p.id) - p.min + n + span) % span); ST.v[p.id] = v; sendSet(p.id, v); render(true); };
    const a = el('button', 'arrow sm', '◀'), b = el('button', 'arrow sm', '▶');
    a.onclick = () => step(-1); b.onclick = () => step(1);
    row.append(a, el('span', 'val', p.choices[Math.round(val(p.id) - p.min)]), b);
    c.append(row, el('div', 'lbl', p.knob)); return c;
  }
  if (p.unit === 'switch') {
    const c = el('div', 'toggle' + (val(p.id) >= 0.5 ? '' : ' off')), b = el('button', 'sm');
    b.append(el('span', 'dot'), document.createTextNode(val(p.id) >= 0.5 ? 'ON' : 'OFF'));
    b.onclick = () => { const v = val(p.id) >= 0.5 ? 0 : 1; ST.v[p.id] = v; sendSet(p.id, v); render(true); };
    c.append(b, el('div', 'lbl', p.knob)); return c;
  }
  return dial(p, () => val(p.id), v => { ST.v[p.id] = v; sendSet(p.id, v); });
}

function renderStrip() {
  const knobs = $('#knobs'), keep = knobs.scrollLeft; knobs.textContent = '';
  const amp = Math.round(val(RIG.ampId)), cab = Math.round(val(RIG.cabId));
  let name = '', sub = '', list = [], note = '';
  if (sel.kind === 'pedal') {
    const b = RIG.board[sel.i], on = val(b.onId) >= 0.5;
    name = b.name; sub = `PEDAL ${sel.i + 1} OF ${RIG.board.length} · ${on ? 'ON' : 'OFF'}`; list = knobsOf(b.code);
  } else if (sel.kind === 'amp') {
    sub = 'AMP HEAD';
    if (amp === 0) { name = param(RIG.ampId).choices[0]; note = 'Nothing is standing here. Use the arrows by AMP HEAD to stand one up.'; }
    else { name = RIG.amps[amp - 1].name; list = knobsOf(RIG.amps[amp - 1].code); }
  } else {
    name = param(RIG.cabId).choices[cab]; sub = 'CABINET AND MIC';
    list = cab === RIG.cabRotary ? knobsOf(RIG.rotary.code) : cab === RIG.cabNone ? [] : RIG.micIds.map(param);
    list = list.concat(RIG.levelIds.map(param));
  }
  $('#pieceName').textContent = name; $('#pieceSub').textContent = sub;
  if (note) knobs.append(el('div', 'note', note));
  for (const p of list) knobs.append(control(p));
  if (sel.kind === 'cab') {   // the box's own volume: the pedal program's knob, not the rig's
    const p = { knob: 'Box volume', unit: 'db', min: -60, max: 6, def: -12 };
    knobs.append(dial(p, () => ST.masterDb, v => { ST.masterDb = v; sendSet('master', v, `/api/master?db=${v}`); }));
  }
  knobs.scrollLeft = keep;
}

// ---- the amp head standing on its cabinet, placed by Frost Cab's own layout
function renderStack() {
  const box = $('#stack'); box.textContent = '';
  const W = box.clientWidth, H = box.clientHeight;
  const amp = Math.round(val(RIG.ampId)), cab = Math.round(val(RIG.cabId));
  const rotaryWhich = Math.round(val(knobsOf(RIG.rotary.code)[0].id));
  const cabArt = cab < RIG.cabRotary ? cab : cab === RIG.cabRotary ? RIG.cabRotary + rotaryWhich : -1;
  const floorSeat = LAYOUT.heads[0].on.length - 1, seat = cabArt >= 0 ? cabArt : floorSeat;
  const cabCrop = cabArt >= 0 ? LAYOUT.cabs[cabArt].crop : LAYOUT.cabs[1].crop;
  const headCrop = LAYOUT.heads[Math.max(0, amp - 1)].on[seat].crop;
  const bottom = 520, top = Math.min(cabCrop[1], headCrop[1]) - 10;
  const scale = Math.min(H / (bottom - top), W / 380);
  const place = (crop, cls, src, kind, emptyWord) => {
    const d = el(src ? 'div' : 'button', 'hit ' + cls + (sel.kind === kind ? ' sel-corners' : ''));
    d.style.left = (W / 2 + (crop[0] - LAYOUT.W / 2) * scale) + 'px';
    d.style.top = (H - (bottom - crop[1]) * scale) + 'px';
    d.style.width = ((crop[2] - crop[0]) * scale) + 'px'; d.style.height = ((crop[3] - crop[1]) * scale) + 'px';
    if (src) { const im = el('img'); im.src = src; im.style.width = '100%'; im.style.height = '100%'; im.alt = ''; d.append(im); }
    else { d.classList.add('empty', 'ink', 'sm'); d.textContent = emptyWord; }
    d.onclick = () => { sel = { kind }; render(true); };
    box.append(d);
  };
  place(cabCrop, 'cab', cabArt >= 0 ? `art/cab-${cabArt}.png` : null, 'cab', param(RIG.cabId).choices[RIG.cabNone].toUpperCase());
  place(headCrop, 'head', amp > 0 ? `art/head-${amp - 1}-${seat}.png` : null, 'amp', param(RIG.ampId).choices[0].toUpperCase());
}

function renderPedals() {
  const row = $('#pedals'), keep = row.scrollLeft; row.textContent = '';
  RIG.board.forEach((b, i) => {
    const on = val(b.onId) >= 0.5;
    const p = el('div', 'pedal' + (on ? '' : ' off'));
    const pic = el('button', 'pic' + (sel.kind === 'pedal' && sel.i === i ? ' sel-corners' : ''));
    const im = el('img'); im.src = `art/pedal-${b.code}.png`; im.alt = b.name; pic.append(im);
    pic.onclick = () => { sel = { kind: 'pedal', i }; render(true); };
    const sw = el('button', 'sw ink'); sw.append(el('span', 'dot'), document.createTextNode(on ? 'ON' : 'OFF'));
    sw.setAttribute('aria-pressed', on ? 'true' : 'false');
    sw.onclick = () => { sel = { kind: 'pedal', i }; ST.v[b.onId] = on ? 0 : 1; sendSet(b.onId, on ? 0 : 1); render(true); };
    p.append(pic, el('div', 'nm ink', b.name), sw); row.append(p);
  });
  row.scrollLeft = keep;
}

function render(force) {
  if (!RIG || !ST) return;
  const key = JSON.stringify([ST.v, ST.sound, ST.edited, ST.bypass, ST.masterDb, ST.sounds.length, sel, innerWidth, innerHeight]);
  const s = ST.sounds[ST.sound];
  $('#status').textContent = ST.audio ? (ST.in > 0.003 ? 'GUITAR HEARD' : 'NO GUITAR SIGNAL') : 'NO SOUND DEVICE OPEN';
  if (key === lastKey && !force) return;
  lastKey = key;
  const pw = $('#power'); pw.setAttribute('aria-pressed', ST.bypass ? 'false' : 'true');
  $('#powerWord').textContent = ST.bypass ? 'STRAIGHT THROUGH' : 'ON';
  $('#soundName').textContent = s ? s.name : '';
  $('#soundSub').textContent = `SOUND ${ST.sound + 1} OF ${ST.sounds.length}` + (s && s.yours ? ' · YOURS' : '') + (ST.edited ? ' · CHANGED' : '');
  $('#ampName').textContent = param(RIG.ampId).choices[Math.round(val(RIG.ampId))];
  $('#cabName').textContent = param(RIG.cabId).choices[Math.round(val(RIG.cabId))];
  renderPedals(); renderStrip(); renderStack();
  if (shownSound !== ST.sound) {
    shownSound = ST.sound;
    const first = RIG.board.findIndex(b => val(b.onId) >= 0.5), row = $('#pedals');
    row.scrollLeft = first > 0 ? Math.max(0, row.children[first].offsetLeft - row.offsetLeft - 24) : 0;
  }
}

async function start() {
  [RIG, LAYOUT] = await Promise.all([api('/api/rig'), api('art/layout.json')]);
  ST = RIG.state;
  $('#stage').style.backgroundImage = 'url(art/wall-blues.jpg)';
  $('#power').onclick = () => act('/api/bypass');
  $('#prevSound').onclick = () => act('/api/prev');
  $('#nextSound').onclick = () => act('/api/next');
  $('#save').onclick = () => { const n = prompt('Name this sound'); if (n) act('/api/save?name=' + encodeURIComponent(n)); };
  document.querySelectorAll('[data-step]').forEach(b => b.onclick = () => {
    const [what, n] = b.dataset.step.split(':'); const p = param(what === 'amp' ? RIG.ampId : RIG.cabId);
    const span = p.max - p.min + 1, v = p.min + ((Math.round(val(p.id)) - p.min + Number(n) + span) % span);
    sel = { kind: what }; ST.v[p.id] = v; ST.edited = true; sendSet(p.id, v); render(true);
  });
  addEventListener('resize', () => render(true));
  new ResizeObserver(() => { if (RIG && ST) renderStack(); }).observe($('#stack'));
  render(true);
  setInterval(async () => { if (dragging || pending.size) return; try { ST = await api('/api/state'); render(); } catch (e) { $('#status').textContent = 'THE PEDAL IS NOT ANSWERING'; } }, 800);
  document.body.dataset.ready = '1';
}
start();
