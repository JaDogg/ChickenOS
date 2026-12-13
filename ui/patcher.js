/* Apply a chicken-os patch.recipe.json to a stock SmplTrek .bin.
 * Node: const {patchBytes} = require("./patcher.js")
 * Browser: the functions are attached to window.
 */
const T = new Uint32Array(256);
for (let n = 0; n < 256; n++) {
  let c = n;
  for (let k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
  T[n] = c >>> 0;
}

function crc32(buf, seed = 0) {
  let c = (~seed) >>> 0;
  for (let i = 0; i < buf.length; i++) c = T[(c ^ buf[i]) & 255] ^ (c >>> 8);
  return (~c) >>> 0;
}

function rd32(data, off) {
  return (data[off] | (data[off + 1] << 8) | (data[off + 2] << 16) | (data[off + 3] << 24)) >>> 0;
}

function wr32(data, off, value) {
  data[off] = value & 255;
  data[off + 1] = (value >>> 8) & 255;
  data[off + 2] = (value >>> 16) & 255;
  data[off + 3] = (value >>> 24) & 255;
}

const SEEDS = { cmtd: 0x6D2DCD30, mmtd: 0x1FC67D2F };

function imageCrc(data, off, size, seed) {
  let c = crc32(data.subarray(off, off + 8), seed);
  c = crc32(new Uint8Array(4), c);
  return crc32(data.subarray(off + 12, off + size), c);
}

function reseal(out) {
  const sysOff = 0x30;
  const sysSize = rd32(out, sysOff + 4);
  wr32(out, sysOff + 8, imageCrc(out, sysOff, sysSize, SEEDS.mmtd));
  wr32(out, 8, imageCrc(out, 0, out.length, SEEDS.cmtd));
}

function fromHex(hex) {
  const out = new Uint8Array(hex.length / 2);
  for (let i = 0; i < out.length; i++) out[i] = parseInt(hex.substr(i * 2, 2), 16);
  return out;
}

function toHex(buf) {
  return [...buf].map((b) => b.toString(16).padStart(2, "0")).join("");
}

async function sha256(buf) {
  const hash = await crypto.subtle.digest("SHA-256", buf);
  return toHex(new Uint8Array(hash));
}

async function patchBytes(stock, recipe) {
  const hash = await sha256(stock);
  if (hash !== recipe.source.sha256) throw new Error("not stock 3.2.174");
  const extra = fromHex(recipe.append.new_hex);
  const out = new Uint8Array(stock.length + extra.length);
  out.set(stock);
  out.set(extra, stock.length);
  for (const edit of recipe.replacements) {
    const old = fromHex(edit.old_hex);
    const neu = fromHex(edit.new_hex);
    const slice = out.subarray(edit.offset, edit.offset + old.length);
    if (toHex(slice) !== edit.old_hex) throw new Error("site changed at " + edit.offset);
    out.set(neu, edit.offset);
  }
  reseal(out);
  const got = await sha256(out);
  if (got !== recipe.output.sha256) throw new Error("output mismatch " + got);
  return out;
}

const api = { patchBytes, reseal, sha256 };
if (typeof module !== "undefined") module.exports = api;
if (typeof window !== "undefined") window.ChickenPatcher = api;
