// The booth's three effects built in the browser's own Web Audio, the way ClaudeVoice/booth/deck.js makeStrip /
// applyFx / buildRoom build them (copied, values set directly instead of glided), rendered OFFLINE (an
// OfflineAudioContext: nothing is played) on the same test sound as tools/fxtest.cpp, measured the same way.
// Run it in a browser page (paste, then `await boothTwin()`); it resolves to the JSON fxtest prints.
async function boothTwin(only) {
  const SR = 48000, N = 3 * SR;
  const expo = (a, b, v) => a * Math.pow(b / a, v), clamp = (x, a, b) => Math.max(a, Math.min(b, x));
  function signal(c) {
    const b = c.createBuffer(2, N, SR), L = b.getChannelData(0), R = b.getChannelData(1);
    for (let i = 0; i < N; i++) {
      const t = i / SR, env = t < 0.3 ? 0.5 * (1 - Math.cos(2 * Math.PI * t / 0.3)) : 0;
      L[i] = 0.5 * env * Math.sin(2 * Math.PI * 220 * t); R[i] = 0.5 * env * Math.sin(2 * Math.PI * 330 * t + 0.3);
    }
    L[24000] += 0.8; R[24000] += -0.6;
    const s = c.createBufferSource(); s.buffer = b; return s;
  }
  // ---- deck.js buildRoom, word for word, except that its Math.random is the plugin's seeded noise (src/boothfx.hpp),
  // so the two rooms are the same room and can be graded sample for sample
  function seeded() {
    let s = 0x9E3779B97F4A7C15n; const M = (1n << 64n) - 1n;
    return () => { s ^= (s << 13n) & M; s ^= s >> 7n; s ^= (s << 17n) & M; return Number(s >> 11n) / 9007199254740992; };
  }
  function buildRoom(c, r) {
    const Math_random = seeded(); const Math = Object.assign(Object.create(globalThis.Math), {random: Math_random});
    var sr = c.sampleRate, decay = 0.2 * Math.pow(100, r.decay), n = Math.round(sr * Math.min(12, decay * 1.25 + 0.05));
    var b = c.createBuffer(2, n, sr), L = b.getChannelData(0), R = b.getChannelData(1);
    var p = 0.004 + 0.996 * r.diff * r.diff, amp = 1 / Math.sqrt(p), build = Math.max(1, Math.round(sr * (0.004 + r.size * 0.07)));
    var fall = Math.exp(-6.9078 / (decay * sr)), e = 1, sep = r.sep, damp = r.damp < 0.995 ? expo(1000, 20000, r.damp) : 0;
    var yl = 0, yr = 0, k = 0, kStep = damp ? Math.pow(damp / 20000, 1 / (decay * sr)) : 1, fc = 20000, w = -2 * Math.PI / sr;
    for (var i = 0; i < n; i++) {
      var a = Math.random() < p ? (Math.random() * 2 - 1) * amp : 0, q = Math.random() < p ? (Math.random() * 2 - 1) * amp : 0;
      var l = a, rr = (1 - sep) * a + sep * q;
      if (damp) { if ((i & 63) === 0) { k = Math.exp(w * Math.max(damp, fc)); } fc *= kStep; yl = (1 - k) * l + k * yl; yr = (1 - k) * rr + k * yr; l = yl; rr = yr; }
      var g = e * (i < build ? i / build : 1); e *= fall;
      L[i] = l * g; R[i] = rr * g;
    }
    if (r.er > 0.005) {
      var gap = 0.004 + r.size * 0.05, lvl = r.er * 0.35 * Math.sqrt(decay * sr / 13.8), T = [0.4, 0.7, 1, 1.3, 1.7, 2.1, 2.6, 3.2];
      for (var j = 0; j < T.length; j++) {
        var at = Math.round(T[j] * gap * sr); if (at >= n) break;
        var v = lvl * Math.pow(0.82, j) * (j % 2 ? -1 : 1), side = j % 2 ? sep : -sep;
        L[at] += v * (1 - Math.max(0, side) * 0.7); R[at] += v * (1 + Math.min(0, side) * 0.7);
      }
    }
    return b;
  }
  const FXD = {reverb: {pre: 0.04, size: 0.5, diff: 1, decay: 0.5396, damp: 1, locut: 0, hicut: 1, er: 0.3, sep: 1},
    chorus: {delay: 0.448, depth: 0.35, stereo: 0.7, lfo1: 0.6006, lfo2: 0.6751, lfo3: 0.5284, wave: 0, xtype: 1, cross: 0},
    echo: {mode: 0, fb: 0.45, cutoff: 0.6215, time: 2 / 15, offset: 0.5}};
  function chorus(c, src, ch) {
    const out = c.createGain(); out.gain.value = 0.85;
    const chX = c.createBiquadFilter(); chX.type = ch.xtype >= 0.5 ? "highpass" : "lowpass"; chX.frequency.value = expo(20, 20000, ch.cross);
    src.connect(chX);
    const base = (1 + 29 * ch.delay) / 1000, depth = 10 * ch.depth / 1000, lfo = [ch.lfo1, ch.lfo2, ch.lfo3], wave = ch.wave >= 0.5 ? "triangle" : "sine";
    for (let i = 0; i < 3; i++) {
      const d = c.createDelay(0.1), o = c.createOscillator(), dg = c.createGain(), sp = c.createStereoPanner(), g = c.createGain();
      d.delayTime.value = Math.max([1, 1.5, 1.25][i] * base, depth + 0.0008); dg.gain.value = depth; g.gain.value = 0.7;
      o.frequency.value = expo(0.02, 5, lfo[i]); o.type = wave; sp.pan.value = [-1, 1, 0][i] * ch.stereo;
      o.connect(dg); dg.connect(d.delayTime); o.start(0);
      chX.connect(d); d.connect(g); g.connect(sp); sp.connect(out);
    }
    return out;
  }
  function echo(c, src, e, beat) {
    const out = c.createGain(), send = c.createGain(); send.gain.value = 0.8;
    const spl = c.createChannelSplitter(2), mrg = c.createChannelMerger(2), gn = (v) => { const g = c.createGain(); g.gain.value = v; return g; };
    const eL = c.createDelay(4), eR = c.createDelay(4);
    const tL = c.createBiquadFilter(), tR = c.createBiquadFilter(); tL.type = tR.type = "lowpass"; tL.Q.value = tR.Q.value = -3.0103;
    const soft = new Float32Array(1025); for (let si = 0; si < 1025; si++) soft[si] = Math.tanh(si / 512 - 1);
    const cL = c.createWaveShaper(), cR = c.createWaveShaper(); cL.curve = cR.curve = soft;
    const m = Math.round(e.mode * 2), fb = Math.min(0.92, e.fb * 0.92);
    const iLL = gn(m === 2 ? 0.5 : 1), iRL = gn(m === 2 ? 0.5 : 0), iRR = gn(m === 2 ? 0 : 1), iLR = gn(0);
    const fLL = gn(m === 0 ? fb : 0), fRR = gn(m === 0 ? fb : 0), fLR = gn(m === 0 ? 0 : fb), fRL = gn(m === 0 ? 0 : fb);
    tL.frequency.value = tR.frequency.value = e.cutoff >= 0.995 ? 20000 : expo(200, 20000, e.cutoff);
    const steps = 1 + Math.round(e.time * 15), base = clamp(beat * steps / 4, 0.03, 3.6), o = (e.offset - 0.5) * 2;
    eL.delayTime.value = clamp(base * (1 - o * 0.25), 0.01, 3.9); eR.delayTime.value = clamp(base * (1 + o * 0.25), 0.01, 3.9);
    src.connect(send); send.connect(spl);
    spl.connect(iLL, 0); spl.connect(iLR, 0); spl.connect(iRR, 1); spl.connect(iRL, 1);
    iLL.connect(eL); iRL.connect(eL); iRR.connect(eR); iLR.connect(eR);
    eL.connect(tL); eR.connect(tR); tL.connect(cL); tR.connect(cR);
    cL.connect(fLL); fLL.connect(eL); cL.connect(fLR); fLR.connect(eR);
    cR.connect(fRR); fRR.connect(eR); cR.connect(fRL); fRL.connect(eL);
    cL.connect(mrg, 0, 0); cR.connect(mrg, 0, 1); mrg.connect(out);
    return out;
  }
  function reverb(c, src, r) {
    const send = c.createGain(); send.gain.value = 1.1;
    const pre = c.createDelay(1); pre.delayTime.value = r.pre * 0.3; pre.channelCount = 1; pre.channelCountMode = "explicit";
    const lo = c.createBiquadFilter(); lo.type = "highpass"; lo.frequency.value = r.locut <= 0.005 ? 10 : expo(20, 1000, r.locut);
    const hi = c.createBiquadFilter(); hi.type = "lowpass"; hi.frequency.value = r.hicut >= 0.995 ? 22000 : expo(1000, 20000, r.hicut);
    const nv = c.createConvolver(); nv.buffer = buildRoom(c, r);
    src.connect(send); send.connect(pre); pre.connect(nv); nv.connect(lo); lo.connect(hi);
    return hi;
  }
  const W = (base, over) => Object.assign({}, base, over);
  const cases = {
    "chorus-default": (c, s) => chorus(c, s, FXD.chorus),
    "chorus-wild": (c, s) => chorus(c, s, W(FXD.chorus, {wave: 1, xtype: 0, cross: 0.6, stereo: 1, depth: 0.9, lfo1: 0.85})),
    "echo-default": (c, s) => echo(c, s, FXD.echo, 0.5),
    "echo-pingpong": (c, s) => echo(c, s, W(FXD.echo, {mode: 1, fb: 0.5}), 0.5),
    "echo-inverted-long": (c, s) => echo(c, s, W(FXD.echo, {mode: 0.5, fb: 0.82, cutoff: 0.5, time: 7 / 15, offset: 0.75}), 0.4),
    "echo-hot": (c, s) => echo(c, s, W(FXD.echo, {fb: 1, cutoff: 1, time: 0}), 0.5),
    "reverb-default": (c, s) => reverb(c, s, FXD.reverb),
    "reverb-small": (c, s) => reverb(c, s, W(FXD.reverb, {pre: 0.01, size: 0.15, decay: 0.2, damp: 0.6, er: 0.6})),
    "reverb-dark": (c, s) => reverb(c, s, W(FXD.reverb, {pre: 0.02, size: 0.3, decay: 0.55, damp: 0.25, hicut: 0.6, er: 0})),
    "reverb-grainy": (c, s) => reverb(c, s, W(FXD.reverb, {size: 0.6, diff: 0.15, decay: 0.6, er: 0.4})),
    "reverb-cut-mono": (c, s) => reverb(c, s, W(FXD.reverb, {locut: 0.5, hicut: 0.4, sep: 0})),
  };
  const res = {};
  for (const name of Object.keys(cases)) {
    if (only && !only.includes(name)) continue;
    const c = new OfflineAudioContext(2, N, SR), s = signal(c);
    cases[name](c, s).connect(c.destination); s.start(0);
    const b = await c.startRendering(), o = {};
    for (const [k, ch] of [["L", 0], ["R", 1]]) {
      const x = b.getChannelData(ch), rms = [], sm = [];
      for (let w = 0; w < N / 960; w++) { let q = 0; for (let i = w * 960; i < (w + 1) * 960; i++) q += x[i] * x[i]; rms.push(+Math.sqrt(q / 960).toPrecision(7)); }
      for (let j = 0; j < 24; j++) sm.push(+x[1000 + j * 5731].toPrecision(7));
      o["rms" + k] = rms; o["s" + k] = sm;
    }
    res[name] = o;
  }
  return res;
}
