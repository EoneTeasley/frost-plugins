// Shrink a GLB's textures for the plugin window: every image resized to at most MAX px (macOS sips), colour and
// normal maps as JPEG, the rest (metal/rough) as PNG. Geometry is untouched.
// Run: node tools/shrink_glb.mjs meshy/studio-mic.glb web/models/studio-mic.glb [1024]
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFileSync } from 'node:child_process';

const [src, dst, maxArg] = process.argv.slice(2);
const MAX = Number(maxArg || 1024);
const glb = fs.readFileSync(src);
if (glb.toString('latin1', 0, 4) !== 'glTF') throw new Error('not a GLB');
const jl = glb.readUInt32LE(12);
const json = JSON.parse(glb.subarray(20, 20 + jl).toString('utf8'));
const binStart = 20 + jl + 8, binLen = glb.readUInt32LE(20 + jl);
const bin = glb.subarray(binStart, binStart + binLen);

const asJpeg = new Set();
for (const m of json.materials || []) {
  if (m.pbrMetallicRoughness?.baseColorTexture) asJpeg.add(json.textures[m.pbrMetallicRoughness.baseColorTexture.index].source);
  if (m.normalTexture) asJpeg.add(json.textures[m.normalTexture.index].source);
}
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'shrinkglb-'));
const chunks = []; let off = 0;
const pad4 = (n) => (n + 3) & ~3;
json.bufferViews.forEach((bv, i) => {
  let data = bin.subarray(bv.byteOffset || 0, (bv.byteOffset || 0) + bv.byteLength);
  const img = (json.images || []).findIndex((im) => im.bufferView === i);
  if (img >= 0) {
    const jpeg = asJpeg.has(img), inF = path.join(tmp, `in${i}`), outF = path.join(tmp, `out${i}.${jpeg ? 'jpg' : 'png'}`);
    fs.writeFileSync(inF, data);
    execFileSync('/usr/bin/sips', ['-Z', String(MAX), '-s', 'format', jpeg ? 'jpeg' : 'png', ...(jpeg ? ['-s', 'formatOptions', '85'] : []), inF, '--out', outF], { stdio: 'ignore' });
    data = fs.readFileSync(outF);
    json.images[img].mimeType = jpeg ? 'image/jpeg' : 'image/png';
  }
  bv.byteOffset = off; bv.byteLength = data.length;
  chunks.push(data, Buffer.alloc(pad4(data.length) - data.length));
  off = pad4(off + data.length);
});
const newBin = Buffer.concat(chunks);
json.buffers = [{ byteLength: newBin.length }];
let js = Buffer.from(JSON.stringify(json), 'utf8'); js = Buffer.concat([js, Buffer.alloc(pad4(js.length) - js.length, 0x20)]);
const head = Buffer.alloc(12); head.write('glTF', 0, 'latin1'); head.writeUInt32LE(2, 4); head.writeUInt32LE(12 + 8 + js.length + 8 + newBin.length, 8);
const jh = Buffer.alloc(8); jh.writeUInt32LE(js.length, 0); jh.write('JSON', 4, 'latin1');
const bh = Buffer.alloc(8); bh.writeUInt32LE(newBin.length, 0); bh.write('BIN\0', 4, 'latin1');
fs.mkdirSync(path.dirname(dst), { recursive: true });
fs.writeFileSync(dst, Buffer.concat([head, jh, js, bh, newBin]));
fs.rmSync(tmp, { recursive: true });
console.log(`${src} ${(glb.length / 1e6).toFixed(1)} MB -> ${dst} ${((12 + 16 + js.length + newBin.length) / 1e6).toFixed(1)} MB`);
