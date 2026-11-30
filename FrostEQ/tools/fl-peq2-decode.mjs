// Reads an FL Studio Fruity Parametric EQ 2 preset (.fst) and prints its seven bands, so a Frost EQ starting point
// can be copied from it (his ask 2026-11-23: "give frost room and frost eq the radio and ... old telephone" presets).
//
//   node tools/fl-peq2-decode.mjs "/Applications/FL Studio 2026.app/Contents/Resources/FL/Data/Patches/Plugin presets/Effects/Fruity Parametric EQ 2/Old Telephone.fst"
//
// Layout (read off FL's own presets; Default.fst is the control: 0 dB, evenly spread bands, Low shelf / 5 Peaking /
// High shelf): event 0xD5 (plugin data, varint length), int32 version 8, then int32 x7 each of gain (dB x 100),
// frequency (0..65536), bandwidth (0..65536), shape (0 off, 1 low pass, 2 band pass, 3 high pass, 4 notch,
// 5 low shelf, 6 peaking, 7 high shelf: the manual's order).
// ASSUMED, not measured: frequency is log 20 Hz..20 kHz (the range FL's graph draws), and bandwidth -> Q below.
import fs from 'fs';

const SHAPES = ['off', 'low pass', 'band pass', 'high pass', 'notch', 'low shelf', 'peaking', 'high shelf'];
export function decode(buf) {
    let i = buf.indexOf(Buffer.from([0x08, 0, 0, 0]), buf.indexOf(0xd5));
    if (buf[buf.indexOf(0xd5)] !== 0xd5 || i < 0) throw new Error('no Parametric EQ 2 data');
    i += 4;
    const rd = () => { const v = buf.readInt32LE(i); i += 4; return v; };
    const col = () => Array.from({ length: 7 }, rd);
    const gain = col(), freq = col(), bw = col(), shape = col();
    return gain.map((g, b) => ({
        band: b + 1, shape: SHAPES[shape[b]] ?? `? ${shape[b]}`, gainDb: g / 100,
        hz: 20 * Math.pow(1000, freq[b] / 65536), freqRaw: freq[b], bwRaw: bw[b],
    }));
}
if (import.meta.url === `file://${process.argv[1]}`) {
    for (const f of process.argv.slice(2)) {
        console.log(`== ${f.split('/').pop()}`);
        for (const b of decode(fs.readFileSync(f)))
            console.log(`  ${b.band}  ${b.shape.padEnd(10)} ${b.hz.toFixed(0).padStart(6)} Hz  ${b.gainDb.toFixed(2).padStart(7)} dB  (freq ${b.freqRaw}, bw ${b.bwRaw})`);
    }
}
