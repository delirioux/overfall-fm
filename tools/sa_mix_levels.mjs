// SPDX-License-Identifier: GPL-3.0-only
// The mix by numbers (no ears): a style's groove, every track composed, each track alone and the drums' rows alone,
// RMS and LOUD (dB, the 90th percentile of 50 ms windows: what stands out) over 8 bars, averaged over a few seeds.
// Run after web/emu/sa_build.sh:   node tools/sa_mix_levels.mjs STYLE [build/sa_emu/overfall-fm.wasm] [SEEDS]
import fs from "fs";
const style = (process.argv[2] || "TRAP").toUpperCase();
const bytes = fs.readFileSync(process.argv[3] || "build/sa_emu/overfall-fm.wasm");
const seeds = +(process.argv[4] ?? 4);
const stub = new Proxy({}, { get: () => () => 0 });
const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: stub });
const w = instance.exports;
const str = (p) => { const m = new Uint8Array(w.memory.buffer); let s = ""; while (m[p]) s += String.fromCharCode(m[p++]); return s; };
const SR = 44100;
let buf = [];
const run = (sec, meas) => { for (let i = 0; i < (sec * SR) / 512; i++) { w.web_render(512); if (!meas) continue;
  const L = new Float32Array(w.memory.buffer, w.web_out_l(), 512), R = new Float32Array(w.memory.buffer, w.web_out_r(), 512);
  for (let k = 0; k < 512; k++) buf.push((L[k] + R[k]) / 2); } };
const press = (b) => { w.web_buttons(1 << b); run(0.03); w.web_buttons(0); run(0.03); };
const db = (x) => 20 * Math.log10(Math.max(x, 1e-9));
w._initialize(); w.web_nor_erase(); w.web_boot(); run(1.0);
let st = -1;
for (let k = 0; k < w.web_style_count(); k++) if (str(w.web_style_name(k)) === style) st = k;
if (st < 0) { console.log(`no style ${style}`); process.exit(1); }
// the layers: LEAD CHORD BASS 0..2, the drum rows 3..9 (KICK SNARE CLAP HATS TOMS RIM PERC), ARP 10, SFX 11
const ALL = 0xFFF, DR = 0x3F8;
const takes = [["MIX", 0], ["DRUMS", ALL & ~DR], ["BASS", ALL & ~4], ["CHORD", ALL & ~2], ["LEAD", ALL & ~1],
  ["ARP", ALL & ~0x400], ["SFX", ALL & ~0x800], ["  KICK", ALL & ~8], ["  SNARE", ALL & ~16], ["  CLAP", ALL & ~32],
  ["  HATS", ALL & ~64], ["  RIM", ALL & ~0x200]];
const sum = takes.map(() => [0, 0]);
for (let sd = 1; sd <= seeds; sd++) {
  w.web_test_style(st, sd * 7919); run(0.1);
  const bar = 4 * 60 / w.web_da_bpm();
  press(10); run(bar * 2);                         // (play; two bars in)
  takes.forEach(([, m], i) => {
    w.web_test_mute(m); run(0.3); buf = []; run(bar * 8, true);
    let ss = 0; for (const x of buf) ss += x * x;
    const win = Math.round(SR * 0.05), wr = [];
    for (let a = 0; a + win <= buf.length; a += win) { let s = 0; for (let k = a; k < a + win; k++) s += buf[k] * buf[k]; wr.push(Math.sqrt(s / win)); }
    wr.sort((a, b) => a - b);
    sum[i][0] += db(Math.sqrt(ss / buf.length)); sum[i][1] += db(wr[Math.floor(wr.length * 0.9)]);
  });
  w.web_test_mute(0); press(10); run(0.5);
}
console.log(`${style}, ${seeds} seeds:  RMS dB  LOUD dB`);
takes.forEach(([n], i) => console.log(`${n.padEnd(8)} ${(sum[i][0] / seeds).toFixed(1).padStart(7)} ${(sum[i][1] / seeds).toFixed(1).padStart(8)}`));
