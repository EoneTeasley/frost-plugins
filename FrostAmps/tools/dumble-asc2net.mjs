// Usage: node dumble-asc2net.mjs <file.asc> [--tsv]   (FrostAmps, Dumble session: makes schematics/dumble-sss-002/SSS-No-002.{net,tsv})
// Turn an LTspice .asc into a net list: union wires, flags and known symbol pins; unknown symbols (triode/tetrode) list nearby points.
import fs from 'fs';
const [ascPath, mode] = process.argv.slice(2); const tsv = mode === '--tsv';
const txt = fs.readFileSync(ascPath, 'latin1').split(/\r?\n/);
const PINS = {
  res: [[16,16],[16,96]], cap: [[16,0],[16,64]], ind: [[16,16],[16,96]], voltage: [[0,16],[0,96]], bv: [[0,16],[0,96]],
  potentiometer_standard: [[16,16],[16,96],[64,64]], spdt: [[-48,0],[32,16],[32,-16]], spst: [[-48,0],[32,0]],
  dpdt: [[-80,48],[-64,-32],[-96,-32],[0,48],[16,-32],[-16,-32]],
  Switch7Pos1Pole: [[0,-80],[-64,-48],[-80,-16],[-80,16],[-64,48],[-48,64],[-16,80],[16,80]],
  transPPc: [[16,0],[16,160],[16,320],[144,0],[144,320]], transformer211: [[16,0],[16,160],[144,0],[144,160]],
  triode: [[0,-48],[-48,0],[-32,48]],
};
const PN = { triode: ['P','G','K'], potentiometer_standard: ['A','B','W'], spdt: ['c','2','3'], transPPc: ['p1','ct','p2','s8','sC'], transformer211:['A','B','C','D'], dpdt:['1a','2a','3a','1b','2b','3b'], Switch7Pos1Pole:['com','1','2','3','4','5','6','7'] };
function xf(rot, [x, y]) {
  switch (rot) { case 'R0': return [x,y]; case 'R90': return [-y,x]; case 'R180': return [-x,-y]; case 'R270': return [y,-x];
    case 'M0': return [-x,y]; case 'M90': return [-y,-x]; case 'M180': return [x,-y]; case 'M270': return [y,x]; }
}
const wires = [], flags = [], syms = [];
let cur = null;
for (const l of txt) {
  const t = l.split(' ');
  if (t[0] === 'WIRE') wires.push(t.slice(1, 5).map(Number));
  else if (t[0] === 'FLAG') flags.push({ x: +t[1], y: +t[2], name: t.slice(3).join(' ') });
  else if (t[0] === 'SYMBOL') { cur = { type: t[1].replace(/.*\\/, ''), x: +t[2], y: +t[3], rot: t[4], attr: {} }; syms.push(cur); }
  else if (t[0] === 'SYMATTR' && cur) cur.attr[t[1]] = t.slice(2).join(' ');
}
const key = (x, y) => x + ',' + y;
const parent = new Map();
const find = k => { while (parent.get(k) !== k) { parent.set(k, parent.get(parent.get(k))); k = parent.get(k); } return k; };
const add = k => { if (!parent.has(k)) parent.set(k, k); };
const uni = (a, b) => { add(a); add(b); parent.set(find(a), find(b)); };
const pts = [];
for (const [x1, y1, x2, y2] of wires) { uni(key(x1, y1), key(x2, y2)); pts.push([x1, y1], [x2, y2]); }
const pinPts = [];
for (const s of syms) { const p = PINS[s.type]; s.pins = []; if (!p) continue;
  for (const q of p) { const [dx, dy] = xf(s.rot, q); const P = [s.x + dx, s.y + dy]; add(key(...P)); s.pins.push(P); pinPts.push(P); } }
for (const f of flags) { add(key(f.x, f.y)); pts.push([f.x, f.y]); }
// a point lying on a wire's interior joins that wire
const allPts = [...pts, ...pinPts];
for (const [x1, y1, x2, y2] of wires) for (const [x, y] of allPts) {
  const on = (x1 === x2 && x === x1 && y >= Math.min(y1, y2) && y <= Math.max(y1, y2)) || (y1 === y2 && y === y1 && x >= Math.min(x1, x2) && x <= Math.max(x1, x2));
  if (on) uni(key(x, y), key(x1, y1));
}
const netName = new Map(); let n = 0;
for (const f of flags) { const r = find(key(f.x, f.y)); const nm = f.name === '0' ? 'GND' : f.name; if (!netName.has(r) || netName.get(r).startsWith('n')) netName.set(r, nm); }
const name = k => { const r = find(k); if (!netName.has(r)) netName.set(r, 'n' + (++n)); return netName.get(r); };
for (const s of syms) {
  const nm = s.attr.InstName, v = (s.attr.Value || '') + (s.attr.SpiceLine ? ' {' + s.attr.SpiceLine + '}' : '');
  if (s.pins.length && tsv) console.log([nm, s.type, s.attr.Value || '', s.attr.SpiceLine || '', s.pins.map((p, i) => (PN[s.type] ? PN[s.type][i] : String(i + 1)) + '=' + name(key(...p))).join(' ')].join('\t'));
  else if (s.pins.length) console.log(nm.padEnd(6), s.type.padEnd(22), v.padEnd(40), s.pins.map((p, i) => (PN[s.type] ? PN[s.type][i] + ':' : '') + name(key(...p))).join('  '));
  else if (!tsv) { // unknown symbol: every wire end/flag within a box around it
    const near = [...new Set(allPts.filter(([x, y]) => Math.abs(x - s.x) <= 96 && Math.abs(y - s.y) <= 112 && parent.has(key(x, y))).map(([x, y]) => `${x - s.x},${y - s.y}=${name(key(x, y))}`))];
    console.log(nm.padEnd(6), s.type.padEnd(22), (v + ' ' + s.rot).padEnd(40), near.join('  '));
  }
}
