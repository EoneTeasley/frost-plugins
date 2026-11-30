// Grade the plugins (fxtest's JSON) against the booth's own Web Audio (webaudio-twin.js's JSON).
//   node tools/compare.mjs ours.json browser.json
// Chorus and echo: every 20 ms window's level within 0.5 dB wherever the browser's is above -60 dBFS, and the raw
// samples within 2% of the louder one's size (+1e-4). Reverb (noise rooms, different noise): each window within 3 dB
// where louder than -50 dBFS, and the whole tail's energy within 1.5 dB.
import fs from "fs";
const [a, b] = process.argv.slice(2).map((f) => JSON.parse(fs.readFileSync(f, "utf8")));
const db = (x) => 20 * Math.log10(Math.max(x, 1e-12));
let bad = 0;
for (const name of Object.keys(b)) {
  if (!a[name]) { console.log(`${name}: missing from ours`); bad++; continue; }
  const verb = name.startsWith("reverb"), floor = verb ? -50 : -60, tol = verb ? 3 : 0.5;
  let worst = 0, at = -1, sampleWorst = 0, eA = 0, eB = 0;
  for (const k of ["L", "R"]) {
    const ra = a[name]["rms" + k], rb = b[name]["rms" + k];
    for (let w = 0; w < rb.length; w++) {
      eA += ra[w] * ra[w]; eB += rb[w] * rb[w];
      if (db(rb[w]) < floor) continue;
      const d = Math.abs(db(ra[w]) - db(rb[w]));
      if (d > worst) { worst = d; at = w; }
    }
    {                                        // (the rooms are the same seeded noise since 2026-11-20, so the reverb is graded on samples too)
      const sa = a[name]["s" + k], sb = b[name]["s" + k];
      for (let j = 0; j < sb.length; j++) sampleWorst = Math.max(sampleWorst, Math.abs(sa[j] - sb[j]) / (Math.max(Math.abs(sa[j]), Math.abs(sb[j])) + 1e-4));
    }
  }
  const total = Math.abs(db(Math.sqrt(eA)) - db(Math.sqrt(eB)));
  const ok = worst <= tol && sampleWorst <= 0.02 && (!verb || total <= 1.5);
  if (!ok) bad++;
  console.log(`${name.padEnd(20)} worst window ${worst.toFixed(2)} dB (at ${(at * 0.02).toFixed(2)} s), whole ${total.toFixed(2)} dB` +
    `, samples within ${(sampleWorst * 100).toFixed(2)}%` + `  ${ok ? "ok" : "FAIL"}`);
}
console.log(bad ? `${bad} FAILED` : "all agree");
process.exit(bad ? 1 : 0);
