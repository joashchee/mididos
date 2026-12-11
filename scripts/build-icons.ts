// Draws the app icon, original art: a 5-pin MIDI socket with a DOS prompt in it. Writes into host/apple/icon:
//   mididos.icns           macOS, a rounded tile with the usual margin, 16 to 1024 pixels
//   mididos-macos-1024.png the same at full size
//   mididos-ios-1024.png   iOS and iPadOS: square, no transparency (the system rounds it)
// Run with `node scripts/build-icons.ts`. No dependencies: the PNG and ICNS files are encoded by hand.
import { mkdirSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';

type RGB = [number, number, number];
const TILE_TOP: RGB = [0x26, 0x2c, 0x4a];
const TILE_BOTTOM: RGB = [0x10, 0x12, 0x20];
const RING: RGB = [0xe8, 0xe4, 0xd8];
const FACE: RGB = [0x07, 0x08, 0x0e];
const PIN: RGB = [0xff, 0xb0, 0x2e];
const PROMPT: RGB = [0x5c, 0xf0, 0x7a];

// Shapes are signed distances (negative inside) in a 1024 by 1024 design space.
type Shape = (x: number, y: number) => number;
const circle = (cx: number, cy: number, r: number): Shape => (x, y) => Math.hypot(x - cx, y - cy) - r;
const roundRect = (cx: number, cy: number, hw: number, hh: number, r: number): Shape => (x, y) => {
  const dx = Math.abs(x - cx) - hw + r, dy = Math.abs(y - cy) - hh + r;
  return Math.hypot(Math.max(dx, 0), Math.max(dy, 0)) + Math.min(Math.max(dx, dy), 0) - r;
};
const line = (ax: number, ay: number, bx: number, by: number, width: number): Shape => (x, y) => {
  const dx = bx - ax, dy = by - ay;
  const t = Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)));
  return Math.hypot(x - ax - t * dx, y - ay - t * dy) - width / 2;
};

const SOCKET: [Shape, RGB][] = [
  [circle(512, 512, 382), RING],
  [circle(512, 512, 322), FACE],
  // the key notch at the bottom of the socket
  [roundRect(512, 826, 54, 46, 20), RING],
  // five pins on the upper half, 45 degrees apart
  ...[180, 225, 270, 315, 360].map((deg): [Shape, RGB] => {
    const a = (deg * Math.PI) / 180;
    return [circle(512 + 218 * Math.cos(a), 500 + 218 * Math.sin(a), 48), PIN];
  }),
  // >_
  [line(384, 560, 480, 636, 52), PROMPT],
  [line(480, 636, 384, 712, 52), PROMPT],
  [line(534, 712, 650, 712, 52), PROMPT],
];

// macOS: Apple's icon grid, an 824 tile in a 1024 canvas. iOS: the tile is the whole canvas.
function render(size: number, platform: 'macos' | 'ios'): Buffer {
  const mac = platform === 'macos';
  const tile = mac ? roundRect(512, 512, 412, 412, 185) : null;
  const tileHalf = mac ? 412 : 512;
  const artScale = mac ? 824 / 1024 : 1;
  const channels = mac ? 4 : 3;
  const unit = 1024 / size; // design units in one pixel
  const cover = (d: number) => Math.max(0, Math.min(1, 0.5 - d / unit));
  const rows: Buffer[] = [];
  for (let py = 0; py < size; py++) {
    const row = Buffer.alloc(1 + size * channels);
    for (let px = 0; px < size; px++) {
      const x = (px + 0.5) * unit, y = (py + 0.5) * unit;
      const down = Math.max(0, Math.min(1, (y - (512 - tileHalf)) / (tileHalf * 2)));
      const c = TILE_TOP.map((v, i) => v + (TILE_BOTTOM[i] - v) * down);
      const ax = 512 + (x - 512) / artScale, ay = 512 + (y - 512) / artScale;
      for (const [shape, colour] of SOCKET) {
        const k = cover(shape(ax, ay) * artScale);
        if (k > 0) for (let i = 0; i < 3; i++) c[i] += (colour[i] - c[i]) * k;
      }
      row.set(c.map(Math.round), 1 + px * channels);
      if (tile) row[1 + px * channels + 3] = Math.round(cover(tile(x, y)) * 255);
    }
    rows.push(row);
  }
  return png(size, channels, Buffer.concat(rows));
}

const CRC = Array.from({ length: 256 }, (_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
function crc32(b: Buffer): number {
  let c = 0xffffffff;
  for (const v of b) c = CRC[(c ^ v) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
const u32 = (n: number) => {
  const b = Buffer.alloc(4);
  b.writeUInt32BE(n);
  return b;
};

function png(size: number, channels: number, pixels: Buffer): Buffer {
  const chunk = (type: string, data: Buffer) => {
    const body = Buffer.concat([Buffer.from(type), data]);
    return Buffer.concat([u32(data.length), body, u32(crc32(body))]);
  };
  const header = Buffer.concat([u32(size), u32(size), Buffer.from([8, channels === 4 ? 6 : 2, 0, 0, 0])]);
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', header),
    chunk('IDAT', deflateSync(pixels, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

// An ICNS file is a list of PNGs, each under the type that names its size.
const ICNS: [string, number][] = [
  ['icp4', 16], ['icp5', 32], ['ic11', 32], ['ic12', 64], ['ic07', 128],
  ['ic13', 256], ['ic08', 256], ['ic14', 512], ['ic09', 512], ['ic10', 1024],
];
const entries = Buffer.concat(ICNS.map(([type, size]) => {
  const data = render(size, 'macos');
  return Buffer.concat([Buffer.from(type), u32(data.length + 8), data]);
}));

const out = new URL('../host/apple/icon/', import.meta.url);
mkdirSync(out, { recursive: true });
writeFileSync(new URL('mididos.icns', out), Buffer.concat([Buffer.from('icns'), u32(entries.length + 8), entries]));
writeFileSync(new URL('mididos-macos-1024.png', out), render(1024, 'macos'));
writeFileSync(new URL('mididos-ios-1024.png', out), render(1024, 'ios'));
console.log('wrote host/apple/icon/');
