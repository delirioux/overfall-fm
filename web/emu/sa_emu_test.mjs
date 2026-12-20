// SPDX-License-Identifier: GPL-3.0-only
// OVERFALL FM in Node, as the browser's worklet runs it (build/sa_emu/overfall-fm.wasm, web/emu/sa_web.c). After Overfall FM's test.
//   node web/emu/sa_emu_test.mjs build/sa_emu/overfall-fm.wasm
// Checks: it boots stopped and silent on PLAY; PLAY plays the groove (sound, the bars moving, PLAY's LED); the
// pages open; PLAY again stops to silence; SETS stores a groove in the flash; the next start has another groove and
// the set still there.
import fs from "fs";

const bytes = fs.readFileSync(process.argv[2] || "build/sa_emu/overfall-fm.wasm");
const stub = new Proxy({}, { get: () => () => 0 });   // wasi imports the reactor never calls
const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: stub });
let w = instance.exports;
const B = { FX: 0, SCL: 1, ENV: 2, LFO: 3, EDIT: 4, GLO: 5, HOME: 6, SAVE: 7, ARP: 8, SEQ: 9, PLAY: 10, REC: 11, OCTDN: 12, OCTUP: 13 };
const EN = { SELECT: 0, ALGO: 1, PRESETS: 2, K1: 3, K2: 4, K3: 5, K4: 6 };
let fails = 0;
const check = (what, ok) => { console.log(`overfall-fm emu: ${what.padEnd(60)} ${ok ? "ok" : "FAIL"}`); if (!ok) fails++; };
const str = (p) => { const m = new Uint8Array(w.memory.buffer); let s = ""; while (m[p]) s += String.fromCharCode(m[p++]); return s; };

w._initialize();
w.web_nor_erase();
// another firmware's project in the first sets' object (Felucca's slot B, type 2), its sequence high
const crc32 = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xEDB88320 : c >>> 1; } return ~c >>> 0; };
{
  const nor = new Uint8Array(w.memory.buffer, w.web_nor(), w.web_nor_size()), base = 0x9A000;   // its copy B
  const body = new Uint8Array(64).fill(7), h = new DataView(new ArrayBuffer(32));
  h.setUint32(0, 0x554C4546, true); h.setUint16(4, 2, true); h.setUint16(6, 1, true);
  h.setUint32(8, 100, true); h.setUint32(12, body.length, true); h.setUint32(16, crc32(body), true);
  h.setUint32(20, 0xFFFFFFFF, true); h.setUint32(24, 0xFFFFFFFF, true);
  h.setUint32(28, crc32(new Uint8Array(h.buffer, 0, 28)), true);
  nor.set(new Uint8Array(h.buffer), base);
  nor.set(body, base + 256);
}
w.web_boot();
let peak = 0;
const run = (sec) => {
  for (let i = 0; i < (sec * 44100) / 512; i++) {
    w.web_render(512);
    for (const v of new Float32Array(w.memory.buffer, w.web_out_l(), 512)) peak = Math.max(peak, Math.abs(v));
  }
};
const press = (b) => { w.web_buttons(1 << b); run(0.05); w.web_buttons(0); run(0.05); };
// stopped, from the 1: PLAY pauses, then held stops (a tap alone goes on from where it was)
const stop = () => { if (w.web_playing()) press(B.PLAY); w.web_buttons(1 << B.PLAY); run(0.8); w.web_buttons(0); run(0.2); };

{ // (0.8.46) the LED test round under the logo: every key and button lit in turn, all at the end, dark after
  let keys = 0, btns = 0, allAt = false, mirror = true, firstKeys = 0;
  for (let i = 0; i < (0.9 * 44100) / 128; i++) {
    w.web_render(128);
    const kl = w.web_lit_keys();
    keys |= kl; btns |= w.web_lit_buttons();
    if (kl !== 0x7FFFFFF) for (let k = 0; k < 27; k++) if (((kl >> k) & 1) !== ((kl >> (26 - k)) & 1)) mirror = false;
    if (!firstKeys && kl) firstKeys = kl;
    if (kl === 0x7FFFFFF && (w.web_lit_buttons() >> 14) & 1) allAt = true;
  }
  check(`LED test round: the keys from both ends to the middle (first ${firstKeys.toString(16)})`,
        mirror && firstKeys === ((1 << 0) | (1 << 26) >>> 0));
  check(`LED test round: all 27 keys (${(keys >>> 0).toString(16)}), the buttons and PLAY's green, then all at once`,
        keys === 0x7FFFFFF && ((btns >> 14) & 1) && allAt);
}
run(2);
check(`boots Overfall FM ${str(w.web_da_version())} on the start page, stopped`, w.web_da_page() === 8 && !w.web_playing());
press(B.HOME);                                       // (Overfall FM) HOME: past the start page, to HOME
check(`HOME from the start page: MAIN (${w.web_da_page()})`, w.web_da_page() === 0);
check(`a fresh groove is in (${w.web_da_style()} layers)`, w.web_da_style() === 12);   // LEAD CHORD BASS, the seven drum rows, ARP, SFX
const groove1 = w.web_da_groove();
check("silent while stopped", peak < 1e-3);

press(B.PLAY);
peak = 0;
run(8);
for (let i = 0; i < 80 && w.web_da_bar() < 3; i++) run(0.25);   // (a slow style: 3 bars take longer)
check(`PLAY plays (peak ${peak.toFixed(3)}, bar ${w.web_da_bar()})`, w.web_playing() && peak > 0.02 && peak <= 1 && w.web_da_bar() >= 3);
check("PLAY's green LED lit", (w.web_lit_buttons() >> 14) & 1);
// PRESETS picks a track on HOME (DRUMS BASS CHORD LEAD), FX opens it, FX its pages, SCL the KEY page; SELECT the tempo
const pages = [];
w.web_enc(EN.PRESETS, -10); run(0.1); w.web_enc(EN.PRESETS, 3); run(0.2);
press(B.FX); pages.push(w.web_da_page(), w.web_da_view());                            // CHORD: its page
press(B.HOME); w.web_enc(EN.PRESETS, -1); run(0.2); press(B.FX);                      // BASS (playing)
let wv = 0;
for (let i = 0; i < 40; i++) { run(0.05); wv = Math.max(wv, w.web_da_wave()); }
check(`a track's wave while it plays (${wv} points)`, w.web_da_page() === 1 && w.web_da_view() === 3 && wv === 96);
press(B.FX); pages.push(w.web_da_fx());                                                // its first FX page
press(B.SCL); pages.push(w.web_da_page());                                             // KEY
check(`PRESETS, FX, FX, SCL: CHORD's page, an FX page, KEY (${pages.join(" ")})`,
      pages[0] === 1 && pages[1] === 2 && pages[2] === 1 && pages[3] === 2);
press(B.SCL); press(B.HOME);
{   // MIDI in: a note on a track's own channel, on another, by the TRS input
  w.web_buttons(0); if (w.web_playing()) press(B.PLAY); run(1.5);   // stopped, quiet
  peak = 0; run(0.3); const quiet = peak;
  const chs = [0, 1, 2, 3].map(k => w.web_midi_ch(k)).join(' ');
  check(`MIDI OUT's channels as out of the box after a boot (${chs}; a boot saved them OFF before)`, chs === '1 2 3 10');
  // (only a note just sent is its echo, dropped: this one was not)
  peak = 0; w.web_midi(0x90, 36, 110); run(0.3); w.web_midi(0x80, 36, 0); run(0.3); const own = peak;
  peak = 0; w.web_midi(0x95, 48, 110); run(0.3); w.web_midi(0x85, 48, 0); run(0.3); const other = peak;
  check(`MIDI in: over USB LEAD's own channel 1 played (${own.toFixed(3)}, quiet ${quiet.toFixed(3)}), on 6 the picked track (${other.toFixed(3)})`,
        own > 0.01 && other > 0.01);
  peak = 0; w.web_midi_trs(0x90, 48, 110); run(0.3); w.web_midi_trs(0x80, 48, 0); run(0.3); const trs = peak;
  check(`MIDI in: channel 1 by the TRS input played (${trs.toFixed(3)})`, trs > 0.01);
  press(B.PLAY); run(0.3);
}
{   // EDIT held: TAPE STOP, the mix slows to silence; let go: back
  peak = 0; run(1); const live = peak;
  w.web_buttons(1 << B.EDIT); run(1.5); peak = 0; run(0.5); const stopped = peak;
  w.web_buttons(0); run(0.1); peak = 0; run(1); const back = peak;
  check(`EDIT held: TAPE STOP (${live.toFixed(3)} -> ${stopped.toFixed(3)} -> ${back.toFixed(3)})`,
        stopped < live * 0.3 && back > live * 0.5 && w.web_da_page() !== 6);   // (6: EDIT, not opened)
}
press(B.HOME); press(B.GLO);                                                          // the MIXER: the whole mix's scope
wv = 0;
for (let i = 0; i < 40; i++) { run(0.05); wv = Math.max(wv, w.web_da_wave()); }
check(`the MIXER's scope of the whole mix (${wv} points)`, wv === 96);
press(B.HOME);
run(0.5);
check("HOME returns HOME", w.web_da_page() === 0);
const bpm = w.web_da_bpm();
w.web_enc(EN.SELECT, 1); run(0.2);
check("SELECT: the tempo", w.web_da_bpm() === bpm + 1 && w.web_da_page() === 0);
press(B.HOME); run(0.3);

press(B.PLAY);
run(4);
peak = 0;
run(1);
check(`PLAY again stops (tail peak ${peak.toFixed(4)})`, !w.web_playing() && peak < 1e-3);

const writes = w.web_flash_writes_count();
w.web_enc(EN.K1, -2);  // FILTER
run(4);
check("a setting changed, stopped: LAST keeps it", w.web_flash_writes_count() > writes && w.web_da_set_used(8) === 1);
const groove1b = w.web_da_groove();
press(B.HOME); press(B.GLO); press(B.GLO); press(B.GLO); press(B.GLO);           // GLO: MIXER STYLE LIVE PATTERNS
check(`GLO four times: PATTERNS (${w.web_da_page()})`, w.web_da_page() === 4);
w.web_enc(EN.K2, 1); run(0.1);  // SAVE INTO IT
w.web_enc(EN.K1, 2); run(0.1);  // pattern 3
press(B.SEQ); run(0.2);
const saved3 = w.web_da_groove();                         // (EVOLVE may have rewritten it since the boot)
check("PATTERNS: SEQ saves into pattern 3", w.web_da_set_used(2) && !w.web_da_set_used(0));
w.web_enc(EN.K1, -2); run(0.1);  // pattern 1
press(B.SEQ); run(0.2);
w.web_enc(EN.K2, -1); run(0.1);  // PLAY IT
w.web_enc(EN.K1, 2); run(0.1);
if (w.web_playing()) press(B.PLAY);
w.web_set_play(1, 2); run(3.6);                            // (1.0.4) A/B 8 BARS, EVOLVE MORE: kept over power-off
const nor = new Uint8Array(w.memory.buffer, w.web_nor(), w.web_nor_size()).slice();
{
  const again = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: stub });
  w = again.instance.exports;
  w._initialize();
  new Uint8Array(w.memory.buffer, w.web_nor(), w.web_nor_size()).set(nor);
  w.web_boot();
  run(1);
  check(`the next start: the start page, another groove (${w.web_da_page()})`,
        w.web_da_page() === 8 && w.web_da_groove() !== groove1 && w.web_da_style() === 12);
  check(`the next start: EVOLVE as it was (${w.web_play_bits()})`, w.web_play_bits() === (2 << 2));
  check("the next start: patterns 1 and 3 still there", w.web_da_set_used(2) === 1 && w.web_da_set_used(0) === 1);
  run(8);                                                    // (a while on the start page: its groove is not LAST)
  press(B.SEQ); run(0.5);                                    // CONTINUE LAST GROOVE
  check(`CONTINUE LAST GROOVE, after 9 s on the start page (${w.web_da_page()})`, w.web_da_page() === 0 && w.web_da_groove() === groove1b && !w.web_demo_on());
  press(B.HOME); press(B.GLO); press(B.GLO); press(B.GLO); press(B.GLO);   // PATTERNS
  w.web_enc(EN.K1, 2); run(0.1);                             // pattern 3, PLAY IT
  press(B.SEQ); run(0.3);
  check(`PATTERNS: SEQ plays pattern 3 (${w.web_da_page()})`, w.web_da_groove() === saved3);
  w.web_enc(EN.K1, 9); run(0.1);                             // LAST
  press(B.SEQ); run(0.3);
  check("PATTERNS: SEQ on LAST brings the last groove back", w.web_da_groove() === groove1b);
  press(B.HOME); press(B.GLO); press(B.GLO);                 // GLO's STYLE page
  let gabber = 0;
  for (let k = 0; k < w.web_style_count(); k++) if (str(w.web_style_name(k)) === "GABBER") gabber = k;
  w.web_enc(EN.K1, -60); run(0.1); w.web_enc(EN.K1, gabber); run(0.1);   // GABBER (170..180)
  const g0 = w.web_da_groove();
  press(B.SEQ); run(0.5);
  check(`STYLE: SEQ, a groove in it (${w.web_da_bpm()} BPM)`, w.web_da_groove() !== g0 && w.web_da_bpm() >= 170 && w.web_da_bpm() <= 180);
  {   // SEQ held a second on HOME: GENERATE, a new groove
    press(B.HOME); run(1);
    const a0 = w.web_da_groove();
    w.web_buttons(1 << B.SEQ); run(1.3); w.web_buttons(0); run(1);
    check("HOME, SEQ held: GENERATE, a new groove", w.web_da_groove() !== a0);
  }
  {   // MIDI LEARN: MENU > MIDI's KNOB 3, the knob, the controller; on channel 8 (none of its own)
    if (w.web_playing()) press(B.PLAY);
    const midi = () => { w.web_buttons(1 << B.HOME); run(0.8); w.web_buttons(0); run(0.1); press(B.HOME); press(B.HOME); run(0.1); };
    const cc = (c, v) => { w.web_midi(0xB7, c, v); run(0.1); };
    press(B.HOME); w.web_enc(EN.PRESETS, -10); run(0.1);
    midi(); w.web_enc(EN.K3, 1); run(0.1);
    const armed = w.web_ml_state();
    w.web_enc(EN.PRESETS, 2); run(0.1);                      // BASS
    const l0 = w.web_da_live(2, 0);
    w.web_enc(EN.K2, 1); run(0.1);                           // its LEVEL: picked, not turned
    const still = w.web_da_live(2, 0) === l0 && w.web_ml_state() === 2;
    cc(64, 127); cc(64, 0); cc(21, 90);                      // (the pedal is never learned)
    check(`MIDI LEARN: a knob picked, a controller on it (${armed} ${w.web_ml(0).toString(16)})`,
          armed === 1 && still && w.web_ml(0) === (1 | 21 << 8 | 2 << 16) && w.web_ml_state() === 0);
    cc(21, 0); const lo = w.web_da_live(2, 0); cc(21, 127); const hi = w.web_da_live(2, 0);
    check(`MIDI LEARN: CC 21 turns BASS' LEVEL (${lo} ${hi})`, lo === 0 && hi === 100);
    press(B.HOME); cc(7, 64); const l7 = w.web_da_live(2, 0); cc(74, 127); cc(74, 64);
    check(`CC 7 and 74 turn the picked track's LEVEL and CUTOFF (${l7} ${w.web_da_live(2, 1)})`, l7 === 50 && w.web_da_live(2, 1) === 50);
    cc(7, 89);                                               // (as it was)
    run(5);
    const nor2 = new Uint8Array(w.memory.buffer, w.web_nor(), w.web_nor_size()).slice(), kept = w.web_ml(0);
    const w0 = w;
    w = (await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: stub })).instance.exports;
    w._initialize();
    new Uint8Array(w.memory.buffer, w.web_nor(), w.web_nor_size()).set(nor2);
    w.web_boot(); run(0.5);
    check("MIDI LEARN: kept over power-off", w.web_ml(0) === kept && !w.web_ml(1));
    w = w0;
    midi(); w.web_enc(EN.K4, 1); run(0.1); press(B.SEQ); run(0.1);
    check("MIDI LEARN: SEQ clears the one shown", !w.web_ml(0));
    w.web_buttons(1 << B.HOME); run(0.8); w.web_buttons(0); run(0.1);
    w.web_enc(EN.PRESETS, -10); run(0.1); press(B.SEQ); run(0.1);   // HOME again
    w.web_enc(EN.PRESETS, -10); run(0.1);
  }
  // (0.8.35) an in-key kit (HYPNO): the kick on each bar's chord root
  {
    w.web_test_kit(20); run(0.2);
    if (!w.web_playing()) press(B.PLAY);
    const seen = new Map();
    for (let n = 0; n < 4 && seen.size < 2; n++) {           // (a groove on one chord: GENERATE another)
      if (n) { w.web_buttons(1 << B.SEQ); run(1.3); w.web_buttons(0); run(4); w.web_test_kit(20); run(0.2); }
      for (let i = 0; i < 240; i++) { run(0.1); seen.set(w.web_chord_root(), w.web_kick_semi()); }
    }
    const off = (pc) => { const k = (((pc - 4) % 12) + 12) % 12; return k > 6 ? k - 12 : k; };
    const ok = [...seen].every(([pc, st]) => st === off(pc));
    check(`HYPNO: the kick on the chord's root (${[...seen].map(([pc, st]) => pc + ":" + st).join(" ")})`, ok && seen.size >= 2);
    press(B.PLAY); run(0.2);
  }
  // (0.8.36) a key plays one note: Overfall FM's, in the scale (Felucca's own keyboard silent)
  {
    press(B.HOME); w.web_enc(EN.PRESETS, -10); run(0.1);          // (a track of single notes picked: BASS or LEAD)
    for (let i = 0; i < 6; i++) {
      w.web_enc(EN.PRESETS, 1); run(0.2); press(B.FX);
      const v = w.web_da_page() === 1 ? w.web_da_view() : 0;
      press(B.HOME);
      if (v === 1 || v === 3) break;
    }
    stop();                                                  // (only the keys' notes)
    w.web_usb_host(1); run(0.2);
    while (w.web_midi_out_next()) {}
    let twice = 0;
    for (let k = 0; k < 27; k++) {
      w.web_keys(1 << k); run(0.1);
      let n = 0; for (let p; (p = w.web_midi_out_next()); ) if (((p >> 8) & 0xf0) === 0x90 && (p >>> 24)) n++;
      w.web_keys(0); run(0.1);
      while (w.web_midi_out_next()) {}
      twice += n !== 1;
    }
    check(`the keys: one note each (${twice} of 27 not)`, twice === 0);
  }
  // (1.0.2) MIDI clock: INT sends START, 24 clocks a beat, STOP; EXT follows START, the clocks (its tempo), STOP
  {
    w.web_usb_host(1);
    run(0.3); while (w.web_midi_out_next()) {}
    const o = { F8: 0, FA: 0, FC: 0 };
    const take = () => { for (let p; (p = w.web_midi_out_next()); ) { const st = (p >> 8) & 0xff; if (st === 0xf8) o.F8++; else if (st === 0xfa) o.FA++; else if (st === 0xfc) o.FC++; } };
    const rt = () => { take(); const r = { ...o }; o.F8 = o.FA = o.FC = 0; return r; };
    press(B.PLAY); take();
    for (let i = 0; i < 40; i++) { run(0.05); take(); }
    const bar = w.web_da_bar(), a = rt();
    press(B.PLAY); run(0.2);
    const b = rt();                                          // (bar n playing: 96 clocks a bar, n of them whole)
    check(`CLOCK INT: START, ${a.F8} clocks over bar ${bar}, STOP`, a.FA === 1 && a.F8 > bar * 96 && a.F8 <= (bar + 1) * 96 + 2 && b.FC === 1);
    w.web_clock_ext(1); run(0.1);
    w.web_midi(0xfa, 0, 0); run(0.02);
    // a clock every two renders of 512 frames (23.2 ms): 107.7 BPM
    for (let i = 0; i < 24 * 8; i++) { w.web_midi(0xf8, 0, 0); w.web_render(512); w.web_render(512); take(); }
    const c2 = rt();
    check(`CLOCK EXT: START and the clocks play it, at their tempo (${w.web_da_bpm()} BPM, bar ${w.web_da_bar()}), nothing sent out`,
          w.web_playing() && Math.abs(w.web_da_bpm() - 108) <= 2 && w.web_da_bar() === 1 && c2.F8 === 0 && c2.FA === 0);
    w.web_midi(0xfc, 0, 0); run(0.1);
    check("CLOCK EXT: STOP stops it", !w.web_playing());
    w.web_midi(0xfa, 0, 0); run(1.5);
    check("CLOCK EXT: START with no clock after it: waits, then (a second without) stopped", !w.web_playing() || w.web_da_bar() <= 0);
    w.web_clock_ext(0); run(0.1);
  }
  // (0.8.29) MIDI OUT's controllers: a host connects, each layer's volume, cutoff and pan on its channel
  while (w.web_midi_out_next()) {}
  w.web_usb_host(1); run(0.3);
  const cc = () => { const o = {}; for (let p; (p = w.web_midi_out_next()); ) if (((p >> 8) & 0xf0) === 0xb0) o[`${((p >> 8) & 15) + 1}:${(p >> 16) & 0xff}`] = p >>> 24; return o; };
  let c = cc();
  check("MIDI OUT: CC7 10 on 1 2 3 (74 where the sound has a cutoff), CC7 on 10, as a host connects",
        [1, 2, 3].every((ch) => c[`${ch}:7`] === 88 && c[`${ch}:10`] !== undefined) &&
        [1, 2, 3].some((ch) => c[`${ch}:74`] !== undefined) && c["10:7"] === 88 && c["10:74"] === undefined);
  run(0.5);
  check("MIDI OUT: nothing changed, nothing sent", Object.keys(cc()).length === 0);
  press(B.HOME); press(B.GLO); run(0.1);                     // the MIXER: the first track (DRUMS), its volume down
  w.web_enc(EN.PRESETS, -10); run(0.1);
  while (w.web_midi_out_next()) {}
  w.web_enc(EN.K1, -10); run(0.2);
  c = cc();
  check(`MIDI OUT: DRUMS' volume turned, CC7 on 10 only (${JSON.stringify(c)})`, c["10:7"] !== undefined && Object.keys(c).filter((k) => k.endsWith(":7")).length === 1);
}

console.log(fails ? `overfall-fm emu: ${fails} FAILED` : "overfall-fm emu: all passed");
process.exit(fails ? 1 : 0);
