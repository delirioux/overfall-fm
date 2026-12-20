// Overfall FM: the installer page's handshake (web/fm1ota.js) against the firmware's own answer, new and old builds
import { execFileSync } from "node:child_process";
import { Updater } from "../web/fm1ota.js";
const [, , NEW, OLD] = process.argv;
let fails = 0;
const check = (ok, what) => { if (!ok) { fails++; console.log("FAIL " + what); } };
const hex = (b) => [...b].map((x) => x.toString(16).padStart(2, "0")).join("");
const ask = (exe, b) => execFileSync(exe, [hex(b)]).toString().trim();
const un7 = (b) => { const o = []; let a = 0, n = 0; for (const x of b) { a |= x << n; n += 7; if (n >= 8) { o.push(a & 255); a >>= 8; n -= 8; } } return o; };
const text = (h) => String.fromCharCode(...un7(Buffer.from(h, "hex").subarray(1, -1)).slice(6, 33)).replace(/\0+$/, "");
async function page(exe) {
  const input = { name: "FM-1", state: "connected", open: async () => {} };
  const output = { name: "FM-1", state: "connected", open: async () => {},
    send: (b) => { const r = ask(exe, b); if (r) setTimeout(() => input.onmidimessage && input.onmidimessage({ data: Buffer.from(r, "hex") }), 1); } };
  const d = await new Updater({ inputs: new Map([["i", input]]), outputs: new Map([["o", output]]) }).find();
  return d && d.id.text;
}
const plain = text(ask(NEW, [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7]));   // M-VAVE's question
check(/^[^_\t\r\n]+_[0-9]{1,3}$/.test(plain), `M-UPGRADE 3.11 takes ${plain}`);
check(await page(NEW) === "FM-1_47683735", "the page: the whole identity of this build");
check(await page(OLD) === "FM-1_47683735", "the page: a build before this (the whole one at once)");
check(await page(OLD + "_stock") === "FM-1_016", "the page: the official V16, which knows the plain question only");
console.log(fails ? `sa_ota_id: ${fails} failed` : `sa_ota_id: all passed (${plain})`);
process.exit(fails ? 1 : 0);
