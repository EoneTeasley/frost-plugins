// Reads every .mid traptool wrote with the independent reader in midi.mjs and compares note counts to the source table.
import fs from 'node:fs'; import path from 'node:path'; import { readMidi } from './midi.mjs';
import { LANES } from './kit.mjs';
const h = fs.readFileSync(new URL('../src/trap_library.h', import.meta.url), 'utf8');
const lanes = h.match(/kTrapLaneNames\[kTrapNumLanes\] = \{([^}]*)\}/)[1].split(',').map(s => s.trim().replace(/"/g, ''));
const ok1 = JSON.stringify(lanes) === JSON.stringify(LANES.map(l => l.name));
console.log(ok1 ? 'ok   lane order matches tools/kit.mjs' : 'FAIL lane order differs');
let files = 0, notes = 0, bad = 0;
for (const d of fs.readdirSync('library')) for (const f of fs.readdirSync(path.join('library', d))) {
  const m = readMidi(path.join('library', d, f)); files++; notes += m.notes.length;
  // names round the tempo; a record's is exact (Right Thurr 92.105), so allow half a BPM
  const bpm = +f.match(/^(\d+) BPM/)[1]; if (Math.abs(m.bpm - bpm) > 0.5 || m.notes.length === 0) { bad++; console.log('FAIL', f, m.bpm); }
}
const total = [...h.matchAll(/^\s+\{"[^"]*", "[^"]*", [\d.]+, \d+, \d+, (\d+)(?:, [^}]*)?\},$/gm)].reduce((a, x) => a + +x[1], 0);
console.log(`${files} files, ${notes} notes read back; table holds ${total} hits; tempo/empty problems: ${bad}`);
console.log(notes === total && bad === 0 && ok1 ? 'ok   every hit in the table is in the files' : 'FAIL counts differ');
