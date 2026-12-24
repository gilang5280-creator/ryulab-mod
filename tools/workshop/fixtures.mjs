// Test fixtures for the Workshop tool and the simulator: PNG files and minimal 64-bit DLLs made from scratch.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

// ---- fixtures ----------------------------------------------------------------------------------------------------
export function png(w, h, rgb) {
  const crcT = (() => { const t = []; for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; } return t; })();
  const crc = (b) => { let c = 0xffffffff; for (const x of b) c = crcT[(c ^ x) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
  const chunk = (type, data) => { const l = Buffer.alloc(4); l.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type, 'latin1'), data]); const c = Buffer.alloc(4); c.writeUInt32BE(crc(td)); return Buffer.concat([l, td, c]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) raw.set(rgb, y * (w * 3 + 1) + 1 + x * 3);
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}
// A minimal 64-bit DLL: one section holding an export table (and the manifest, and KEROSENE_ADDON_REQUIRES's lines,
// when given), imports optional.
export function dll({ exports = ['kerosene_addon_info', 'kerosene_addon_init'], manifest = null, requires = null, imports = [], sectionName = '.text' } = {}) {
  const sec = Buffer.alloc(0x1000);
  const VA = 0x1000;
  let p = 40;  // after the export directory
  const names = [...exports, ...(manifest ? ['kerosene_addon_manifest'] : []), ...(requires ? ['kerosene_addon_requires'] : [])].sort();
  const funcs = p; p += 4 * names.length;
  const nameArr = p; p += 4 * names.length;
  const ords = p; p += 2 * names.length;
  const strOff = [];
  for (const n of names) { strOff.push(p); sec.write(n + '\0', p, 'latin1'); p += n.length + 1; }
  p = (p + 15) & ~15;
  let manOff = 0;
  if (manifest) {
    manOff = p;
    sec.writeUInt32LE(0x314d414b, p); sec.writeUInt32LE(212, p + 4); sec.writeUInt32LE(1, p + 8); sec.writeUInt32LE(manifest.api ?? 3, p + 12);
    sec.write(manifest.id, p + 16, 'utf8'); sec.write(manifest.name || '', p + 81, 'utf8'); sec.write(manifest.version, p + 178, 'utf8');
    p += 212;
  }
  let reqOff = 0;
  if (requires) {  // rows of 128 bytes, then an empty one
    reqOff = p;
    requires.forEach((l, i) => sec.write(l, p + i * 128, 'utf8'));
    p += 128 * (requires.length + 1);
  }
  sec.writeUInt32LE(names.length, 20); sec.writeUInt32LE(names.length, 24);
  sec.writeUInt32LE(VA + funcs, 28); sec.writeUInt32LE(VA + nameArr, 32); sec.writeUInt32LE(VA + ords, 36);
  names.forEach((n, i) => {
    sec.writeUInt32LE(n === 'kerosene_addon_manifest' ? VA + manOff : n === 'kerosene_addon_requires' ? VA + reqOff : VA + 0x800 + i * 16, funcs + i * 4);
    sec.writeUInt32LE(VA + strOff[i], nameArr + i * 4);
    sec.writeUInt16LE(i, ords + i * 2);
  });
  let impRva = 0;
  if (imports.length) {
    p = (p + 15) & ~15;
    impRva = VA + p;
    const desc = p; p += 20 * (imports.length + 1);
    imports.forEach((imp, i) => {
      const thunk = p; p += 8 * (imp.fns.length + 1);
      imp.fns.forEach((f, k) => { const hn = p; sec.write('\0\0' + f + '\0', hn, 'latin1'); p += f.length + 3; sec.writeUInt32LE(VA + hn, thunk + k * 8); });
      const dn = p; sec.write(imp.dll + '\0', dn, 'latin1'); p += imp.dll.length + 1;
      sec.writeUInt32LE(VA + thunk, desc + i * 20); sec.writeUInt32LE(VA + dn, desc + i * 20 + 12); sec.writeUInt32LE(VA + thunk, desc + i * 20 + 16);
    });
  }
  const h = Buffer.alloc(0x200);
  h.writeUInt16LE(0x5a4d, 0); h.writeUInt32LE(0x40, 0x3c); h.writeUInt32LE(0x4550, 0x40);
  h.writeUInt16LE(0x8664, 0x44); h.writeUInt16LE(1, 0x46); h.writeUInt16LE(240, 0x54); h.writeUInt16LE(0x2022, 0x56);
  const opt = 0x58;
  h.writeUInt16LE(0x20b, opt); h.writeUInt32LE(16, opt + 108);
  h.writeUInt32LE(VA, opt + 112); h.writeUInt32LE(40, opt + 116);
  if (impRva) { h.writeUInt32LE(impRva, opt + 120); h.writeUInt32LE(20 * (imports.length + 1), opt + 124); }
  const s = opt + 240;
  h.write(sectionName, s, 'latin1'); h.writeUInt32LE(0x1000, s + 8); h.writeUInt32LE(VA, s + 12); h.writeUInt32LE(0x1000, s + 16);
  h.writeUInt32LE(0x200, s + 20); h.writeUInt32LE(0x60000020, s + 36);
  return Buffer.concat([h, sec]);
}
export function folder(dir, files) {
  fs.rmSync(dir, { recursive: true, force: true });
  for (const [rel, data] of Object.entries(files)) {
    const p = path.join(dir, rel);
    fs.mkdirSync(path.dirname(p), { recursive: true });
    fs.writeFileSync(p, typeof data === 'string' ? data : data);
  }
  return dir;
}


// 0.13.5: a theme's other files, small but real enough for themefiles.mjs's checks.
/** A 16-bit mono PCM WAV of `seconds` of silence at 8 kHz. */
export function wav(seconds = 0.2) {
  const rate = 8000, n = Math.round(rate * seconds) * 2, b = Buffer.alloc(44 + n);
  b.write('RIFF', 0, 'latin1'); b.writeUInt32LE(36 + n, 4); b.write('WAVE', 8, 'latin1');
  b.write('fmt ', 12, 'latin1'); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(1, 22);
  b.writeUInt32LE(rate, 24); b.writeUInt32LE(rate * 2, 28); b.writeUInt16LE(2, 32); b.writeUInt16LE(16, 34);
  b.write('data', 36, 'latin1'); b.writeUInt32LE(n, 40);
  return b;
}
/** An MPEG-1 layer III file of `frames` silent frames (128 kbps, 44.1 kHz: 26 ms each). */
export function mp3(frames = 10) {
  const one = Buffer.alloc(417);
  one[0] = 0xff; one[1] = 0xfb; one[2] = 0x90; one[3] = 0x00;
  return Buffer.concat(Array.from({ length: frames }, () => one));
}
/** A w x h GIF of `frames` frames (each one a single-colour picture). */
export function gif(frames = 1, w = 4, h = 4) {
  const parts = [Buffer.from('GIF89a', 'latin1'), Buffer.from([w & 255, w >> 8, h & 255, h >> 8, 0x80, 0, 0]), Buffer.from([0, 0, 0, 255, 255, 255])];
  parts.push(Buffer.from([0x21, 0xff, 11, ...Buffer.from('NETSCAPE2.0', 'latin1'), 3, 1, 0, 0, 0]));
  for (let i = 0; i < frames; i++) {
    parts.push(Buffer.from([0x21, 0xf9, 4, 0, 10, 0, 0, 0]));
    parts.push(Buffer.from([0x2c, 0, 0, 0, 0, w & 255, w >> 8, h & 255, h >> 8, 0]));
    parts.push(Buffer.from([2, 2, 0x4c, 0x01, 0]));  // LZW: clear, the colour, end
  }
  parts.push(Buffer.from([0x3b]));
  return Buffer.concat(parts);
}
/** A TrueType file with a table directory (head, cmap, name, glyf), its tables empty but inside the file. */
export function ttf() {
  const tags = ['cmap', 'glyf', 'head', 'name'], dir = 12 + 16 * tags.length, b = Buffer.alloc(dir + 16 * tags.length);
  b.writeUInt32BE(0x00010000, 0); b.writeUInt16BE(tags.length, 4);
  tags.forEach((t, i) => { const r = 12 + 16 * i; b.write(t, r, 'latin1'); b.writeUInt32BE(dir + 16 * i, r + 8); b.writeUInt32BE(16, r + 12); });
  return b;
}
/** A zip (stored, no compression) of { 'name': Buffer | string }. */
export function zip(files) {
  const crcT = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
  const crc = (d) => { let c = -1; for (const x of d) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
  const locals = [], central = [];
  let at = 0;
  for (const [name, v] of Object.entries(files)) {
    const data = Buffer.isBuffer(v) ? v : Buffer.from(v), n = Buffer.from(name), c = crc(data);
    const l = Buffer.alloc(30); l.writeUInt32LE(0x04034b50, 0); l.writeUInt16LE(20, 4); l.writeUInt32LE(c, 14); l.writeUInt32LE(data.length, 18);
    l.writeUInt32LE(data.length, 22); l.writeUInt16LE(n.length, 26);
    const e = Buffer.alloc(46); e.writeUInt32LE(0x02014b50, 0); e.writeUInt16LE(20, 4); e.writeUInt16LE(20, 6); e.writeUInt32LE(c, 16);
    e.writeUInt32LE(data.length, 20); e.writeUInt32LE(data.length, 24); e.writeUInt16LE(n.length, 28); e.writeUInt32LE(at, 42);
    locals.push(l, n, data); central.push(e, n);
    at += 30 + n.length + data.length;
  }
  const cd = Buffer.concat(central), end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50, 0); end.writeUInt16LE(central.length / 2, 8); end.writeUInt16LE(central.length / 2, 10);
  end.writeUInt32LE(cd.length, 12); end.writeUInt32LE(at, 16);
  return Buffer.concat([...locals, cd, end]);
}
