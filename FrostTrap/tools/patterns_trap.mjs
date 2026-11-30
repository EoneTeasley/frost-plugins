// Frost Trap's own rhythm data: the Frost Chip hat parts (below) and the loader for the rhythms taken from records.
// 96 ticks a beat, 384 a bar. Grids are strings: 'X' accent, 'x' normal, 'o' soft, '.' ghost, '-' rest.
// The 808 lane is pitched: [tick, semitones from the song's key (0 = root), length in ticks].
import { LANE, HAT_STRIP_TOP } from './kit.mjs';
const B = 384, Q = 96, S = 24;
const VEL = { X: 120, x: 100, o: 76, '.': 44 };

class Pat {
  constructor(name, style, bpm, bars) { Object.assign(this, { name, style, bpm, bars, ev: [] }); }
  hit(lane, tick, vel, pitch = 0, len = 0) {
    if (tick < 0 || tick >= this.bars * B) return this;
    const l = LANE[lane];
    const at = this.ev.findIndex(e => e.lane === l && e.tick === tick && l !== LANE.b808);
    if (at >= 0) { if (this.ev[at].vel < vel) this.ev[at] = { lane: l, tick, vel, pitch, len }; return this; }
    this.ev.push({ lane: l, tick, vel: Math.max(1, Math.min(127, Math.round(vel))), pitch, len }); return this;
  }
  grid(lane, str, step = S, from = 0) {            // the string repeats to fill the pattern
    const s = str.replace(/\s+/g, '');
    for (let i = 0, t = from; t < this.bars * B; i++, t += step) { const c = s[i % s.length]; if (VEL[c]) this.hit(lane, t, VEL[c]); }
    return this;
  }
  clear(lane, a, b) { const l = LANE[lane]; this.ev = this.ev.filter(e => !(e.lane === l && e.tick >= a && e.tick < b)); return this; }
  // a hat roll: `count` hits `step` apart, swelling (up) or fading, sliding in pitch on the tuned strip when slide
  roll(start, step, count, up = true, slide = true, v0 = 52, v1 = 112) {
    this.clear('hat', start, start + step * count);
    const st = Math.max(1, Math.min(4, Math.round(21 / Math.max(1, count - 1))));
    for (let i = 0; i < count; i++) {
      const f = i / Math.max(1, count - 1), vel = up ? v0 + (v1 - v0) * f : v1 - (v1 - v0) * f;
      const pitch = slide ? -((up ? count - 1 - i : i) * st) : 0;   // semitones below the normal hat
      this.hit('hat', start + i * step, vel, pitch);
    }
    return this;
  }
  bass(notes) { for (const [t, semi, len] of notes) this.ev.push({ lane: LANE.b808, tick: t, vel: 110, pitch: semi, len }); return this; }
  done() { this.ev.sort((a, b) => a.tick - b.tick || a.lane - b.lane); return this; }
}
const P = (...a) => new Pat(...a);
const bars2 = (a, b) => a + b;                       // readability: two bars of grid

// The trap-family rhythms are no longer written here. The 24 typed on 2026-11-20 were guesses at each style and
// the owner heard them as off ("many of the trap drum beats are off", 2026-11-22); they are kept, unused, in
// attic/patterns_trap.invented-2026-11-20.mjs. Every one now comes from a record: tools/patterns_songs.json,
// written by tools/from_song.py from the song's own drum stem (sources and gate numbers inside).
import fs from 'node:fs';
export function songPatterns() {
  const j = JSON.parse(fs.readFileSync(new URL('./patterns_songs.json', import.meta.url), 'utf8'));
  return j.patterns.map(p => ({
    name: p.name, style: p.style, bpm: p.bpm, bars: p.bars, source: p.source,
    root: p.root ?? 0, kit: p.kit ?? null, kitRoot: p.kitRoot ?? 0,   // the record's 808 note (MIDI), its cut kit's folder, the cut 808's own pitch
    ev: p.ev.map(e => {
      if (!(e.lane in LANE)) throw new Error(`${p.name}: no lane ${e.lane}`);
      return { lane: LANE[e.lane], tick: e.tick, vel: e.vel, pitch: e.pitch, len: e.len };
    }).sort((a, b) => a.tick - b.tick || a.lane - b.lane),
  }));
}

export function frostChipHats() {
  const out = [];
  const HB = B;
  class Part {
    constructor() { this.n = new Map(); }
    hit(pos, vel, key = 42) { if (pos >= 0 && pos < 4 * HB && (!this.n.has(pos) || this.n.get(pos)[1] < vel)) this.n.set(pos, [key, Math.max(1, Math.min(127, Math.round(vel)))]); }
    roll(start, step, count, up, v0 = 52, v1 = 112, slide = true) {
      const st = Math.max(1, Math.min(4, pyRound(21 / Math.max(1, count - 1))));
      for (let i = 0; i < count; i++) { const f = i / Math.max(1, count - 1); const vel = up ? v0 + (v1 - v0) * f : v1 - (v1 - v0) * f;
        this.hit(start + i * step, vel, slide ? (HAT_STRIP_TOP - (up ? count - 1 - i : i) * st) : 42); }
    }
    clear(a, b) { for (const p of [...this.n.keys()]) if (p >= a && p < b) this.n.delete(p); }
  }
  const pyRound = x => { const r = Math.round(x); return (Math.abs(x % 1) === 0.5 && r % 2) ? r - 1 : r; };   // python's round()
  const CH = 42, OH = 46, Q4 = Q;
  const parts = {
    'Hats Eighths + Triplet Rolls': p => { for (let i = 0; i < 32; i++) p.hit(i * 48, i % 2 === 0 ? 104 : 70); p.hit(HB - 48, 104, OH);
      p.clear(HB + 3 * Q4, 2 * HB); p.roll(HB + 3 * Q4, 16, 6, false); p.clear(3 * HB + 2 * Q4, 4 * HB); p.roll(3 * HB + 2 * Q4, 16, 6, true); p.roll(3 * HB + 3 * Q4, 16, 6, false); },
    'Hats Triplet Flow': p => { for (let i = 0; i < 48; i++) p.hit(i * 32, [112, 66, 82][i % 3]);
      p.clear(HB + 3 * Q4, 2 * HB); p.roll(HB + 3 * Q4, 16, 6, true); p.clear(3 * HB + 2 * Q4, 4 * HB); p.roll(3 * HB + 2 * Q4, 8, 24, false); },
    'Hats Bounce': p => { const masks = ['1011010111010110', '101101011010', '1011010111010100', '10100101'];
      masks.forEach((m, b) => [...m].forEach((c, i) => { if (c === '1') p.hit(b * HB + i * 24, i % 4 === 0 ? 106 : 74); }));
      p.roll(HB + 3 * Q4, 12, 8, true); p.hit(2 * HB + 14 * 24, 104, OH); p.roll(3 * HB + 2 * Q4, 6, 8, true); p.roll(3 * HB + 3 * Q4, 12, 8, false); },
    'Hats Double Time': p => { for (let i = 0; i < 128; i++) p.hit(i * 12, 62 + 46 * Math.sin(Math.PI * ((i % 8) / 8)));
      p.clear(HB + 2 * Q4, HB + 2 * Q4 + 48); p.clear(2 * HB + 2 * Q4, 2 * HB + 2 * Q4 + 48); p.clear(3 * HB + 2 * Q4, 4 * HB); p.roll(3 * HB + 2 * Q4, 12, 16, true); },
    'Hats Stutter + Gaps': p => { for (let b = 0; b < 4; b++) { const o = b * HB; p.hit(o, 108); p.hit(o + 72, 78);
      p.roll(o + 2 * Q4 - 24, 6, 4, true, 56, 100); p.hit(o + 2 * Q4, 108); p.hit(o + 3 * Q4 + 48, 104, b % 2 ? OH : CH); } p.roll(4 * HB - 24, 6, 4, false, 56, 100); },
    'Hats Long Slides': p => { for (let b = 0; b < 3; b++) { for (let i = 0; i < 8; i++) p.hit(b * HB + i * 24, i % 4 === 0 ? 104 : 68); p.roll(b * HB + 2 * Q4, 12, 16, b % 2 === 0); }
      p.roll(3 * HB, 8, 24, false); p.roll(3 * HB + 2 * Q4, 8, 24, true); },
    'Hats Half Time': p => { for (let i = 0; i < 16; i++) { p.hit(i * Q4, 108); p.hit(i * Q4 - 24, 54); }
      p.hit(HB + 2 * Q4 + 48, 104, OH); p.hit(3 * HB + 2 * Q4 + 48, 104, OH); p.clear(3 * HB + 3 * Q4, 4 * HB); p.roll(3 * HB + 3 * Q4, 8, 12, true); },
    'Hats Shuffle': p => { for (let i = 0; i < 32; i++) { p.hit(i * 48, i % 2 === 0 ? 108 : 88); p.hit(i * 48 + 32, 60); }
      p.clear(HB + 3 * Q4, 2 * HB); p.roll(HB + 3 * Q4, 16, 6, false); p.hit(2 * HB + 3 * Q4 + 48, 104, OH); p.clear(2 * HB + 3 * Q4 + 49, 3 * HB);
      p.clear(3 * HB + 3 * Q4, 4 * HB); p.roll(3 * HB + 3 * Q4, 16, 6, true); },
  };
  const toPat = (name, style, bars, notes) => {
    const pat = new Pat(name, style, 140, bars);
    for (const [pos, key, vel] of notes) {
      if (key === OH) pat.hit('ohat', pos, vel);
      else pat.hit('hat', pos, vel, key >= 60 && key <= HAT_STRIP_TOP ? key - HAT_STRIP_TOP : 0);
    }
    return pat.done();
  };
  for (const [name, f] of Object.entries(parts)) { const p = new Part(); f(p); out.push(toPat(name, 'HATS', 4, [...p.n].map(([pos, [k, v]]) => [pos, k, v]))); }
  // add_hat_rolls.py: one bar, steady sixteenths for three beats, the roll on beat four
  const bar = (step, count, up, lead = 0) => {
    const n = []; for (let i = 0; i < 12 + lead; i++) n.push([i * 24, CH, [104, 62, 84, 62][i % 4]]);
    const st = Math.max(1, Math.min(4, pyRound(21 / (count - 1)))), start = 288 + lead * 24;
    for (let i = 0; i < count; i++) { const f = i / (count - 1); n.push([start + i * step, HAT_STRIP_TOP - (up ? count - 1 - i : i) * st, up ? Math.round(52 + 60 * f) : Math.round(112 - 60 * f)]); }
    return n;
  };
  for (const [name, args] of [['Hat Roll 32nds Up', [12, 8, true]], ['Hat Roll 32nds Down', [12, 8, false]], ['Hat Roll Triplets Up', [16, 6, true]],
    ['Hat Roll Triplets Down', [16, 6, false]], ['Hat Roll 64ths Up', [6, 8, true, 2]], ['Hat Roll 64ths Down', [6, 8, false, 2]],
    ['Hat Roll 32nd Triplets Up', [8, 12, true]], ['Hat Roll 32nd Triplets Down', [8, 12, false]]]) out.push(toPat(name, 'HATS', 1, bar(...args)));
  return out;
}
