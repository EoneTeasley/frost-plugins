// FROST PIANO: bake an ORGAN row as a Woodshed web kit (FrostMilano js/jam-room.js `kit`), and the same notes as WAVs for
// his FL sample library. Nothing is played aloud.
//   node tools/bake_organ_kit.mjs <piano id> <web kit folder> <FL samples folder> [--every 3] [--from 21] [--to 108]
// Why an organ is baked differently from Ghost Town (tools/render, every 3rd key, soft and hard, held 4 s, rung out):
//   - an organ holds a note for as long as the key is down, at one level. A file that runs out would cut a held chord, so
//     each file is held 3 s and carries a LOOP from 1.0 s to 3.0 s, its last 0.3 s crossfaded (straight lines: the two
//     sides are mostly in phase, and an equal-power fade summed them 3 dB over full scale in the first bake) into the 0.3 s
//     before the loop's start, so the jump back is seamless; the sampler loops it while the key is down;
//   - a Hammond has no velocity: ONE file per key (`<key>.m4a`), and the kit says `one` and `flat`;
//   - the file runs PAST the loop's end by 0.25 s, carrying on with what follows the loop's start: an AAC file's last few
//     milliseconds come back mangled (measured in Chromium, 2026-11-24: a loop ending at the file's end jumped 24-171x the
//     note's biggest ordinary sample-to-sample change), so the jump back must sit mid-stream, where the codec is whole;
//   - the loop is a whole number of AAC frames long (94 x 1024 samples, 2.0053 s): the codec then meets the same sound at the
//     same place in its frame grid on both sides of the jump and makes the same error on both, where a 2.0 s loop still
//     stepped 6-13x on the low keys (A0, C1, C3), whose own sample-to-sample change is tiny beside the codec's error; and
//     its last 4096 samples are an exact copy of the 4096 before its start (the crossfade ends there), so the codec is fed
//     the same samples on both sides of the jump;
//   - each file is trimmed so its first sample over 0.004 sits at sample 24: jam-room.js `leadIn()` starts a note there,
//     and the loop is read from that same point, so an AAC decoder's priming silence moves the loop with the note.
// The room and squeeze are off (the Woodshed's piano bus has its own); the organ's own case and drive are in.
import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync, existsSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const opt = (name, def) => { const i = args.indexOf(name); return i >= 0 ? Number(args[i + 1]) : def; };
const [id, webDir, flDir] = args;
if (!id || !webDir || !flDir) { console.error('bake_organ_kit.mjs <piano id> <web kit folder> <FL samples folder> [--every 3]'); process.exit(2); }
const every = opt('--every', 3), from = opt('--from', 21), to = opt('--to', 108);
const SR = 48000, HOLD = 3.0, SAME = 4096, LOOP = [1.0, 1.0 + (94 * 1024) / 48000], XFADE = 0.3, PAST = 0.25, LEAD = 24, THRESH = 0.004, PEAK = Math.pow(10, -1 / 20);
const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const noteName = (k) => NAMES[k % 12] + (Math.floor(k / 12) - 1);
const scratch = join(process.env.TMPDIR || '/tmp', `organ-bake-${process.pid}`);
mkdirSync(scratch, { recursive: true }); mkdirSync(webDir, { recursive: true }); mkdirSync(flDir, { recursive: true });

// tools/render writes 32-bit float stereo
function readFloatWav(path) {
  const b = readFileSync(path); let at = 12, data = null;
  while (at < b.length - 8) { const tag = b.toString('ascii', at, at + 4), len = b.readUInt32LE(at + 4); if (tag === 'data') { data = b.subarray(at + 8, at + 8 + len); break; } at += 8 + len + (len & 1); }
  const n = data.length / 8, L = new Float32Array(n), R = new Float32Array(n);
  for (let i = 0; i < n; i++) { L[i] = data.readFloatLE(i * 8); R[i] = data.readFloatLE(i * 8 + 4); }
  return { L, R };
}
// afconvert's decode of a file: 32-bit float, one channel
function readFloatMono(path) {
  const b = readFileSync(path); let at = 12;
  while (at < b.length - 8) { const tag = b.toString('ascii', at, at + 4), len = b.readUInt32LE(at + 4); if (tag === 'data') { const n = len / 4, x = new Float32Array(n); for (let i = 0; i < n; i++) x[i] = b.readFloatLE(at + 8 + i * 4); return x; } at += 8 + len + (len & 1); }
  throw new Error('no data in ' + path);
}
// 24-bit PCM, mono or stereo, with a `smpl` chunk naming the loop when given (FL's sampler can use it)
function writeWav24(path, chans, loop, rootKey) {
  const n = chans[0].length, ch = chans.length, dataLen = n * ch * 3;
  const smpl = loop ? 36 + 24 : 0;
  const b = Buffer.alloc(44 + dataLen + (smpl ? 8 + smpl : 0)); let o = 0;
  const s = (t) => { b.write(t, o, 'ascii'); o += 4; }, u32 = (v) => { b.writeUInt32LE(v >>> 0, o); o += 4; }, u16 = (v) => { b.writeUInt16LE(v, o); o += 2; };
  s('RIFF'); u32(b.length - 8); s('WAVE'); s('fmt '); u32(16); u16(1); u16(ch); u32(SR); u32(SR * ch * 3); u16(ch * 3); u16(24);
  s('data'); u32(dataLen);
  for (let i = 0; i < n; i++) for (let c = 0; c < ch; c++) { const v = Math.max(-8388608, Math.min(8388607, Math.round(chans[c][i] * 8388607))); b.writeIntLE(v, o, 3); o += 3; }
  if (smpl) { s('smpl'); u32(smpl); u32(0); u32(0); u32(Math.round(1e9 / SR)); u32(rootKey); u32(0); u32(0); u32(0); u32(1); u32(0);
              u32(0); u32(0); u32(loop[0]); u32(loop[1] - 1); u32(0); u32(0); }
  writeFileSync(path, b);
}

const render = join(here, 'render');
const keys = []; for (let k = from; k <= to; k += every) keys.push(k);
// 1. render every key, held, room off
const raw = keys.map((k) => {
  const csv = join(scratch, `${k}.csv`), wav = join(scratch, `${k}.wav`);
  writeFileSync(csv, `0,${HOLD + 0.2},${k},100\n`);
  execFileSync(render, [csv, wav, '--piano', id, '--knob', 'room=0', '--tail', '0'], { stdio: 'pipe' });
  const { L, R } = readFloatWav(wav);
  let side = 0, all = 0; for (let i = 0; i < L.length; i++) { side += (L[i] - R[i]) ** 2; all += (L[i] + R[i]) ** 2; }
  return { k, L, R, mono: side < 1e-9 * all };
});
const mono = raw.every((r) => r.mono);
// 2. ONE gain for the whole set: the loudest file peaks at -1 dBFS
let top = 0; for (const r of raw) for (let i = 0; i < r.L.length; i++) top = Math.max(top, Math.abs(r.L[i]), Math.abs(r.R[i]));
const gain = PEAK / top;
// 3. each file: onset at sample 24, cut at the loop's end, the loop's end crossfaded into its start
const S = Math.round(LOOP[0] * SR), E = Math.round(LOOP[1] * SR), X = Math.round(XFADE * SR), Ln = E - S, P = Math.round(PAST * SR);
const notes = [];
for (const [n, r] of raw.entries()) {
  const src = mono ? [r.L] : [r.L, r.R];
  let onset = 0; while (onset < r.L.length && Math.abs(r.L[onset] * gain) <= THRESH) onset++;
  const shift = onset - LEAD;
  const out = src.map((c) => { const y = new Float32Array(E + P); for (let i = 0; i < E; i++) { const j = i + shift; y[i] = j >= 0 && j < c.length ? c[j] * gain : 0; } return y; });
  for (const y of out) {
    const orig = Float32Array.from(y);
    // the crossfade ends SAME samples before the loop's end; from there to the end the file is an exact copy of what
    // comes before the loop's start, so the codec meets identical sound on both sides of the jump
    for (let i = E - SAME - X; i < E - SAME; i++) { const a = (i - (E - SAME - X) + 1) / X; y[i] = orig[i] * (1 - a) + orig[i - Ln] * a; }
    for (let i = E - SAME; i < E; i++) y[i] = orig[i - Ln];
    for (let i = E; i < E + P; i++) y[i] = y[i - Ln];   // past the loop's end: the loop's start again
  }
  // the control: the same seam with no crossfade (the raw note cut at the loop's end)
  const rawY = new Float32Array(E); for (let i = 0; i < E; i++) { const j = i + shift; rawY[i] = j >= 0 && j < src[0].length ? src[0][j] * gain : 0; }
  // the seam: the last sample against the one the loop returns to, as a share of the file's peak
  let peak = 0; for (const y of out) for (const v of y) peak = Math.max(peak, Math.abs(v));
  // after the loop's last sample comes the loop's first: seamless when the last two samples are the two before the start
  const seamOf = (y) => Math.abs(y[E - 1] - y[S - 1]) + Math.abs(y[E - 2] - y[S - 2]);
  const seam = Math.max(...out.map(seamOf)), rawSeam = seamOf(rawY);
  let held = 0; for (let i = S; i < E; i++) held += out[0][i] ** 2;
  const name = `${String(n + 1).padStart(2, '0')} ${noteName(r.k)}`;
  writeWav24(join(flDir, `${name}.wav`), out, [S, E], r.k);
  const tmp = join(scratch, `${r.k}-plain.wav`);
  writeWav24(tmp, out, null, r.k);
  // the encoder's own choices decide how clean the jump comes back (2026-11-24, the 86 8862 drawbars: A3 at 64 kb/s
  // jumped 3.6x the note's biggest ordinary sample-to-sample change in Chromium, at 96 kb/s 0.6x, at 128 kb/s 2.4x),
  // so each file is DECODED here, the loop played across its jump, and the cleanest of a few rates is kept
  const m4a = join(webDir, `${r.k}.m4a`), tryFile = join(scratch, `${r.k}-try.m4a`), dec = join(scratch, `${r.k}-dec.wav`);
  let pick = null;
  for (const rate of mono ? ['96000', '80000', '112000', '64000', '128000'] : ['128000', '96000', '160000']) {
    if (existsSync(tryFile)) rmSync(tryFile);
    execFileSync('afconvert', ['-f', 'm4af', '-d', 'aac', '-b', rate, tmp, tryFile], { stdio: 'pipe' });
    execFileSync('afconvert', ['-f', 'WAVE', '-d', 'LEF32@48000', '-c', '1', tryFile, dec], { stdio: 'pipe' });
    const x = readFloatMono(dec);
    let on = 0; while (on < 8192 && Math.abs(x[on]) <= THRESH) on++;
    const o = Math.max(0, on - LEAD), d2 = (a, i) => Math.abs(a[i] - 2 * a[i - 1] + a[i - 2]);
    const across = Float32Array.from([...x.subarray(o + E - 400, o + E), ...x.subarray(o + S, o + S + 400)]);
    let jump = 0; for (let i = 400 - 96; i < 400 + 96; i++) jump = Math.max(jump, d2(across, i));
    let body = 0; for (let i = o + Math.round(1.2 * SR); i < o + Math.round(2.9 * SR); i++) body = Math.max(body, d2(x, i));
    const ratio = jump / body;
    if (!pick || ratio < pick.ratio) { pick = { rate, ratio }; if (existsSync(m4a)) rmSync(m4a); execFileSync('cp', [tryFile, m4a]); }
    if (ratio <= 1.2) break;
  }
  notes.push({ key: r.k, note: noteName(r.k), file: `${r.k}.m4a`, seconds: +((E + P) / SR).toFixed(3), peakDb: +(20 * Math.log10(peak)).toFixed(1),
               heldRmsDb: +(10 * Math.log10(held / Ln)).toFixed(1), seamOfPeak: +(seam / peak).toFixed(4), uncutSeamOfPeak: +(rawSeam / peak).toFixed(4),
               kbps: +pick.rate / 1000, decodedJump: +pick.ratio.toFixed(2) });
}
const kit = {
  piano: id,
  madeBy: 'FrostPiano/tools/bake_organ_kit.mjs: tools/render, one key a file held 3.25 s with a 94-frame loop, room off, one gain for the set',
  every, one: true, flat: true,
  loop: LOOP, loopXfade: XFADE, pastLoop: PAST, leadIn: LEAD,
  play: 'nearest key, repitched at most 1 semitone; ONE file a key at one level whatever the velocity (a Hammond has none); loop from loop[0] to loop[1] seconds after the note\'s leadIn while the key is held; cut it about 0.15 s after the key comes up (an organ stops when the key lets go)',
  licence: 'Frost Piano\'s own tonewheel model, no recordings: free to ship',
  gain: +gain.toFixed(4), mono, notes,
};
writeFileSync(join(webDir, 'kit.json'), JSON.stringify(kit, null, 1) + '\n');
rmSync(scratch, { recursive: true, force: true });
const worst = notes.reduce((a, b) => (b.seamOfPeak > a.seamOfPeak ? b : a)), rawBest = Math.min(...notes.map((n) => n.uncutSeamOfPeak));
const jw = notes.reduce((a, b) => (b.decodedJump > a.decodedJump ? b : a));
console.log(`decoded, the loop played across its jump: worst ${jw.decodedJump}x the note's biggest ordinary sample-to-sample change (${jw.note}, ${jw.kbps} kb/s); rates kept: ${[...new Set(notes.map((n) => n.kbps))].join(", ")} kb/s`);
console.log(`${notes.length} keys, ${mono ? "mono" : "stereo"}, gain ${gain.toFixed(3)}; held level ${Math.min(...notes.map((n) => n.heldRmsDb))} to ${Math.max(...notes.map((n) => n.heldRmsDb))} dBFS; worst loop seam ${worst.seamOfPeak} of peak (${worst.note}); control, no crossfade: smallest seam ${rawBest}; loudest file ${Math.max(...notes.map((n) => n.peakDb))} dBFS`);
