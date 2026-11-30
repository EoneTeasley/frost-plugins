import { readMidi } from './midi.mjs'; import fs from 'node:fs'; import path from 'node:path';
const dirs = process.argv.slice(2); const count = new Map(); let files = 0; const lens = new Map(); const grids = new Map();
for (const d of dirs) for (const f of fs.readdirSync(d).filter(f => /\.mid$/i.test(f))) {
  const m = readMidi(path.join(d, f)); files++;
  for (const n of m.notes) { count.set(n.note, (count.get(n.note) || 0) + 1); const fr = Math.round((n.beat % 1) * 96); grids.set(fr, (grids.get(fr)||0)+1); }
  const last = m.notes.length ? Math.ceil(m.notes.at(-1).beat / 4) : 0; lens.set(last, (lens.get(last) || 0) + 1);
}
console.log('files', files); console.log('notes', [...count].sort((a, b) => a[0] - b[0]).map(x => x.join(':')).join(' '));
console.log('bars', [...lens].sort((a,b)=>a[0]-b[0]).map(x => x.join(':')).join(' '));
console.log('pos-in-beat/96', [...grids].sort((a,b)=>a[0]-b[0]).map(x => x.join(':')).join(' '));
