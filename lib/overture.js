// Building footprints from Overture Maps (overturemaps.org): OpenStreetMap's buildings merged with
// Microsoft's and Google's machine-traced ones and Esri's community maps, so the houses round a
// course are there even where nobody has mapped them in OpenStreetMap - often with their heights.
//
// Read straight from the public GeoParquet files (no account, no key), only the parts needed:
//   1. the latest release, from the STAC catalogue (stac.overturemaps.org)
//   2. the release's building collection: its 512 files, each with the box it covers
//   3. for each file whose box meets the course's: its footer (~1.5 MB, the row groups and the box
//      each covers), then only the row groups that meet the course's box (a few MB)
// About 10 s and 4 MB for a course. Rows come back in lat/lon; lib/buildings.js puts them in
// course space and merges them with OpenStreetMap's own.
import { parquetMetadataAsync, parquetReadObjects } from 'hyparquet';
import { decompress as zstd } from 'fzstd';
import { UA } from './realdata.js';

const STAC = 'https://stac.overturemaps.org/catalog.json';
export const OVERTURE_CREDIT = 'Buildings: Overture Maps Foundation (ODbL), including © OpenStreetMap contributors, Microsoft, Google and Esri Community Maps';

const COLUMNS = ['sources', 'height', 'num_floors', 'class', 'roof_shape', 'roof_color', 'facade_color', 'facade_material', 'names', 'is_underground', 'geometry', 'bbox'];
const compressors = { ZSTD: (input, outputLength) => zstd(input, new Uint8Array(outputLength)) };

const getJson = async (url) => {
  const res = await fetch(url, { headers: { 'User-Agent': UA }, signal: AbortSignal.timeout(30000) });
  if (!res.ok) throw new Error(`${res.status} ${url}`);
  return res.json();
};

// The latest release's building collection (kept for the server's run: it changes monthly)
let collection = null;
async function buildingCollection() {
  if (collection && Date.now() - collection.at < 24 * 3600e3) return collection;
  const cat = await getJson(STAC);
  const release = cat.latest;
  if (!release) throw new Error('no Overture release listed');
  const c = await getJson(`https://stac.overturemaps.org/${release}/buildings/building/collection.json`);
  const items = c.links.filter((l) => l.rel === 'item').map((l) => l.href);
  // (extent.spatial.bbox: the whole collection's first, then one per file, in the items' order)
  const boxes = c.extent.spatial.bbox.slice(1);
  if (boxes.length !== items.length) throw new Error('Overture collection: files and boxes differ');
  collection = { at: Date.now(), release, files: items.map((href, i) => ({ href, box: boxes[i] })) };
  return collection;
}

// A file read by byte ranges (Parquet needs only its footer and the row groups asked for)
function remoteFile(urls, byteLength) {
  return {
    byteLength,
    async slice(start, end = byteLength) {
      let last;
      for (const url of urls) {
        for (let attempt = 0; attempt < 2; attempt++) {
          try {
            const res = await fetch(url, { headers: { 'User-Agent': UA, Range: `bytes=${start}-${end - 1}` }, signal: AbortSignal.timeout(60000) });
            if (res.status !== 206 && res.status !== 200) throw new Error(`${res.status}`);
            const buf = await res.arrayBuffer();
            if (res.status === 200 && buf.byteLength !== end - start) return buf.slice(start, end);
            return buf;
          } catch (err) { last = err; }
        }
      }
      throw last;
    },
  };
}

const meets = (a, b) => a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];

// box: [west, south, east, north] (degrees). Returns [{ rings: [[[lon, lat]...]] (outer rings, one
// per part), height, floors, kind, roof, roofColour, wallColour, material, name, from }]
export async function fetchOvertureBuildings(box, log = () => {}) {
  const { files, release } = await buildingCollection();
  const want = files.filter((f) => meets(f.box, box));
  const out = [];
  for (const f of want) {
    const item = await getJson(f.href);
    const urls = [item.assets?.aws?.href, item.assets?.azure?.href].filter(Boolean);
    const size = item.assets?.aws?.['file:size'] || item.assets?.azure?.['file:size'];
    if (!urls.length || !size) continue;
    const file = remoteFile(urls, size);
    const metadata = await parquetMetadataAsync(file);
    const path = (c) => c.meta_data.path_in_schema.join('.');
    const stat = (rg, p) => rg.columns.find((c) => path(c) === p)?.meta_data.statistics;
    const ranges = [];
    let row = 0;
    for (const rg of metadata.row_groups) {
      const n = Number(rg.num_rows);
      const x0 = stat(rg, 'bbox.xmin')?.min_value, x1 = stat(rg, 'bbox.xmax')?.max_value;
      const y0 = stat(rg, 'bbox.ymin')?.min_value, y1 = stat(rg, 'bbox.ymax')?.max_value;
      // (a row group without its box's statistics can't be ruled out)
      if (x0 == null || x1 == null || y0 == null || y1 == null || meets([x0, y0, x1, y1], box)) ranges.push([row, row + n]);
      row += n;
    }
    if (ranges.length > 12) throw new Error(`Overture: ${ranges.length} row groups for one course`);
    for (const [rowStart, rowEnd] of ranges) {
      const rows = await parquetReadObjects({ file, metadata, compressors, rowStart, rowEnd, columns: COLUMNS });
      for (const r of rows) {
        const b = r.bbox;
        if (!b || !meets([b.xmin, b.ymin, b.xmax, b.ymax], box) || r.is_underground) continue;
        const g = r.geometry;
        const polys = g?.type === 'Polygon' ? [g.coordinates] : g?.type === 'MultiPolygon' ? g.coordinates : [];
        const rings = polys.map((p) => p[0]).filter((ring) => ring?.length >= 4);
        if (!rings.length) continue;
        const sources = (r.sources || []).map((s) => s?.dataset).filter(Boolean);
        out.push({
          rings,
          height: r.height > 0 ? r.height : 0,
          floors: r.num_floors > 0 ? r.num_floors : 0,
          kind: r.class || 'yes',
          roof: r.roof_shape || undefined,
          roofColour: r.roof_color || undefined,
          wallColour: r.facade_color || undefined,
          material: r.facade_material || undefined,
          name: r.names?.primary || undefined,
          from: [...new Set(sources)].join(' + ') || 'Overture',
        });
      }
    }
  }
  log(`Overture ${release}: ${out.length} buildings`);
  return { release, buildings: out };
}
