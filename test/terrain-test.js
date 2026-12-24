// The player's own terrain files (lib/terrainfiles.js): a GeoTIFF's projection read, its heights
// sampled by latitude and longitude, and the downloaded elevation left alone where a file covers.
//   node test/terrain-test.js

import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { Readable } from 'node:stream';
import { writeArrayBuffer } from 'geotiff';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-terrain-'));
process.env.OTG_DATA_DIR = dir;
const { tiffProjection, listTerrainFiles, saveTerrainFile, addTerrainFile, deleteTerrainFile, ownTerrain, terrainDir } = await import('../lib/terrainfiles.js');
const { fetchElevation } = await import('../lib/realdata.js');

const near = (a, b, tol, what) => assert.ok(Math.abs(a - b) <= tol, `${what}: ${a} is not within ${tol} of ${b}`);

// ---- projections
// UTM 17N (central meridian 81°W): on the meridian, east is 500 000 and north the meridian's arc × 0.9996
const utm17 = tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: 26917, ProjLinearUnitsGeoKey: 9001 });
near(utm17.proj(0, -81)[0], 500000, 0.001, 'easting on the central meridian');
near(utm17.proj(45, -81)[1], 4982950.4, 0.05, 'northing at 45°N');
assert.ok(utm17.proj(45, -80)[0] > 500000 && utm17.proj(45, -82)[0] < 500000);
// the same zone by other codes, and by name alone
for (const code of [32617, 2958, 6346, 22717]) near(tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: code }).proj(44, -79.7)[0], utm17.proj(44, -79.7)[0], 0.01, `EPSG:${code}`);
near(tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: 32767, GTCitationGeoKey: 'NAD83 / UTM zone 17N|' }).proj(44, -79.7)[1], utm17.proj(44, -79.7)[1], 0.01, 'by name');
// south of the equator: 10 000 km false northing
near(tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: 32756 }).proj(0, 153)[1], 10000000, 0.001, 'UTM south');
// feet
near(tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: 26917, ProjLinearUnitsGeoKey: 9002 }).proj(0, -81)[0], 500000 / 0.3048, 0.01, 'in feet');
// a transverse Mercator spelled out in the file
near(tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: 32767, ProjCoordTransGeoKey: 1, ProjLinearUnitsGeoKey: 9001, ProjNatOriginLongGeoKey: -81, ProjNatOriginLatGeoKey: 0, ProjScaleAtNatOriginGeoKey: 0.9996, ProjFalseEastingGeoKey: 500000, ProjFalseNorthingGeoKey: 0 }).proj(44, -79.7)[0], utm17.proj(44, -79.7)[0], 0.01, 'own transverse Mercator');
assert.deepEqual(tiffProjection({ GTModelTypeGeoKey: 2, GeographicTypeGeoKey: 4326 }).proj(44, -79.7), [-79.7, 44]);
assert.throws(() => tiffProjection({}), /no position/);
assert.throws(() => tiffProjection({ GTModelTypeGeoKey: 1, ProjectedCSTypeGeoKey: 2263 }), /EPSG:2263/);

// ---- a file: 400 × 300 m at 1 m on UTM 17N, a plane rising 1 m in 10 to the east, 5 m in 100 to the south
const lat = 43.78, lon = -79.74;
const [cx, cy] = utm17.proj(lat, lon), W = 400, H = 300, x0 = Math.round(cx) - W / 2, y1 = Math.round(cy) + H / 2;
const plane = (x, y) => 200 + (x - x0) * 0.1 + (y1 - y) * 0.05;
const px = new Float32Array(W * H);
for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) px[j * W + i] = plane(x0 + i + 0.5, y1 - j - 0.5);
for (let j = 100; j < 104; j++) for (let i = 100; i < 104; i++) px[j * W + i] = -9999; // a gap
const tiff = (data, extra = {}) => Buffer.from(writeArrayBuffer(data, {
  width: W, height: H, ModelPixelScale: [1, 1, 0], ModelTiepoint: [0, 0, 0, x0, y1, 0],
  GTModelTypeGeoKey: 1, GTRasterTypeGeoKey: 1, ProjectedCSTypeGeoKey: 26917, ProjLinearUnitsGeoKey: 9001, GDAL_NODATA: '-9999', ...extra,
}));
assert.equal(await saveTerrainFile('../My course (2005).tif', Readable.from([tiff(px)])), 'My course (2005).tif');
assert.ok(fs.existsSync(path.join(terrainDir(), 'My course (2005).tif')));
await assert.rejects(saveTerrainFile('heights.exe', Readable.from([tiff(px)])), /GeoTIFF/);
await assert.rejects(saveTerrainFile('junk.tif', Readable.from([Buffer.from('not a tiff at all')])), /can't be used/);
assert.deepEqual(fs.readdirSync(terrainDir()), ['My course (2005).tif']);

// one picked on this computer (the game's file window): copied, the original left alone
const picked = path.join(dir, 'Picked é.tif');
fs.writeFileSync(picked, tiff(px));
assert.equal(await addTerrainFile(picked), 'Picked _.tif');
assert.ok(fs.existsSync(picked));
assert.equal(await addTerrainFile(path.join(terrainDir(), 'Picked _.tif')), 'Picked _.tif');
deleteTerrainFile('Picked _.tif');
await assert.rejects(addTerrainFile(path.join(dir, 'missing.tif')), /can't be opened/);
await assert.rejects(addTerrainFile('relative.tif'), /GeoTIFF/);
fs.writeFileSync(path.join(dir, 'bad.tif'), 'not a tiff at all');
await assert.rejects(addTerrainFile(path.join(dir, 'bad.tif')), /can't be used/);
assert.deepEqual(fs.readdirSync(terrainDir()), ['My course (2005).tif']);

const [f] = await listTerrainFiles({ lat, lon });
assert.equal(f.name, 'My course (2005).tif');
assert.equal(f.crs, 'NAD83 / UTM zone 17N');
assert.deepEqual([f.resolution, f.widthM, f.heightM, f.covers], [1, 400, 300, true]);
assert.equal((await listTerrainFiles({ lat: lat + 0.1, lon }))[0].covers, false);

// ---- its heights, by latitude and longitude
const mLat = 111132.92, mLon = 111412.84 * Math.cos(lat * Math.PI / 180);
const want = { minLat: lat - 100 / mLat, maxLat: lat + 100 / mLat, minLon: lon - 150 / mLon, maxLon: lon + 150 / mLon };
const logs = [];
const own = await ownTerrain(want, (m) => logs.push(m));
assert.ok(own.coverage > 0.99, `coverage ${own.coverage}`);
assert.match(own.source, /Your own terrain file \(My course \(2005\)\.tif\)/);
assert.match(logs.join('\n'), /Using your own terrain/);
for (const [dy, dx] of [[0, 0], [60, -120], [-80, 100]]) {
  const la = lat + dy / mLat, lo = lon + dx / mLon, [x, y] = utm17.proj(la, lo);
  near(own.sample(la, lo), plane(x, y), 0.02, `height ${dy} m north, ${dx} m east`);
}
near(own.inside(lat, lon), 150, 1, 'metres in from the edge');
// the gap is empty (left for the build to fill from around it), and nowhere else is
let empty = 0;
for (let dy = -100; dy <= 100; dy += 1) for (let dx = -150; dx <= 150; dx += 1) if (!Number.isFinite(own.sample(lat + dy / mLat, lon + dx / mLon))) empty++;
assert.ok(empty >= 4 && empty <= 30, `${empty} empty spots`);
// a whole build's area covered: the file alone, nothing downloaded
const elev = await fetchElevation(want, () => {});
assert.equal(elev.id, 'own');
near(elev.sample(lat, lon), plane(cx, cy), 0.02, 'through fetchElevation');
// somewhere the file doesn't reach: not used
assert.equal(await ownTerrain({ minLat: 10, maxLat: 10.002, minLon: 10, maxLon: 10.002 }), null);

// ---- heights in feet, and finer than 1 m (thinned)
fs.writeFileSync(path.join(terrainDir(), 'feet.tif'), tiff(px.map((v) => (v === -9999 ? v : v / 0.3048)), { VerticalUnitsGeoKey: 9002 }));
deleteTerrainFile('My course (2005).tif');
near((await ownTerrain(want)).sample(lat, lon), plane(cx, cy), 0.05, 'heights in feet');
deleteTerrainFile('feet.tif');
assert.throws(() => deleteTerrainFile('feet.tif'), /No such/);
assert.deepEqual(await listTerrainFiles(), []);

// ---- Canada's lidar before USGS's coarse heights: which side of the border a course is on
const { canadaSide } = await import('../lib/lidar.js');
for (const [name, la, lo, side] of [
  ['Glen Abbey', 43.437, -79.742, 'in'], ['Toronto', 43.7, -79.4, 'in'], ['Banff', 51.171, -115.54, 'in'], ['Cabot', 46.233, -61.305, 'in'],
  ['Whitehorse', 60.72, -135.05, 'in'], ['Winnipeg', 49.885, -97.31, 'in'], ['Quebec City', 46.8, -71.2, 'in'], ['Halifax', 44.65, -63.6, 'in'],
  ['Charlottetown', 46.27, -63.12, 'in'], ['London ON', 42.98, -81.25, 'in'], ['Ottawa', 45.4, -75.7, 'in'], ['Saint John', 45.27, -66.06, 'in'],
  ['Nanaimo', 49.17, -123.95, 'in'], ['Prince Rupert', 54.31, -130.32, 'in'], ["St John's", 47.56, -52.71, 'in'],
  ['Windsor', 42.3, -83.0, 'near'], ['Vancouver', 49.2, -123.1, 'near'], ['Victoria', 48.43, -123.36, 'near'], ['Niagara Falls', 43.09, -79.08, 'near'],
  ['Buffalo', 42.9, -78.85, 'near'], ['Detroit', 42.35, -83.06, 'near'], ['St Andrews NB', 45.07, -67.05, 'near'], ['Sault Ste Marie', 46.5, -84.35, 'near'],
  ['Seattle', 47.6, -122.3, 'out'], ['Cleveland', 41.45, -81.7, 'out'], ['Rochester', 43.1, -77.6, 'out'], ['Portland ME', 43.66, -70.26, 'out'],
  ['Minneapolis', 44.97, -93.27, 'out'], ['Duluth', 46.8, -92.1, 'out'], ['Traverse City', 44.76, -85.6, 'out'], ['Bangor', 44.8, -68.8, 'out'],
  ['Anchorage', 61.2, -149.9, 'out'], ['Juneau', 58.36, -134.58, 'out'], ['Pebble Beach', 36.57, -121.95, 'out'], ['St Andrews', 56.34, -2.8, 'out'],
]) {
  const got = canadaSide(la, lo);
  // (a town on the edge of the 25 km band may fall either way; the wrong country never)
  assert.ok(got === side || got === 'near', `${name}: ${got}, not ${side}`);
}

// ---- Kartverket's service answers 0 outside Norway: Swedish courses came out flat, under the sea
const { allZero, dropFalseZeros } = await import('../lib/lidar.js');
const strip = (...v) => ({ x0: 0, y0: 1, dx: 1, dy: 1, w: v.length, h: 1, data: Float32Array.from(v) });
assert.ok(allZero([strip(0, 0), strip(0, -9999)]), 'nothing but 0: no data');
assert.ok(!allZero([strip(0, 0), strip(0, 0.4)]), 'a coast is data');
// (the sea stays 0, land over the border is no data, real heights are left alone)
assert.deepEqual([...dropFalseZeros([strip(0, 0, 12)], (la, lo) => (lo < 1 ? 0 : 30))[0].data], [0, NaN, 12]);

fs.rmSync(dir, { recursive: true, force: true });
console.log('terrain files: ok');
