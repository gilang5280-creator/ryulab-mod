// What a Workshop theme may hold, and the check each kind of file gets before it's listed (Kerosene 0.13.5).
// kws (tools/workshop/kws.mjs) uses this module; the website's src/lib/workshop/theme-files.ts is the same code in
// TypeScript, and src/workshop.cpp keeps the same kinds and sizes. Change the three together.
//
//   .ini              64 KB    text
//   .png .jpg .gif    8 MB     at most 4096 x 4096; a PNG's chunks and image data, a JPEG's segments, a GIF's
//                              frames (at most 120) walked to the end
//   .ttf .otf         4 MB     a font's table directory (head, cmap, name, and glyf or CFF), every table inside the file
//   .wav .mp3         1 MB     at most 5 seconds: a WAV's format and data chunks, an MP3's frames walked to the end
import zlib from 'node:zlib';

export const THEME_FILE_MAX = {
  '.ini': 64 << 10, '.png': 8 << 20, '.jpg': 8 << 20, '.jpeg': 8 << 20, '.gif': 8 << 20,
  '.ttf': 4 << 20, '.otf': 4 << 20, '.wav': 1 << 20, '.mp3': 1 << 20,
};
export const THEME_EXT = Object.keys(THEME_FILE_MAX);
const MAX_SIDE = 4096, MAX_FRAMES = 120, MAX_SECONDS = 5.05;

const ext = (name) => { const m = /\.[^./]+$/.exec(name); return m ? m[0].toLowerCase() : ''; };

/** '' when a theme may hold this file as it is, else why not. */
export function themeFileProblem(name, buf) {
  const e = ext(name);
  if (!(e in THEME_FILE_MAX)) return `a theme holds only ${THEME_EXT.join(', ')} files`;
  if (buf.length > THEME_FILE_MAX[e]) return `${(buf.length / 1048576).toFixed(1)} MB: a theme's ${e} file may be ${THEME_FILE_MAX[e] >> 10} KB at most`;
  try {
    switch (e) {
      case '.ini': return buf.includes(0) ? 'not a text file' : '';
      case '.png': return png(buf);
      case '.jpg': case '.jpeg': return jpeg(buf);
      case '.gif': return gif(buf);
      case '.ttf': case '.otf': return font(buf);
      case '.wav': return wav(buf);
      case '.mp3': return mp3(buf);
    }
  } catch { return `a damaged ${e} file`; }
  return '';
}

const side = (w, h, what) => (!w || !h ? `${what} without a size` : w > MAX_SIDE || h > MAX_SIDE ? `${w}x${h}: a picture may be ${MAX_SIDE}x${MAX_SIDE} at most` : '');

let CRC;
function crc32(b) {
  if (!CRC) { CRC = new Int32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; CRC[n] = c; } }
  let c = -1;
  for (let i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 0xff] ^ (c >>> 8);
  return (c ^ -1) >>> 0;
}

function png(b) {
  if (b.length < 33 || b.readUInt32BE(0) !== 0x89504e47 || b.readUInt32BE(4) !== 0x0d0a1a0a) return "isn't a PNG";
  let off = 8, w = 0, h = 0, end = false;
  const idat = [];
  while (off + 12 <= b.length) {
    const len = b.readUInt32BE(off), type = b.toString('latin1', off + 4, off + 8);
    if (off + 12 + len > b.length) return 'a PNG chunk runs past the end';
    if (crc32(b.subarray(off + 4, off + 8 + len)) !== b.readUInt32BE(off + 8 + len)) return 'a PNG chunk is damaged (CRC)';
    const d = b.subarray(off + 8, off + 8 + len);
    if (type === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); }
    if (type === 'IDAT') idat.push(d);
    off += 12 + len;
    if (type === 'IEND') { end = true; break; }
  }
  if (!end || !idat.length) return 'an incomplete PNG';
  const s = side(w, h, 'a PNG');
  if (s) return s;
  try { zlib.inflateSync(Buffer.concat(idat), { maxOutputLength: (4 * 2 * w + 1) * h + 1024 }); } catch { return "its image data doesn't decompress"; }
  return '';
}

function jpeg(b) {
  if (b.length < 4 || b[0] !== 0xff || b[1] !== 0xd8) return "isn't a JPEG";
  let p = 2, w = 0, h = 0, scan = false;
  while (p + 4 <= b.length) {
    if (b[p] !== 0xff) return 'a JPEG segment is damaged';
    let m = b[p + 1];
    while (m === 0xff && p + 2 < b.length) { p++; m = b[p + 1]; }
    if (m === 0xd9) break;
    const len = b.readUInt16BE(p + 2);
    if (len < 2 || p + 2 + len > b.length) return 'a JPEG segment runs past the end';
    if (m >= 0xc0 && m <= 0xcf && m !== 0xc4 && m !== 0xc8 && m !== 0xcc) { h = b.readUInt16BE(p + 5); w = b.readUInt16BE(p + 7); }
    if (m === 0xda) { scan = true; break; }  // the image data follows: its size is the rest of the file
    p += 2 + len;
  }
  if (!scan) return 'a JPEG without image data';
  return side(w, h, 'a JPEG');
}

function gif(b) {
  const sig = b.toString('latin1', 0, 6);
  if (b.length < 14 || (sig !== 'GIF87a' && sig !== 'GIF89a')) return "isn't a GIF";
  const w = b.readUInt16LE(6), h = b.readUInt16LE(8);
  const s = side(w, h, 'a GIF');
  if (s) return s;
  let p = 13;
  if (b[10] & 0x80) p += 3 * (1 << ((b[10] & 7) + 1));
  const skipBlocks = () => { while (p < b.length) { const n = b[p++]; if (n === 0) return true; p += n; } return false; };
  let frames = 0, trailer = false;
  while (p < b.length) {
    const t = b[p++];
    if (t === 0x3b) { trailer = true; break; }
    if (t === 0x21) { p++; if (!skipBlocks()) return 'a GIF block runs past the end'; continue; }
    if (t !== 0x2c) return 'a GIF block of an unknown kind';
    if (p + 9 > b.length) return 'a GIF frame runs past the end';
    const flags = b[p + 8];
    p += 9;
    if (flags & 0x80) p += 3 * (1 << ((flags & 7) + 1));
    const code = b[p++];
    if (!(code >= 2 && code <= 11)) return 'a GIF frame is damaged';
    if (!skipBlocks()) return 'a GIF frame runs past the end';
    if (++frames > MAX_FRAMES) return `more than ${MAX_FRAMES} frames`;
  }
  if (!frames) return 'a GIF without a picture';
  if (!trailer && p < b.length) return 'a GIF is damaged';
  return '';
}

function font(b) {
  const tag = b.toString('latin1', 0, 4);
  if (tag === 'ttcf') {
    const n = b.readUInt32BE(8);
    if (!n || n > 64 || 12 + 4 * n > b.length) return 'a font collection is damaged';
    for (let i = 0; i < n; i++) { const why = sfnt(b, b.readUInt32BE(12 + 4 * i)); if (why) return why; }
    return '';
  }
  return sfnt(b, 0);
}
function sfnt(b, at) {
  if (at + 12 > b.length) return "isn't a font";
  const v = b.readUInt32BE(at), tag = b.toString('latin1', at, at + 4);
  if (v !== 0x00010000 && tag !== 'OTTO' && tag !== 'true') return "isn't a TrueType or OpenType font";
  const n = b.readUInt16BE(at + 4);
  if (!n || n > 64 || at + 12 + 16 * n > b.length) return 'its table directory is damaged';
  const have = new Set();
  for (let i = 0; i < n; i++) {
    const r = at + 12 + 16 * i, t = b.toString('latin1', r, r + 4), off = b.readUInt32BE(r + 8), len = b.readUInt32BE(r + 12);
    if (off + len > b.length) return `its ${t.trim()} table runs past the end`;
    have.add(t);
  }
  for (const t of ['head', 'cmap', 'name']) if (!have.has(t)) return `a font without its ${t} table`;
  if (!have.has('glyf') && !have.has('CFF ') && !have.has('CFF2')) return 'a font without its glyphs';
  return '';
}

function wav(b) {
  if (b.length < 44 || b.toString('latin1', 0, 4) !== 'RIFF' || b.toString('latin1', 8, 12) !== 'WAVE') return "isn't a WAV";
  let p = 12, rate = 0, align = 0, data = -1;
  while (p + 8 <= b.length) {
    const id = b.toString('latin1', p, p + 4), len = b.readUInt32LE(p + 4);
    if (id === 'fmt ') {
      const fmt = b.readUInt16LE(p + 8), ch = b.readUInt16LE(p + 10), sr = b.readUInt32LE(p + 12);
      align = b.readUInt16LE(p + 20);
      if (![1, 3, 0xfffe].includes(fmt)) return 'a WAV that isn\'t plain PCM (save it as 16-bit PCM)';
      if (!ch || ch > 8 || sr < 8000 || sr > 192000 || !align) return 'a WAV with a format it can\'t play';
      rate = sr * align;
    }
    if (id === 'data') { data = Math.min(len, b.length - p - 8); break; }
    p += 8 + len + (len & 1);
  }
  if (!rate || data < 0) return 'a WAV without its format or its sound';
  const secs = data / rate;
  return secs > MAX_SECONDS ? `${secs.toFixed(1)} seconds: a theme's sound may be ${Math.floor(MAX_SECONDS)} at most` : '';
}

function mp3(b) {
  let p = 0;
  if (b.toString('latin1', 0, 3) === 'ID3' && b.length > 10) p = 10 + ((b[6] & 0x7f) << 21 | (b[7] & 0x7f) << 14 | (b[8] & 0x7f) << 7 | (b[9] & 0x7f));
  const RATES = { 3: [44100, 48000, 32000], 2: [22050, 24000, 16000], 0: [11025, 12000, 8000] };
  const BR1 = [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320];   // MPEG-1 layer III
  const BR2 = [0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160];       // MPEG-2 / 2.5 layer III
  let frames = 0, secs = 0;
  while (p + 4 <= b.length) {
    if (b[p] !== 0xff || (b[p + 1] & 0xe0) !== 0xe0) {
      if (frames && (b.toString('latin1', p, p + 3) === 'TAG' || b.length - p < 2048)) break;  // an ID3v1 tag or padding at the end
      return frames ? 'an MP3 frame is damaged' : "isn't an MP3";
    }
    const ver = (b[p + 1] >> 3) & 3, layer = (b[p + 1] >> 1) & 3, bri = b[p + 2] >> 4, sri = (b[p + 2] >> 2) & 3, pad = (b[p + 2] >> 1) & 1;
    if (ver === 1 || layer !== 1 || bri === 0 || bri === 15 || sri === 3) return frames ? 'an MP3 frame is damaged' : 'an MP3 that isn\'t MPEG layer III';
    const sr = RATES[ver][sri], kbps = (ver === 3 ? BR1 : BR2)[bri], samples = ver === 3 ? 1152 : 576;
    const len = Math.floor((samples / 8) * kbps * 1000 / sr) + pad;
    if (len < 4) return 'an MP3 frame is damaged';
    p += len;
    frames++;
    secs += samples / sr;
  }
  if (!frames) return "isn't an MP3";
  return secs > MAX_SECONDS ? `${secs.toFixed(1)} seconds: a theme's sound may be ${Math.floor(MAX_SECONDS)} at most` : '';
}

// ---- Reading a zip (kws inspect): every entry's name and bytes, with size limits ---------------------------------------
export function readZip(buf, maxEntry = 16 << 20) {
  let eocd = -1;
  for (let i = buf.length - 22; i >= Math.max(0, buf.length - 65557); i--) if (buf.readUInt32LE(i) === 0x06054b50) { eocd = i; break; }
  if (eocd < 0) throw new Error("isn't a zip");
  const count = buf.readUInt16LE(eocd + 10);
  let p = buf.readUInt32LE(eocd + 16);
  const out = [];
  for (let n = 0; n < count; n++) {
    if (p + 46 > buf.length || buf.readUInt32LE(p) !== 0x02014b50) throw new Error("the zip's directory is damaged");
    const method = buf.readUInt16LE(p + 10), csize = buf.readUInt32LE(p + 20), usize = buf.readUInt32LE(p + 24);
    const nlen = buf.readUInt16LE(p + 28), elen = buf.readUInt16LE(p + 30), clen = buf.readUInt16LE(p + 32), local = buf.readUInt32LE(p + 42);
    const name = buf.toString('utf8', p + 46, p + 46 + nlen).replace(/\\/g, '/');
    p += 46 + nlen + elen + clen;
    if (name.endsWith('/')) continue;
    if (usize > maxEntry) throw new Error(`${name} is too big`);
    if (local + 30 > buf.length || buf.readUInt32LE(local) !== 0x04034b50) throw new Error(`${name}: damaged in the zip`);
    const start = local + 30 + buf.readUInt16LE(local + 26) + buf.readUInt16LE(local + 28);
    const raw = buf.subarray(start, start + csize);
    const data = method === 0 ? Buffer.from(raw) : method === 8 ? zlib.inflateRawSync(raw, { maxOutputLength: maxEntry }) : null;
    if (!data) throw new Error(`${name}: a compression the Workshop can't read`);
    out.push({ name, data });
  }
  return out;
}
