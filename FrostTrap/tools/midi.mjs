// Minimal Standard MIDI File reader: every note-on with its time in quarter notes (beats).
import fs from 'node:fs';
export function readMidi(path) {
  const b = fs.readFileSync(path);
  let p = 0;
  const u32 = () => { const v = b.readUInt32BE(p); p += 4; return v; };
  const u16 = () => { const v = b.readUInt16BE(p); p += 2; return v; };
  if (b.toString('latin1', 0, 4) !== 'MThd') throw new Error('not a MIDI file: ' + path);
  p = 4; const hl = u32(); const fmt = u16(), ntr = u16(), div = u16(); p = 8 + hl;
  if (div & 0x8000) throw new Error('SMPTE time not supported: ' + path);
  const notes = []; let tempo = 500000, timeSig = [4, 4];
  for (let t = 0; t < ntr; t++) {
    if (b.toString('latin1', p, p + 4) !== 'MTrk') throw new Error('bad track in ' + path);
    p += 4; const len = u32(); const end = p + len; let tick = 0, run = 0;
    const vlq = () => { let v = 0, c; do { c = b[p++]; v = (v << 7) | (c & 0x7f); } while (c & 0x80); return v; };
    const open = new Map();
    while (p < end) {
      tick += vlq();
      let st = b[p];
      if (st & 0x80) p++; else st = run;
      if (st === 0xff) { const ty = b[p++]; const l = vlq();
        if (ty === 0x51) tempo = (b[p] << 16) | (b[p + 1] << 8) | b[p + 2];
        if (ty === 0x58) timeSig = [b[p], 1 << b[p + 1]];
        p += l; continue; }
      if (st === 0xf0 || st === 0xf7) { p += vlq(); continue; }
      run = st; const hi = st & 0xf0, ch = st & 15;
      const d1 = b[p++]; const d2 = (hi === 0xc0 || hi === 0xd0) ? 0 : b[p++];
      if (hi === 0x90 && d2 > 0) { const n = { beat: tick / div, note: d1, vel: d2, ch, len: 0 }; notes.push(n); open.set(ch * 128 + d1, n); }
      else if (hi === 0x80 || (hi === 0x90 && d2 === 0)) { const n = open.get(ch * 128 + d1); if (n) { n.len = tick / div - n.beat; open.delete(ch * 128 + d1); } }
    }
    p = end;
  }
  notes.sort((a, c) => a.beat - c.beat || a.note - c.note);
  return { notes, bpm: 60e6 / tempo, timeSig, fmt };
}
