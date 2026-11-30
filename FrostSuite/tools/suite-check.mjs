#!/usr/bin/env node
// FROST SUITE CHECK -- holds SUITE.md's rules on every plugin folder under ~/RiderProjects.
//   node suite-check.mjs                 whole suite; exit 1 on any finding
//   node suite-check.mjs --only Octavia  only findings that name a path containing "Octavia" (before installing one plugin)
//   node suite-check.mjs --self-test     plants one of each defect in a scratch tree and proves each is caught (the control)
//   node suite-check.mjs --root <dir>    check another tree (the self-test uses this)
//   node suite-check.mjs --cab <file>    read Frost Cab's rig from another file (CAB's control: an older frostcab.hpp)
//
// Rules held (SUITE.md numbers):
//  COPY      (1) a run of code pasted between two files (8+ meaningful lines in a row), or a whole file copied
//  SDK       (1, 6) a plugin carrying its own AudioUnitSDK instead of FrostSuite/third_party/AudioUnitSDK
//  PARTS     (5) a device model's numbers typed outside parts.hpp (new Diode/BJT/JFET/OpAmp with a number)
//  CIRCUIT   ("Circuits are guides") a plugin's AU source reaching mna.hpp, parts_mna.hpp or a *_circuit.hpp
//  NAME      (2, 3) a pedal-shape AU whose Info.plist name/subtype/factory is not its own kInfo's
//  RETYPED   (2) another plugin's name typed as a string literal (a chain must read the pedal's kInfo.name)
//  SUBTYPE   two AUs with one subtype
//  TWIN      (1) a shared piece (Biquad, the live-plugin guard, the window photograph, HealthLog, keep-with-FL) written
//            again instead of #included from its one owner: COPY catches pasted text, TWIN catches re-typed text
//  REGISTER  (7) an AU missing from suite.json, or a suite.json row whose folder or engine file is gone
//  CAB       (9) a guitar pedal or amp plugin that is not in Frost Cab: every suite.json row of kind "pedal" or "amp",
//            and every AU in the pedal and amp folders (PedalCircuits/, FrostAmps/), must be a row of
//            FrostCab/src/frostcab.hpp's kBoard, kAmps or kRotary (his ask 2026-11-24, when the Bassbreaker 15 was not)
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import crypto from 'node:crypto';
import { execFileSync } from 'node:child_process';

const args = process.argv.slice(2);
const opt = (k) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : undefined; };

const SKIP_DIRS = new Set(['third_party', 'build', 'attic', 'renders', 'node_modules', '.git', 'art', 'concept', 'concepts',
  'schematics', 'library', 'reference', 'docs', 'fonts', 'Resources', 'logs', 'au_state', 'scene_movie', 'scene_preview']);
const SRC_EXT = new Set(['.h', '.hpp', '.cpp', '.mm', '.c']);
// the shared pieces whose re-typed twins TWIN looks for: the defining shape, and the one file allowed to have it
// folders with no Audio Unit that use the kit (2026-11-24): walked too, so a shared piece written again there is caught
const KIT_USERS_WITHOUT_AU = ['FrostPedal'];   // FrostBass left 2026-11-24: it has an AU (Frost Funk Bass)
const LEGACY_WAV_WRITERS = [   // 2026-11-24: Voice Booth moved onto the kit that day; these still write their own
  'FrostChip/tools/au_check.mm',
  'FrostChip/tools/chiptool.cpp',
  'FrostChip/tools/scene_movie.mm',
  'FrostCompressor/tools/comptest.cpp',
  'FrostDistortion/tools/fdtest.cpp',
  'FrostEQ/tools/eqtool.cpp',
  'FrostPiano/tools/render.cpp',
  'FrostRoom/tools/frtest.cpp',
  'FrostTrap/tools/au_check.mm',
  'FrostTrap/tools/traptool.cpp',
  'FrostWaterHarp/tools/fwhtest.cpp',
  'LookAtMe/tools/lamtool.cpp',
  'PedalCircuits/src/audio.hpp',
];
const TWINS = [
  { what: 'Biquad', shape: /\b(struct|class)\s+Biquad\b\s*[{:]/, owner: 'FrostSuite/kit/biquad.hpp' },
  { what: 'is-the-plugin-alive guard', shape: /\bbool\s+\w*WithLiveAU\s*\(|static\s+std::set<void\s*\*>\s*gLive\b/, owner: 'FrostSuite/kit/live_au.hpp' },
  { what: 'window photograph helper', shape: /cacheDisplayInRect:\s*\w+\.bounds\s+toBitmapImageRep/, owner: 'FrostSuite/kit/host_check.h' },
  { what: 'HealthLog', shape: /\b(struct|class)\s+HealthLog\b\s*[{:]/, owner: 'PedalCircuits/au/health.hpp' },
  { what: 'keep-the-window-with-FL helper', shape: /\bvoid\s+frostKeepWithFL\s*\(\s*NSView/, owner: 'FrostTrap/au/host_window.h' },
  { what: 'streaming oversampler run loop', shape: /for\s*\(\s*int\s+m\s*=\s*0\s*,\s*\w+\s*=\s*ph\s*;|\bdot4\s*\(\s*hp\.data\(\)/, owner: 'PedalCircuits/src/audio.hpp' },
  // 2026-11-25: the one plucked string is frost::PluckString (William: "Share one", for Frost Funk Bass and Frost Acoustic
  // Bass). Its defining line is the loop's one-pole low-pass on what comes back round the delay; no legacy (both moved).
  { what: 'plucked string loop', shape: /\b[\w.]+\s*\+=\s*\(\s*1\s*-\s*[\w.]*pole\s*\)\s*\*\s*\(\s*[\w.]*back\b/, owner: 'FrostSuite/kit/pluck_string.hpp' },
  { what: 'test LockIn', shape: /\b(struct|class)\s+LockIn\b\s*[{:]/, owner: 'PedalCircuits/tools/testkit.hpp' },
  { what: 'test complex solver csolve', shape: /\bstd::vector<\s*(cd|std::complex<double>)\s*>\s+csolve\s*\(/, owner: 'PedalCircuits/tools/testkit.hpp' },
  // 2026-11-24: the one WAV writer is frost::wav::Writer. `legacy` = the writers that were already there that day; the list
  // only shrinks (an entry that no longer writes its own WAV is a finding: strike it off). Readers (memcmp "RIFF") don't match.
  { what: 'WAV writer', shape: /"[^"\n]*WAVEfmt|\b(?:fwrite|fputs|write|tag|put)\s*\(\s*"RIFF|\bmem(?:cpy|move)\s*\([^,;]+,\s*"RIFF"/, owner: 'FrostSuite/kit/wav.hpp',
    alsoOwns: ['FrostSuite/tests/wav_write_test.cpp'],   // Voice Booth's old writer, kept there as the byte-for-byte reference
    legacy: LEGACY_WAV_WRITERS },
  // 2026-11-24: the window drawing helpers (rgb, slab, line, wrapped, ...) are FrostSuite/kit/view_ink.h (moved there from
  // FrostPiano/au the same day), used by the Piano and Funk Bass windows. `legacy` = the windows that typed their own rgb()
  // that day (shrink-only).
  { what: 'window ink helper rgb()', shape: /\bstatic\s+(?:inline\s+)?NSColor\s*\*\s*rgb\s*\(/, owner: 'FrostSuite/kit/view_ink.h',
    legacy: ['FrostBoothFX/au/BoothView.mm', 'FrostBoothSheet/au/BoothSheetView.mm', 'FrostChip/au/ChipView.mm', 'FrostCompressor/au/CompView.mm',
      'FrostEQ/au/EqView.mm', 'FrostTuner/au/TunerView.mm', 'FrostWaterHarp/au/FrostWaterHarpView.mm', 'LookAtMe/au/LookAtMeView.mm',
      'PedalCircuits/au/pedal_view.h'] },
  // 2026-11-25: the one rounded jump of a sawtooth or a pulse (polyBLEP) is frost::sawJump in FrostSuite/kit/saw.hpp (Frost
  // Synth Bass's copy moved onto it 12:21). Its defining line is the jump's second half, "t*t + t + t + 1" or "t*t + 2*t + 1" for any name.
  // `legacy` = the copies there that day (shrink-only): Frost Trap's blep() for its cymbal squares, moved onto sawJump
  // 2026-11-25 (traptool renders byte for byte the same), so the list is empty.
  { what: 'polyBLEP rounded jump', shape: /\b(\w+)\s*\*\s*\1\s*\+\s*(?:\1\s*\+\s*\1|2(?:\.0*)?f?\s*\*\s*\1)\s*\+\s*1\b/, owner: 'FrostSuite/kit/saw.hpp',
    legacy: [] },
];
const GUITAR_KINDS = new Set(['pedal', 'amp']);          // suite.json kinds that belong in Frost Cab
const GUITAR_FOLDERS = ['PedalCircuits', 'FrostAmps'];   // every AU in these folders is a guitar pedal or amp
const WINDOW = 8;           // consecutive meaningful lines that make a "paste"
const MIN_CHARS = 240;      // and at least this much code in them (skips include lists and brace runs)

function pluginFolders(root) {
  return fs.readdirSync(root, { withFileTypes: true })
    .filter((d) => d.isDirectory() && !/backup|FrostMilano|FrostControl/.test(d.name))
    .map((d) => d.name)
    .filter((n) => fs.existsSync(path.join(root, n, 'au')) || n === 'FrostSuite' || KIT_USERS_WITHOUT_AU.includes(n));
}

function walk(dir, out = []) {
  let ents; try { ents = fs.readdirSync(dir, { withFileTypes: true }); } catch { return out; }
  for (const e of ents) {
    if (e.name.startsWith('.')) continue;
    const p = path.join(dir, e.name);
    if (e.isSymbolicLink()) continue;
    if (e.isDirectory()) { if (!SKIP_DIRS.has(e.name) && !e.name.startsWith('build')) walk(p, out); }
    else if (SRC_EXT.has(path.extname(e.name))) out.push(p);
  }
  return out;
}

function stripComments(src) {
  return src.replace(/\/\*[\s\S]*?\*\//g, (m) => m.replace(/[^\n]/g, '')).replace(/\/\/[^\n]*/g, '');
}
function meaningfulLines(src) {
  return stripComments(src).split('\n').map((l, i) => ({ t: l.trim().replace(/\s+/g, ' '), n: i + 1 }))
    .filter((l) => l.t.length >= 4 && !/^#include|^#pragma|^namespace|^using |^[{}();,]+$|^(public|private|protected):$/.test(l.t));
}

function run(root) {
  const findings = [];
  const add = (rule, msg, paths) => findings.push({ rule, msg, paths });
  const rel = (p) => path.relative(root, p);
  const folders = pluginFolders(root);
  const files = folders.flatMap((f) => walk(path.join(root, f)));
  const text = new Map(files.map((f) => [f, fs.readFileSync(f, 'utf8')]));

  // ---- COPY: whole files, then pasted runs
  const byHash = new Map();
  for (const f of files) {
    const h = crypto.createHash('sha1').update(stripComments(text.get(f)).replace(/\s+/g, ' ')).digest('hex');
    if (!byHash.has(h)) byHash.set(h, []);
    byHash.get(h).push(f);
  }
  const wholeCopies = new Set();
  for (const group of byHash.values()) if (group.length > 1 && text.get(group[0]).trim().length > 200) {
    add('COPY', `same file in ${group.length} places: ${group.map(rel).join(', ')}`, group.map(rel));
    for (const g of group) wholeCopies.add(g);
  }
  const windows = new Map();
  for (const f of files) {
    if (wholeCopies.has(f)) continue;
    const ls = meaningfulLines(text.get(f));
    for (let i = 0; i + WINDOW <= ls.length; i++) {
      const chunk = ls.slice(i, i + WINDOW).map((l) => l.t).join('\n');
      if (chunk.length < MIN_CHARS) continue;
      const h = crypto.createHash('sha1').update(chunk).digest('hex');
      if (!windows.has(h)) windows.set(h, []);
      const w = windows.get(h);
      if (!w.some((x) => x.f === f)) w.push({ f, line: ls[i].n });
    }
  }
  const pairs = new Map();
  for (const w of windows.values()) {
    if (w.length < 2) continue;
    for (let a = 0; a < w.length; a++) for (let b = a + 1; b < w.length; b++) {
      const [x, y] = [w[a], w[b]].sort((p, q) => (p.f < q.f ? -1 : 1));
      const k = x.f + '|' + y.f;
      if (!pairs.has(k)) pairs.set(k, { x, y, n: 0 });
      pairs.get(k).n++;
    }
  }
  for (const p of pairs.values())
    add('COPY', `${p.n + WINDOW - 1}+ lines pasted (first at ${rel(p.x.f)}:${p.x.line} and ${rel(p.y.f)}:${p.y.line})`, [rel(p.x.f), rel(p.y.f)]);

  // ---- SDK
  for (const f of folders) {
    const sdk = path.join(root, f, 'third_party', 'AudioUnitSDK');
    if (f === 'PedalCircuits') continue;                       // the owner copy (the kit's symlink points here)
    try { if (!fs.lstatSync(sdk).isSymbolicLink()) add('SDK', `${f} carries its own AudioUnitSDK; build against FrostSuite/third_party/AudioUnitSDK`, [`${f}/third_party/AudioUnitSDK`]); } catch {}
  }

  // ---- PARTS
  const partsRe = /new\s+(?:mna::)?(Diode|BJT|JFET|OpAmp)\s*\(\s*\w+\s*,[^;]*?[,(]\s*-?\d[\d.]*(?:e-?\d+)?/;
  for (const f of files) {
    const b = path.basename(f);
    if (b === 'mna.hpp' || b === 'parts_mna.hpp' || b === 'parts.hpp') continue;
    stripComments(text.get(f)).split('\n').forEach((l, i) => {
      const m = l.match(partsRe);
      if (m) add('PARTS', `a ${m[1]}'s numbers typed at ${rel(f)}:${i + 1}; read them from parts.hpp`, [rel(f)]);
    });
  }

  // ---- CIRCUIT: transitive includes of every AU source
  const resolve = (from, inc) => { const p = path.resolve(path.dirname(from), inc); return fs.existsSync(p) ? p : null; };
  const reach = (f, seen = new Set()) => {
    if (seen.has(f)) return seen; seen.add(f);
    const src = text.get(f) ?? (fs.existsSync(f) ? fs.readFileSync(f, 'utf8') : '');
    for (const m of stripComments(src).matchAll(/#include\s+"([^"]+)"/g)) { const r = resolve(f, m[1]); if (r) reach(r, seen); }
    return seen;
  };
  for (const f of files) {
    if (!/\/au\/[^/]+\.(cpp|mm)$/.test(f)) continue;
    const bad = [...reach(f)].filter((r) => /(^|\/)(mna\.hpp|parts_mna\.hpp|[^/]*_circuit\.hpp)$/.test(r));
    if (bad.length) add('CIRCUIT', `${rel(f)} reaches the circuit solver (${bad.map((b) => path.basename(b)).join(', ')}): a plugin runs light DSP only`, [rel(f)]);
  }

  // ---- NAME: pedal-shape AUs against their own kInfo
  const infoOf = new Map();          // namespace -> {name, subtype, short, file}
  for (const f of files) {
    const src = stripComments(text.get(f));
    const m = src.match(/kInfo\s*=\s*\{\s*"([^"]+)"\s*,\s*"([^"]{4})"\s*,\s*"([^"]+)"/);
    if (!m) continue;
    const before = src.slice(0, m.index);
    const ns = [...before.matchAll(/namespace\s+(\w+)\s*\{/g)].pop()?.[1];
    if (ns) infoOf.set(ns, { name: m[1], subtype: m[2], short: m[3], file: f });
  }
  const plists = folders.flatMap((f) => { const d = path.join(root, f, 'au'); try { return fs.readdirSync(d).filter((n) => /Info\.plist$/.test(n)).map((n) => path.join(d, n)); } catch { return []; } });
  const comps = [];
  for (const p of plists) {
    let j; try { j = JSON.parse(execFileSync('plutil', ['-convert', 'json', '-o', '-', p], { encoding: 'utf8' })); } catch { add('NAME', `${rel(p)} is not a readable plist`, [rel(p)]); continue; }
    for (const c of j.AudioComponents ?? []) comps.push({ ...c, plist: p });
  }
  for (const f of files) {
    const m = stripComments(text.get(f)).split('\n').filter((l) => !/^\s*#\s*define/.test(l)).join('\n').match(/FROST_PEDAL_AU\(\s*(\w+)\s*\)/);
    if (!m) continue;
    const ns = m[1], info = infoOf.get(ns);
    if (!info) { add('NAME', `${rel(f)} wraps ${ns} but no kInfo for namespace ${ns} was found`, [rel(f)]); continue; }
    const c = comps.find((x) => x.factoryFunction === `${ns}_PedalAUFactory`);
    if (!c) { add('NAME', `no Info.plist names factory ${ns}_PedalAUFactory (for ${rel(f)})`, [rel(f)]); continue; }
    if (c.name !== `Frost: ${info.name}`) add('NAME', `${rel(c.plist)} says "${c.name}" but ${path.basename(info.file)} kInfo says "Frost: ${info.name}"`, [rel(c.plist), rel(info.file)]);
    if (c.subtype !== info.subtype) add('NAME', `${rel(c.plist)} subtype ${c.subtype} but kInfo says ${info.subtype}`, [rel(c.plist), rel(info.file)]);
  }

  // ---- SUBTYPE
  const seenSub = new Map();
  for (const c of comps) {
    if (seenSub.has(c.subtype) && seenSub.get(c.subtype).plist !== c.plist) add('SUBTYPE', `subtype ${c.subtype} used by ${rel(seenSub.get(c.subtype).plist)} and ${rel(c.plist)}`, [rel(c.plist), rel(seenSub.get(c.subtype).plist)]);
    else seenSub.set(c.subtype, c);
  }

  // ---- RETYPED: another plugin's name as a string literal
  const names = comps.map((c) => ({ name: String(c.name).replace(/^Frost: /, ''), folder: path.relative(root, c.plist).split(path.sep)[0] }))
    .filter((n) => n.name.length >= 6);
  const owners = new Map([...infoOf.values()].map((i) => [i.name, i.file]));
  for (const f of files) {
    const lits = [...stripComments(text.get(f)).matchAll(/"([^"\n]{6,80})"/g)].map((m) => m[1]);
    for (const n of names) {
      if (!lits.includes(n.name)) continue;
      const own = owners.get(n.name);
      if (own === f) continue;                                         // its own kInfo
      if (!own && rel(f).startsWith(n.folder + path.sep)) continue;    // an old-style AU naming itself in its own folder
      add('RETYPED', `${rel(f)} types the name "${n.name}"; read it from that plugin's kInfo.name`, [rel(f)]);
    }
  }

  // ---- TWIN: a shared piece written again under another prefix or with other variable names. COPY only sees text that
  // matches; these are the pieces that were re-typed rather than pasted (2026-11-22: ten `struct Biquad`s, six
  // `*WithLiveAU` guards, 21 window-photograph helpers), each recognised by its defining shape.
  for (const f of files) {
    const r = rel(f), src = stripComments(text.get(f));
    for (const t of TWINS) {
      if (r === t.owner || t.alsoOwns?.includes(r) || t.legacy?.includes(r)) continue;
      const m = src.match(t.shape);
      if (m) add('TWIN', `${r} defines its own ${t.what}; #include ${t.owner}`, [r]);
    }
  }
  for (const t of TWINS) for (const l of t.legacy ?? []) {
    const f = files.find((x) => rel(x) === l);
    if (f && !t.shape.test(stripComments(text.get(f)))) add('TWIN', `${l} is on the ${t.what}'s legacy list but no longer has its own: strike it off`, [l]);
    // its folder is walked but the file is gone (deleted or moved): the entry would never leave the list
    else if (!f && folders.includes(l.split('/')[0])) add('TWIN', `${l} is on the ${t.what}'s legacy list but is not there: strike it off`, [l]);
  }

  // ---- REGISTER
  const regPath = path.join(root, 'FrostSuite', 'suite.json');
  if (fs.existsSync(regPath)) {
    const reg = JSON.parse(fs.readFileSync(regPath, 'utf8'));
    const rows = reg.plugins ?? [];
    for (const c of comps) if (!rows.some((r) => r.subtype === c.subtype)) add('REGISTER', `${c.subtype} "${c.name}" (${rel(c.plist)}) is not in suite.json`, [rel(c.plist)]);
    for (const r of rows) {
      if (r.status === 'claimed') continue;
      const dir = path.join(root, r.folder);
      if (!fs.existsSync(dir)) add('REGISTER', `suite.json row ${r.subtype}: folder ${r.folder} is gone`, [r.folder]);
      else if (r.engine && !fs.existsSync(path.join(dir, r.engine))) add('REGISTER', `suite.json row ${r.subtype}: engine ${r.folder}/${r.engine} is gone`, [`${r.folder}/${r.engine}`]);
    }
  }

  // ---- CAB: every guitar pedal and amp plugin is a piece of Frost Cab. A piece is named in the rig by its own
  // namespace (`{slot, ns::kInfo, makePiece<...>}`), and the namespace's kInfo gives its subtype.
  const cabPath = opt('--cab') ? path.resolve(opt('--cab')) : path.join(root, 'FrostCab', 'src', 'frostcab.hpp');   // --cab <file>: another rig file (a control)
  const guitar = new Map();   // subtype -> { name, where }
  if (fs.existsSync(regPath)) for (const r of JSON.parse(fs.readFileSync(regPath, 'utf8')).plugins ?? [])
    if (GUITAR_KINDS.has(r.kind) && r.status !== 'claimed') guitar.set(r.subtype, { name: r.name, where: `suite.json (kind ${r.kind})`, path: r.folder });
  for (const c of comps) {
    const folder = rel(c.plist).split(path.sep)[0];
    if (GUITAR_FOLDERS.includes(folder) && !guitar.has(c.subtype)) guitar.set(c.subtype, { name: String(c.name).replace(/^Frost: /, ''), where: rel(c.plist), path: rel(c.plist) });
  }
  if (guitar.size) {
    if (!fs.existsSync(cabPath)) add('CAB', `Frost Cab's rig ${rel(cabPath)} is gone, so ${guitar.size} guitar pedal/amp plugin(s) have no cab`, [rel(cabPath)]);
    else {
      const cabSrc = stripComments(fs.readFileSync(cabPath, 'utf8'));
      const inCab = new Set();
      for (const m of cabSrc.matchAll(/\{\s*\d+\s*,\s*(\w+)::kInfo\s*,\s*makePiece\s*</g)) {
        const info = infoOf.get(m[1]) ?? [...infoOf.entries()].find(([ns]) => ns === m[1])?.[1];
        if (info) inCab.add(info.subtype);
      }
      if (!inCab.size) add('CAB', `${rel(cabPath)} names no pieces this check can read (the row shape \`{slot, ns::kInfo, makePiece<...>}\` changed?)`, [rel(cabPath)]);
      for (const [sub, g] of guitar) if (!inCab.has(sub))
        add('CAB', `${sub} "${g.name}" (${g.where}) is not in Frost Cab: add a row to kBoard (pedal) or kAmps (amp) in ${rel(cabPath)}, and its picture (SUITE.md "Frost Cab")`, [rel(cabPath), g.path]);
    }
  }
  return findings;
}

function report(findings, only) {
  const shown = only ? findings.filter((f) => f.paths.some((p) => p.includes(only)) || f.msg.includes(only)) : findings;
  const by = new Map();
  for (const f of shown) { if (!by.has(f.rule)) by.set(f.rule, []); by.get(f.rule).push(f.msg); }
  for (const [rule, msgs] of by) { console.log(`\n${rule} (${msgs.length})`); for (const m of msgs) console.log('  ' + m); }
  console.log(`\n${shown.length ? 'RED' : 'GREEN'}: ${shown.length} finding(s)${only ? ` naming "${only}"` : ''}`);
  return shown.length;
}

// ---- the control: plant one of each defect in a scratch tree and prove each is caught; prove a clean tree is green
function selfTest() {
  const t = fs.mkdtempSync(path.join(os.tmpdir(), 'frost-suite-check-'));
  const w = (p, s) => { fs.mkdirSync(path.dirname(path.join(t, p)), { recursive: true }); fs.writeFileSync(path.join(t, p), s); };
  const plist = (name, sub, factory) => `<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>AudioComponents</key><array><dict><key>name</key><string>${name}</string><key>subtype</key><string>${sub}</string><key>factoryFunction</key><string>${factory}</string><key>type</key><string>aufx</string><key>manufacturer</key><string>FrML</string></dict></array></dict></plist>`;
  const engine = (ns, name, sub) => `#pragma once\nnamespace ${ns} {\ninline constexpr frost::PedalInfo kInfo = {"${name}", "${sub}", "${ns}", kParams, 1, frost::Io::MonoIn};\n}\n`;
  const body = Array.from({ length: 12 }, (_, i) => `    float stage${i} = std::tanh(gainStage${i} * input * driveAmount + biasOffset${i}) * outputTrim${i};`).join('\n');
  // a clean suite: two pedals, registered, no copies
  w('FrostSuite/suite.json', JSON.stringify({ plugins: [{ subtype: 'AaAa', folder: 'PedA', engine: 'src/a.hpp', kind: 'pedal' }, { subtype: 'BbBb', folder: 'PedB', engine: 'src/b.hpp', kind: 'pedal' }] }));
  const cab = (rows) => `#pragma once\nnamespace frostcab {\ninline const BoardRow kBoard[] = {\n${rows.map((ns, i) => `    {${i + 1}, ${ns}::kInfo, makePiece<${ns}::Engine, ${ns}::kInfo>},`).join('\n')}\n};\n}\n`;
  w('FrostCab/src/frostcab.hpp', cab(['a', 'b']));
  w('FrostSuite/kit/pedal.hpp', '#pragma once\n');
  w('PedA/au/Info.plist', plist('Frost: Pedal A', 'AaAa', 'a_PedalAUFactory'));
  w('PedA/src/a.hpp', engine('a', 'Pedal A', 'AaAa') + `void runA(){\n${body}\n}\n`);
  w('PedA/au/AAU.cpp', '#include "../src/a.hpp"\nFROST_PEDAL_AU(a)\n');
  w('PedB/au/Info.plist', plist('Frost: Pedal B', 'BbBb', 'b_PedalAUFactory'));
  w('PedB/src/b.hpp', engine('b', 'Pedal B', 'BbBb') + 'void runB(){ return; }\n');
  w('PedB/au/BAU.cpp', '#include "../src/b.hpp"\nFROST_PEDAL_AU(b)\n');
  const clean = run(t);
  const results = [];
  const expect = (rule, plant, undo) => {
    plant();
    const f = run(t);
    results.push({ rule, ok: f.some((x) => x.rule === rule), got: [...new Set(f.map((x) => x.rule))].join(',') || 'none' });
    undo();
  };
  const keep = (p) => { const full = path.join(t, p); const had = fs.existsSync(full) ? fs.readFileSync(full, 'utf8') : null; return () => had === null ? fs.rmSync(full, { force: true }) : fs.writeFileSync(full, had); };
  let u;
  u = keep('PedB/src/b.hpp'); expect('COPY', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), `void pasted(){\n${body}\n}\n`), u);
  u = keep('PedB/src/copy.hpp'); expect('COPY', () => w('PedB/src/copy.hpp', fs.readFileSync(path.join(t, 'PedA/src/a.hpp'), 'utf8')), u);
  expect('SDK', () => w('PedB/third_party/AudioUnitSDK/AUBase.cpp', 'int x;\n'), () => fs.rmSync(path.join(t, 'PedB/third_party'), { recursive: true }));
  u = keep('PedB/src/b.hpp'); expect('PARTS', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'void p(){ auto *d = new Diode(c, "a", "k", 2.52e-9, 1.752); }\n'), u);
  u = keep('PedB/src/b.hpp'); expect('CIRCUIT', () => { fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), '#include "b_circuit.hpp"\n'); w('PedB/src/b_circuit.hpp', '#pragma once\n'); }, () => { u(); fs.rmSync(path.join(t, 'PedB/src/b_circuit.hpp')); });
  u = keep('PedB/au/Info.plist'); expect('NAME', () => w('PedB/au/Info.plist', plist('Frost: Pedal Bee', 'BbBb', 'b_PedalAUFactory')), u);
  u = keep('PedB/au/Info.plist'); expect('SUBTYPE', () => w('PedB/au/Info.plist', plist('Frost: Pedal B', 'AaAa', 'b_PedalAUFactory')), u);
  u = keep('PedB/src/b.hpp'); expect('RETYPED', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'const char *slot = "Pedal A";\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'struct Biquad {\n  double b0;\n};\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'bool pedWithLiveAU(void *au, int f);\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'void w(FILE *f){ fwrite("RIFF", 1, 4, f); }\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'void w(char *h){ memcpy(h, "RIFF", 4); }\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'static NSColor *rgb(int c, CGFloat a = 1);\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'float j(float x){ x = x - 1; return x * x + x + x + 1; }\n'), u);
  u = keep('PedB/src/b.hpp'); expect('TWIN', () => fs.appendFileSync(path.join(t, 'PedB/src/b.hpp'), 'float k(float t){ return t * t + 2 * t + 1; }\n'), u);
  // a legacy WAV writer's folder is there but the file is not (the entry must be struck off)
  expect('TWIN', () => w('LookAtMe/au/x.h', '#pragma once\n'), () => fs.rmSync(path.join(t, 'LookAtMe'), { recursive: true }));
  u = keep('FrostCab/src/frostcab.hpp'); expect('CAB', () => w('FrostCab/src/frostcab.hpp', cab(['a'])), u);
  expect('CAB', () => {   // a whole new amp, registered and named right, that nobody put in the cab
    const reg = JSON.parse(fs.readFileSync(path.join(t, 'FrostSuite/suite.json'), 'utf8'));
    reg.plugins.push({ subtype: 'AmpZ', folder: 'FrostAmps', engine: 'src/z.hpp', kind: 'amp' });
    w('FrostSuite/suite.json', JSON.stringify(reg));
    w('FrostAmps/src/z.hpp', engine('z', 'Amp Zed', 'AmpZ'));
    w('FrostAmps/au/Z-Info.plist', plist('Frost: Amp Zed', 'AmpZ', 'z_PedalAUFactory'));
    w('FrostAmps/au/ZAU.cpp', '#include "../src/z.hpp"\nFROST_PEDAL_AU(z)\n');
  }, () => {
    fs.rmSync(path.join(t, 'FrostAmps'), { recursive: true });
    const reg = JSON.parse(fs.readFileSync(path.join(t, 'FrostSuite/suite.json'), 'utf8'));
    reg.plugins = reg.plugins.filter((r) => r.subtype !== 'AmpZ'); w('FrostSuite/suite.json', JSON.stringify(reg));
  });
  u = keep('PedB/au/C-Info.plist'); expect('REGISTER', () => w('PedB/au/C-Info.plist', plist('Frost: Pedal C', 'CcCc', 'c_PedalAUFactory')), u);
  const after = run(t);
  fs.rmSync(t, { recursive: true, force: true });
  console.log(`clean tree: ${clean.length} finding(s) ${clean.length ? 'FAIL ' + JSON.stringify(clean) : 'ok'}`);
  for (const r of results) console.log(`${r.ok ? 'ok  ' : 'FAIL'}  planted ${r.rule.padEnd(8)} caught (rules seen: ${r.got})`);
  console.log(`tree restored: ${after.length} finding(s) ${after.length ? 'FAIL' : 'ok'}`);
  const bad = (clean.length ? 1 : 0) + (after.length ? 1 : 0) + results.filter((r) => !r.ok).length;
  console.log(bad ? `SELF-TEST FAILED (${bad})` : 'SELF-TEST PASSED: every planted defect is caught and a clean tree is green');
  return bad;
}

if (args.includes('--self-test')) process.exit(selfTest() ? 1 : 0);
const root = opt('--root') ?? path.join(os.homedir(), 'RiderProjects');
process.exit(report(run(root), opt('--only')) ? 1 : 0);
