// Invented block landscapes for tests and screenshots, drawn at 320x180 and scaled without smoothing.
import { crc32, deflateSync } from 'node:zlib';

const W = 320, H = 180;
const biomes = [
  { sky: [[104, 160, 226], [186, 215, 240]], sun: [255, 246, 208], top: [106, 160, 62], soil: [121, 85, 58], rock: [118, 118, 120], tree: 'oak', leaf: [62, 116, 40], trees: .16, water: true },
  { sky: [[74, 122, 176], [170, 196, 206]], sun: [255, 250, 230], top: [78, 122, 66], soil: [104, 78, 54], rock: [104, 108, 112], tree: 'spruce', leaf: [38, 76, 54], trees: .34, water: false },
  { sky: [[122, 178, 224], [238, 222, 178]], sun: [255, 250, 222], top: [222, 206, 150], soil: [212, 194, 138], rock: [196, 172, 116], tree: 'cactus', leaf: [74, 128, 52], trees: .1, water: false },
  { sky: [[66, 60, 116], [244, 150, 96]], sun: [255, 214, 140], top: [186, 92, 44], soil: [152, 74, 42], rock: [122, 58, 40], tree: 'none', leaf: [0, 0, 0], trees: 0, water: true },
  { sky: [[150, 184, 214], [226, 236, 244]], sun: [255, 255, 246], top: [240, 246, 250], soil: [126, 102, 84], rock: [128, 132, 140], tree: 'spruce', leaf: [54, 92, 78], trees: .2, water: true },
  { sky: [[52, 12, 16], [142, 40, 26]], sun: null, top: [128, 34, 36], soil: [102, 42, 42], rock: [82, 32, 34], tree: 'spruce', leaf: [152, 24, 26], trees: .16, water: 'lava' },
  { sky: [[16, 18, 38], [46, 58, 98]], sun: [232, 236, 246], top: [56, 92, 62], soil: [66, 52, 48], rock: [64, 66, 78], tree: 'oak', leaf: [34, 66, 48], trees: .22, water: true },
  { sky: [[132, 178, 226], [248, 214, 226]], sun: [255, 250, 240], top: [120, 172, 78], soil: [122, 88, 64], rock: [124, 124, 130], tree: 'oak', leaf: [236, 160, 194], trees: .26, water: true },
  { sky: [[20, 14, 30], [54, 38, 74]], sun: null, top: [222, 222, 166], soil: [212, 212, 156], rock: [196, 196, 142], tree: 'pillar', leaf: [70, 40, 92], trees: .08, water: false },
  { sky: [[84, 158, 206], [176, 226, 226]], sun: [255, 252, 224], top: [86, 158, 50], soil: [116, 82, 54], rock: [110, 112, 112], tree: 'oak', leaf: [40, 124, 34], trees: .42, water: true },
];
const mix = (a, b, k) => a.map((value, i) => value + (b[i] - value) * k);

function random(seed) {
  let state = seed * 2654435761 >>> 0;
  return () => {
    state = state + 0x6D2B79F5 >>> 0;
    let t = Math.imul(state ^ state >>> 15, 1 | state);
    t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t;
    return ((t ^ t >>> 14) >>> 0) / 4294967296;
  };
}
function draw(seed) {
  const biome = biomes[seed % biomes.length], next = random(seed + 11), pixels = new Uint8Array(W * H * 3);
  const set = (x, y, color, shade = 1) => {
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    for (let i = 0; i < 3; i++) pixels[(y * W + x) * 3 + i] = Math.max(0, Math.min(255, color[i] * shade));
  };
  const grain = Array.from({ length: 64 * 64 }, () => .9 + next() * .2);
  const fill = (x0, y0, w, h, color, grainy = true) => {
    for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) set(x, y, color, grainy ? grain[(y >> 1 & 63) * 64 + (x >> 1 & 63)] : 1);
  };
  const skyAt = y => mix(biome.sky[0], biome.sky[1], Math.min(1, Math.floor(y / 6) * 6 / 128));
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) set(x, y, skyAt(y));
  if (biome.sun) fill(40 + Math.floor(next() * 220), 14 + Math.floor(next() * 26), 20, 20, biome.sun, false);
  for (let i = 0; biome.sun && i < 6; i++) fill(Math.floor(next() * 38) * 8, 12 + Math.floor(next() * 7) * 6, 24 + Math.floor(next() * 5) * 8, 6, mix(skyAt(30), [255, 255, 255], .45), false);
  const ridge = (base, height, step, roughness) => {
    const knots = Array.from({ length: 14 }, next), fine = Array.from({ length: 80 }, next);
    return column => {
      const at = column * step / 32, k = at % 1, smooth = k * k * (3 - 2 * k), low = knots[at | 0] + (knots[(at | 0) + 1] - knots[at | 0]) * smooth;
      return Math.round((base - low * height + fine[column % 80] * roughness * step) / step) * step;
    };
  };
  for (const [base, height, step, fade] of [[118, 78, 5, .72], [138, 62, 6, .46]]) {
    const top = ridge(base, height, step, .8);
    for (let column = 0; column * step < W; column++) {
      const start = top(column);
      for (let y = start; y < H; y += step) fill(column * step, y, step, step, mix(y === start ? biome.top : biome.rock, skyAt(100), fade));
    }
  }
  const block = 8, surface = ridge(172, 62, block, .5), level = 144;
  for (let column = 0; column * block < W; column++) {
    const x = column * block, start = surface(column);
    if (biome.water && start > level) {
      const color = biome.water === 'lava' ? [232, 104, 28] : mix([48, 92, 176], skyAt(110), .24);
      for (let y = level; y < start; y += block) fill(x, y + (y === level ? 2 : 0), block, block, color);
    }
    for (let y = start; y < H; y += block) {
      const depth = (y - start) / block;
      fill(x, y, block, block, depth === 0 ? mix(biome.soil, biome.top, .2) : depth < 3 ? biome.soil : biome.rock);
      if (depth === 0) fill(x, y, block, 3, biome.top);
      if (depth > 3 && next() < .06) fill(x + 2, y + 2, 4, 4, [[214, 176, 142], [90, 214, 208], [42, 42, 44]][Math.floor(next() * 3)]);
    }
    if (next() >= biome.trees || column < 2 || column * block > W - 24 || (biome.water && start > level)) continue;
    const height = 3 + Math.floor(next() * 3), trunk = [94, 70, 44];
    if (biome.tree === 'cactus') { fill(x + 1, start - height * 7, 6, height * 7, biome.leaf); continue; }
    if (biome.tree === 'pillar') { fill(x, start - height * 14, block * 2, height * 14, biome.leaf); continue; }
    fill(x + 2, start - height * block, 4, height * block, trunk);
    if (biome.tree === 'spruce') for (let i = 0; i < 5; i++) fill(x + 4 - (i + 1) * 4, start - (height + 3) * block + i * 7, (i + 1) * 8, 7, mix(biome.leaf, [0, 0, 0], i % 2 * .16));
    else { fill(x - 12, start - height * block - 8, 32, 16, biome.leaf); fill(x - 4, start - height * block - 16, 16, 10, mix(biome.leaf, [255, 255, 255], .1)); }
  }
  return pixels;
}
function encode(pixels, width, height, channels) {
  const rows = Buffer.alloc((width * channels + 1) * height);
  for (let y = 0; y < height; y++) rows.set(pixels.subarray(y * width * channels, (y + 1) * width * channels), y * (width * channels + 1) + 1);
  const chunk = (type, data) => {
    const body = Buffer.concat([Buffer.from(type), data]), length = Buffer.alloc(4), checksum = Buffer.alloc(4);
    length.writeUInt32BE(data.length); checksum.writeUInt32BE(crc32(body));
    return Buffer.concat([length, body, checksum]);
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(width, 0); header.writeUInt32BE(height, 4); header.set([8, channels === 4 ? 6 : 2], 8);
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', header), chunk('IDAT', deflateSync(rows, { level: 3 })), chunk('IEND', Buffer.alloc(0))]);
}
const images = new Map();
export function cover(seed, width) {
  const key = seed + '/' + width;
  if (!images.has(key)) {
    const source = draw(seed), scale = width / W, pixels = new Uint8Array(width * H * scale * 3);
    for (let y = 0; y < H; y++) {
      const row = new Uint8Array(width * 3);
      for (let x = 0; x < W; x++) for (let i = 0; i < scale; i++) row.set(source.subarray((y * W + x) * 3, (y * W + x) * 3 + 3), (x * scale + i) * 3);
      for (let i = 0; i < scale; i++) pixels.set(row, (y * scale + i) * width * 3);
    }
    images.set(key, encode(pixels, width, H * scale, 3));
  }
  return images.get(key);
}
/** A 16x16 icon: the ground block of the same landscape with a mark on it. */
export function icon(seed) {
  const biome = biomes[seed % biomes.length], next = random(seed + 77), pixels = new Uint8Array(16 * 16 * 3);
  const mark = Array.from({ length: 24 }, () => next() < .5);
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const inside = y > 4 && y < 13 && x > 2 && x < 13 && mark[(y - 5 >> 1) * 5 % 20 + (x < 8 ? x - 3 : 12 - x) % 5];
    const color = y < 4 + (x * 7 + seed) % 3 ? biome.top : inside ? biome.sun ?? [240, 180, 70] : biome.soil;
    pixels.set(color.map(value => Math.min(255, value * (.88 + next() * .2))), (y * 16 + x) * 3);
  }
  return encode(pixels, 16, 16, 3);
}
/** A 64x64 skin: plain parts in the standard layout. */
export function skin(seed) {
  const pixels = new Uint8Array(64 * 64 * 4), next = random(seed + 5), tone = [[226, 178, 142], [186, 132, 98], [240, 204, 174], [122, 84, 62]][seed % 4];
  const shirt = [[58, 122, 168], [170, 70, 58], [84, 142, 78], [214, 168, 70], [112, 84, 158]][seed % 5], legs = [[52, 56, 92], [62, 62, 66], [96, 74, 52]][seed % 3], hair = [[74, 48, 30], [30, 28, 30], [198, 150, 70]][seed % 3];
  const paint = (x0, y0, w, h, color) => {
    for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) pixels.set([...color.map(value => Math.min(255, value * (.92 + next() * .14))), 255], (y * 64 + x) * 4);
  };
  paint(0, 0, 32, 16, tone); paint(8, 0, 8, 8, hair); paint(0, 8, 8, 4, hair); paint(16, 8, 16, 5, hair); paint(8, 8, 8, 2, hair);
  paint(9, 12, 2, 1, [250, 250, 250]); paint(13, 12, 2, 1, [250, 250, 250]); paint(10, 12, 1, 1, shirt); paint(13, 12, 1, 1, shirt); paint(11, 14, 2, 1, mix(tone, [90, 40, 30], .5));
  paint(16, 16, 24, 16, shirt); paint(40, 16, 16, 16, tone); paint(40, 16, 16, 9, shirt); paint(32, 48, 16, 16, tone); paint(32, 48, 16, 9, shirt);
  paint(0, 16, 16, 16, legs); paint(16, 48, 16, 16, legs); paint(0, 29, 16, 3, [60, 56, 54]); paint(16, 61, 16, 3, [60, 56, 54]);
  return encode(pixels, 64, 64, 4);
}
