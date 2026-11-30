// Copies FL Studio's own drum packs into ~/Music/Frost Trap/FL Drums as plain WAV files, because most of them are stored
// in formats macOS cannot open (Ogg Vorbis inside a .wav, WavPack .wv). Frost Trap's SOUND box lists that folder.
//   node tools/convert_fl_drums.mjs [FL app path]
// Plain PCM wav / flac / aiff are copied as they are; the rest go through an arm64 ffmpeg (found in the uv cache).
import fs from 'fs'; import path from 'path'; import os from 'os'; import { execFileSync, spawn } from 'child_process';
const apps = fs.readdirSync('/Applications').filter(a => /^FL Studio .*\.app$/.test(a)).sort((a, b) => a.localeCompare(b, undefined, { numeric: true }));
const app = process.argv[2] || path.join('/Applications', apps.at(-1));
const packs = path.join(app, 'Contents/Resources/FL/Data/Patches/Packs');
const out = path.join(os.homedir(), 'Music/Frost Trap/FL Drums');
const ffmpeg = execFileSync('/bin/bash', ['-c', 'ls -t ~/.cache/uv/archive-v0/*/lib/python*/site-packages/imageio_ffmpeg/binaries/ffmpeg-macos-aarch64-* ~/.cache/uv/archive-v0/*/imageio_ffmpeg/binaries/ffmpeg-macos-aarch64-* 2>/dev/null | head -1']).toString().trim();
if (!ffmpeg) { console.error('no arm64 ffmpeg found in the uv cache'); process.exit(1); }
const jobs = [];
for (const pack of ['Drums', 'Drums (ModeAudio)']) {
  const root = path.join(packs, pack); if (!fs.existsSync(root)) continue;
  for (const folder of fs.readdirSync(root)) {
    const dir = path.join(root, folder); if (!fs.statSync(dir).isDirectory() || folder === 'Kits') continue;
    for (const f of fs.readdirSync(dir)) {
      if (!/\.(wav|wv|flac|aiff?)$/i.test(f)) continue;
      jobs.push({ src: path.join(dir, f), dst: path.join(out, pack, folder, f.replace(/\.[^.]+$/, '.wav')) });
    }
  }
}
// what is inside a .wav: 1 = plain PCM, 3 = float, 0x674f.. = Ogg Vorbis
function wavFormat(file) { const b = fs.readFileSync(file); if (b.toString('latin1', 0, 4) !== 'RIFF') return -1;
  for (let i = 12; i < b.length - 8;) { const id = b.toString('latin1', i, i + 4), n = b.readUInt32LE(i + 4); if (id === 'fmt ') return b.readUInt16LE(i + 8); i += 8 + n + (n & 1); } return -1; }
function oggOf(file) { const b = fs.readFileSync(file);
  for (let i = 12; i < b.length - 8;) { const id = b.toString('latin1', i, i + 4), n = b.readUInt32LE(i + 4); if (id === 'data') return b.subarray(i + 8, i + 8 + n); i += 8 + n + (n & 1); } return null; }
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'frost-trap-ogg-'));
let done = 0, copied = 0, decoded = 0, failed = [];
function run(j) {
  return new Promise(res => {
    fs.mkdirSync(path.dirname(j.dst), { recursive: true });
    if (fs.existsSync(j.dst) && fs.statSync(j.dst).size > 44) { done++; return res(); }
    const ext = path.extname(j.src).toLowerCase(); let input = j.src;
    if (ext !== '.wv') {
      const fmt = ext === '.wav' ? wavFormat(j.src) : 1;
      if (fmt === 1 || fmt === 3 || fmt === 0xfffe) { fs.copyFileSync(j.src, j.dst); copied++; done++; return res(); }
      if (ext === '.wav') { const ogg = oggOf(j.src); if (!ogg || ogg.toString('latin1', 0, 4) !== 'OggS') { failed.push(j.src); done++; return res(); }
        input = path.join(tmp, done + '.ogg'); fs.writeFileSync(input, ogg); }
    }
    const p = spawn('nice', ['-n', '15', ffmpeg, '-v', 'quiet', '-y', '-threads', '1', '-i', input, '-c:a', 'pcm_s24le', j.dst]);
    p.on('close', code => { if (code === 0 && fs.existsSync(j.dst)) decoded++; else failed.push(j.src); done++; if (input !== j.src) fs.rmSync(input, { force: true }); res(); });
  });
}
const queue = [...jobs]; const workers = Array.from({ length: 4 }, async () => { while (queue.length) await run(queue.shift()); });
await Promise.all(workers);
fs.rmSync(tmp, { recursive: true, force: true });
console.log(`${jobs.length} drum sounds from ${app}: ${copied} copied, ${decoded} decoded, ${failed.length} failed -> ${out}`);
if (failed.length) console.log('failed:\n' + failed.slice(0, 20).join('\n'));
