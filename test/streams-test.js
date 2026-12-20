// Streams mapped as a line keep a creek's width (lib/realdata.js, lib/builder.js, public/js/riverbanks.js):
// the photo and the ground beside one mustn't turn it into a river.
//   node test/streams-test.js

import assert from 'node:assert/strict';
import { riverRibbon } from '../lib/builder.js';
import { convertFeatures } from '../lib/realdata.js';
import { fitRiverBanks } from '../public/js/riverbanks.js';
import { prepareStreams, streamChains, MIN_HW } from '../public/js/streams.js';

// (the banks are kept off other water drawn on a canvas: there's none here)
globalThis.document = { createElement: () => ({ getContext: () => ({
  setTransform() {}, beginPath() {}, moveTo() {}, lineTo() {}, closePath() {}, fill() {},
  getImageData: (x, y, w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }),
}) }) };

// ---- how wide a line with no width of its own is
const geometry = [{ lat: 0, lon: 0 }, { lat: 1, lon: 0 }];
const frame = { toEN: (lat, lon) => [lon * 100, lat * 100] };
const width = (tags) => convertFeatures({ elements: [{ type: 'way', tags, geometry }] }, frame).waterLines[0]?.width;
assert.equal(width({ waterway: 'stream', name: 'Hawbottom Branch' }), 3);
assert.equal(width({ waterway: 'stream' }), 2);
assert.equal(width({ waterway: 'stream', width: '5' }), 5);
assert.equal(width({ waterway: 'stream', tunnel: 'culvert' }), undefined);

// ---- a stream up the middle of a photo, fitted: its full widths
const W = 160, H = 260, minX = -80, maxZ = 230;
const photo = (wetHalf) => {
  const data = new Uint8ClampedArray(W * H * 4);
  for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
    data.set(Math.abs(minX + i + 0.5) <= wetHalf ? [40, 52, 48, 255] : [150, 170, 90, 255], (j * W + i) * 4);
  }
  return { data, w: W, h: H, res: 1, minX, maxZ };
};
const fitted = (mapped, wetHalf) => {
  const water = fitRiverBanks(riverRibbon([[0, 0], [0, 200]], mapped), photo(wetHalf));
  return streamChains(water).chains.flatMap((c) => c.hw.map((v) => v * 2));
};
const range = (a) => [Math.min(...a), Math.max(...a)];
// shade or grass its own colour a long way each side: the mapped width
for (const dark of [4.5, 6, 30]) assert.deepEqual(range(fitted(3, dark)).map((v) => +v.toFixed(2)), [3, 3], `dark ${dark} m each side`);
// never past half as much again
assert.ok(range(fitted(3, 2))[1] <= 4.5 && range(fitted(2, 2))[1] <= 3.76);
// a river is still as wide as the photo shows it
assert.ok(range(fitted(12, 25))[0] > 45, `${range(fitted(12, 25))}`);

// ---- drawn no narrower than MIN_HW, and no wider than it is
const drawn = prepareStreams(riverRibbon([[0, 0], [0, 200]], 2))[0].pts;
const across = Math.hypot(drawn[0][0] - drawn.at(-1)[0], drawn[0][1] - drawn.at(-1)[1]);
assert.ok(Math.abs(across - 2 * MIN_HW) < 0.01 && across === 2.5, `${across}`);

console.log('streams: ok');
