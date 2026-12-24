"""OpenStreetMap tiles for the course builder, made from Geofabrik's regional extracts, so building
a course needn't ask the public Overpass servers (they ban computers that ask them too much).

  python scripts/osm-tiles.py north-america/canada/ontario [more regions...]
  python scripts/osm-tiles.py --all            (every region in scripts/osm-regions.txt)
  python scripts/osm-tiles.py --index          (only the index, from the regions already made)
  (--force: a region made again even when Geofabrik's extract hasn't changed since)

For each region: its extract (<region>-latest.osm.pbf) and boundary (<region>.poly) are downloaded
from download.geofabrik.de into data/osm-build/extracts (again only when Geofabrik has a newer one),
and every tile near a golf course (the courses in lib/world-courses.json.gz) that lies wholly inside
the region is made from it:

  tile   0.05 degrees square (about 5 km); its key "<row>_<col>" = floor(lat / 0.05), floor(lon / 0.05).
         A tile holds every element the helper asks Overpass for (golf, buildings, roads and paths,
         car parks, water, woods, trees, pools and pitches, places with a website) that touches it,
         whole (not cut at the tile's edge), as Overpass gives it.
  pack   the tiles of one 0.5 degree cell, in one file: what's downloaded. data/osm-build/out/
         <sha1>.json.gz = { v, region, cell, date, tiles: { key: [element index | big id] },
         elements: [...] }. An element: [type n|w|r, id, tags, geometry]; geometry is whole numbers
         of 1e-7 degrees, the first point as is and each next one as the change from the last
         (a node: [lat, lon]; a relation: members [[type, ref, role, geometry | null], ...]).
  big    an element of over BIG points (a great lake, a forest) is kept once in its own file
         (<sha1>.json.gz, the element alone), and a tile names it ("r1234") instead.

The index (data/osm-build/out/osm-index.json) lists every pack and big element with its sha1, size
and date, which pack holds each tile, and the regions' golf courses (found in the extracts: newer
than the list that ships with the game); lib/osmtiles.js reads it. scripts/publish-osm-tiles.py
uploads the lot. Map data (c) OpenStreetMap contributors, under the ODbL: the files stay under it.
"""
import array
import gzip
import hashlib
import json
import math
import os
import shutil
import sys
import time
import urllib.request

import osmium

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "data", "osm-build")
EXTRACTS = os.path.join(BUILD, "extracts")
OUT = os.path.join(BUILD, "out")
GEOFABRIK = "https://download.geofabrik.de/"
UA = "Big Splash Golf map tiles (https://github.com/socman1984-hub/BigSplashGolf)"

TILE = 0.05        # degrees
CELL = 10          # tiles a pack is wide and high (0.5 degrees)
REACH_M = 3000     # tiles within this of a course's middle are made
BIG = 5000         # points: over this, an element has its own file
MAX_PACK = 6e6     # bytes: a bigger pack is split in four, and again (a city's tiles: 38 MB as one)
VERSION = 1


# ---------------------------------------------------------------- what the helper asks for

ROAD_PATH = None   # (any highway: roads.js, paths.js and parking aisles between them use most kinds)
WATERWAYS = {"river", "stream", "canal", "ditch", "drain", "riverbank"}
NATURAL = {"water", "wood", "tree_row", "tree"}
LANDUSE = {"forest", "reservoir", "basin"}
LEISURE = {"golf_course", "swimming_pool", "pitch", "sports_centre"}
SITE_KEYS = ("website", "contact:website", "url")


# Tags nothing in the game reads that make up much of a city's map (addresses alone were 11 MB of
# Toronto's 38): left out
DROP = ("addr:", "source", "geobase:", "canvec:", "tiger:", "nhd:", "gnis:", "lacounty:", "statscan:", "note", "fixme", "FIXME",
        "check_date", "survey", "created_by", "attribution", "import", "is_in", "is_sidepath", "opendata:")


def kept(tags):
    return {k: v for k, v in tags.items() if not k.startswith(DROP)}


def wanted(kind, tags):
    """Whether an element with these tags is one the helper's queries (lib/*.js) can ask for."""
    if "golf" in tags:
        return True
    if tags.get("leisure") in LEISURE or tags.get("natural") in NATURAL or tags.get("landuse") in LANDUSE:
        return True
    if tags.get("amenity") in ("parking", "parking_space"):
        return True
    if "name" in tags and any(k in tags for k in SITE_KEYS):
        return True
    if kind == "w" and ("building" in tags or "highway" in tags or tags.get("waterway") in WATERWAYS):
        return True
    return False


# ---------------------------------------------------------------- tiles

def tile_of(lat, lon):
    return math.floor(lat / TILE), math.floor(lon / TILE)


def key(r, c):
    return "%d_%d" % (r, c)


def cell_of(r, c):
    return "%d_%d" % (r // CELL, c // CELL)


def read_poly(path):
    """A Geofabrik .poly: its rings, as [(lon, lat), ...] (holes start with '!')."""
    rings, cur, hole = [], None, False
    with open(path, encoding="utf-8") as f:
        lines = [l.strip() for l in f][1:]
    for l in lines:
        if not l:
            continue
        if l == "END":
            if cur is not None:
                rings.append((hole, cur))
                cur = None
            continue
        if cur is None:
            cur, hole = [], l.startswith("!")
            continue
        x, y = l.split()[:2]
        cur.append((float(x), float(y)))
    return rings


def inside(rings, lon, lat):
    n = 0
    for hole, ring in rings:
        c = False
        j = len(ring) - 1
        for i in range(len(ring)):
            xi, yi = ring[i]
            xj, yj = ring[j]
            if (yi > lat) != (yj > lat) and lon < (xj - xi) * (lat - yi) / (yj - yi) + xi:
                c = not c
            j = i
        if c:
            n += -1 if hole else 1
    return n > 0


def tiles_for(rings, courses):
    """The tiles near the region's golf courses that lie wholly inside it (corners and middle)."""
    out = set()
    for lat, lon in courses:
        if not inside(rings, lon, lat):
            continue
        dlat = REACH_M / 111132.92
        dlon = REACH_M / (111412.84 * max(0.05, math.cos(math.radians(lat))))
        r0, c0 = tile_of(lat - dlat, lon - dlon)
        r1, c1 = tile_of(lat + dlat, lon + dlon)
        for r in range(r0, r1 + 1):
            for c in range(c0, c1 + 1):
                if (r, c) in out:
                    continue
                pts = [(r * TILE, c * TILE), ((r + 1) * TILE, c * TILE), (r * TILE, (c + 1) * TILE),
                       ((r + 1) * TILE, (c + 1) * TILE), ((r + 0.5) * TILE, (c + 0.5) * TILE)]
                if all(inside(rings, lo, la) for la, lo in pts):
                    out.add((r, c))
    return out


# ---------------------------------------------------------------- geometry

def enc(pts):
    """[(lat, lon), ...] (degrees) -> whole 1e-7 degrees, each point after the first as a change."""
    out, pl, pn = [], 0, 0
    for i, (la, lo) in enumerate(pts):
        a, b = round(la * 1e7), round(lo * 1e7)
        if i == 0:
            out += [a, b]
        else:
            out += [a - pl, b - pn]
        pl, pn = a, b
    return out


def bbox(pts):
    las = [p[0] for p in pts]
    los = [p[1] for p in pts]
    return min(las), min(los), max(las), max(los)


def tiles_touched(b, want):
    r0, c0 = tile_of(b[0], b[1])
    r1, c1 = tile_of(b[2], b[3])
    if (r1 - r0 + 1) * (c1 - c0 + 1) > 4 * len(want):
        return [t for t in want if r0 <= t[0] <= r1 and c0 <= t[1] <= c1]
    return [(r, c) for r in range(r0, r1 + 1) for c in range(c0, c1 + 1) if (r, c) in want]


# ---------------------------------------------------------------- reading the extract

def build_region(region, courses):
    name = region.strip("/").split("/")[-1]
    os.makedirs(EXTRACTS, exist_ok=True)
    pbf = os.path.join(EXTRACTS, name + "-latest.osm.pbf")
    poly = os.path.join(EXTRACTS, name + ".poly")
    fetch(GEOFABRIK + region + "-latest.osm.pbf", pbf)
    fetch(GEOFABRIK + region + ".poly", poly)
    date = osmium.io.Reader(pbf, osmium.osm.osm_entity_bits.NOTHING).header().get("osmosis_replication_timestamp") or ""
    made = os.path.join(BUILD, "regions", name + ".json")
    if "--force" not in sys.argv and os.path.exists(made):
        with open(made, encoding="utf-8") as f:
            had = json.load(f)
        if had.get("date") == date and had.get("v") == VERSION and had.get("tile") == TILE:
            print("%s: tiles of %s already made" % (region, date))
            return had["packs"]
    rings = read_poly(poly)
    t0 = time.time()
    # (1) the relations wanted, and which ways they're made of
    rels, members = [], set()
    for o in osmium.FileProcessor(pbf, osmium.osm.RELATION):
        tags = dict(o.tags)
        if not wanted("r", tags):
            continue
        ms = [(m.type, m.ref, m.role) for m in o.members]
        rels.append((o.id, tags, ms))
        members.update(ref for t, ref, _ in ms if t == "w")
    print("  %d relations (%d member ways), %.0f s" % (len(rels), len(members), time.time() - t0))

    # (1b) the region's golf courses, from the extract itself (the list that ships with the game is
    # older: a course mapped since had no tiles), and written out as that list's rows
    found = region_courses(pbf, rels)
    print("  %d golf courses in the extract, %.0f s" % (len(found), time.time() - t0))
    spots = [(r[0], r[1]) for r in found] + [c for c in courses]
    want = tiles_for(rings, spots)
    print("%s: data of %s, %d tiles near %d golf courses" % (region, date or "?", len(want), sum(1 for la, lo in spots if inside(rings, lo, la))))
    if not want:
        return None

    # (2) nodes and ways, with where their nodes are
    elements, where = [], {}   # where: tile -> [element index | big id]
    big = {}                    # big id -> element
    member_geom = {}            # way id -> array of lat, lon (1e-7)

    def place(el, b, n_pts):
        ts = tiles_touched(b, want)
        if not ts:
            return
        if n_pts > BIG:
            bid = el[0] + str(el[1])
            big[bid] = el
            ref = bid
        else:
            elements.append(el)
            ref = len(elements) - 1
        for t in ts:
            where.setdefault(t, []).append(ref)

    fp = osmium.FileProcessor(pbf, osmium.osm.NODE | osmium.osm.WAY).with_locations("flex_mem")
    n_nodes = n_ways = 0
    for o in fp:
        if o.is_node():
            if not o.tags or not o.location.valid():
                continue
            tags = dict(o.tags)
            if not wanted("n", tags):
                continue
            la, lo = o.location.lat, o.location.lon
            n_nodes += 1
            place(["n", o.id, kept(tags), [round(la * 1e7), round(lo * 1e7)]], (la, lo, la, lo), 1)
        elif o.is_way():
            is_member = o.id in members
            tags = dict(o.tags) if o.tags else {}
            mine = bool(tags) and wanted("w", tags)
            if not (mine or is_member):
                continue
            pts = [(n.location.lat, n.location.lon) for n in o.nodes if n.location.valid()]
            if len(pts) < 2:
                continue
            if is_member:
                member_geom[o.id] = array.array("i", [v for la, lo in pts for v in (round(la * 1e7), round(lo * 1e7))])
            if mine:
                n_ways += 1
                place(["w", o.id, kept(tags), enc(pts)], bbox(pts), len(pts))
    print("  %d nodes, %d ways kept, %.0f s" % (n_nodes, n_ways, time.time() - t0))

    # (3) the relations, with their member ways' geometry
    n_rels = 0
    for rid, tags, ms in rels:
        out, allpts = [], []
        for t, ref, role in ms:
            g = member_geom.get(ref) if t == "w" else None
            if g is not None:
                pts = [(g[i] / 1e7, g[i + 1] / 1e7) for i in range(0, len(g), 2)]
                allpts += pts
                out.append([t, ref, role, enc(pts)])
            else:
                out.append([t, ref, role, None])
        if not allpts:
            continue
        n_rels += 1
        place(["r", rid, kept(tags), out], bbox(allpts), len(allpts))
    print("  %d relations kept, %d big elements, %.0f s" % (n_rels, len(big), time.time() - t0))

    # (4) the packs: a 0.5 degree cell's tiles, each element once
    region_dir = os.path.join(BUILD, "regions")
    os.makedirs(region_dir, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    cells = {}
    for t in want:
        cells.setdefault(cell_of(*t), []).append(t)
    packs, bigs, total = {}, {}, 0
    for bid, el in big.items():
        meta = write_blob(el)
        bigs[bid] = meta
        total += meta["size"]
    def pack(cell, ts):
        local, els, tiles = {}, [], {}
        for t in sorted(ts):
            refs = []
            for ref in where.get(t, []):
                if isinstance(ref, str):
                    refs.append(ref)
                    continue
                if ref not in local:
                    local[ref] = len(els)
                    els.append(elements[ref])
                refs.append(local[ref])
            tiles[key(*t)] = refs
        obj = {"v": VERSION, "region": region, "cell": cell, "date": date, "tiles": tiles, "elements": els}
        data = gzip.compress(json.dumps(obj, separators=(",", ":"), ensure_ascii=False).encode("utf-8"), 9, mtime=0)
        if len(data) > MAX_PACK and len(ts) > 1:
            # (in four - by the middle row and column of its tiles - each a pack of its own)
            rs, cs = sorted({t[0] for t in ts}), sorted({t[1] for t in ts})
            mr, mc = rs[len(rs) // 2], cs[len(cs) // 2]
            parts = {}
            for t in ts:
                parts.setdefault((t[0] >= mr, t[1] >= mc), []).append(t)
            if len(parts) == 1:   # (one row or column: split along it)
                srt = sorted(ts)
                parts = {0: srt[:len(srt) // 2], 1: srt[len(srt) // 2:]}
            for i, (_, sub) in enumerate(sorted(parts.items(), key=lambda kv: str(kv[0]))):
                pack(cell + "." + str(i), sub)
            return
        meta = save_blob(data)
        meta["date"] = date
        meta["tiles"] = sorted(tiles)
        packs[region + "/" + cell] = meta

    for cell, ts in sorted(cells.items()):
        pack(cell, ts)
    total += sum(p["size"] for p in packs.values())
    sizes = sorted(p["size"] for p in packs.values())
    print("  %d packs, %.1f MB in all (biggest %.1f MB, middle %.2f MB), %d big elements %.1f MB, %.0f s" % (
        len(packs), total / 1e6, sizes[-1] / 1e6, sizes[len(sizes) // 2] / 1e6, len(bigs),
        sum(b["size"] for b in bigs.values()) / 1e6, time.time() - t0))
    with open(os.path.join(region_dir, name + ".json"), "w", encoding="utf-8") as f:
        json.dump({"v": VERSION, "tile": TILE, "region": region, "date": date,
                   "courses": [r for r in found if inside(rings, r[1], r[0])], "made": time.strftime("%Y-%m-%d"), "packs": packs, "big": bigs}, f)
    return packs


def region_courses(pbf, rels):
    """Every golf course in the extract: [lat, lon, n|w|r, id, name], as lib/world-courses.json.gz has
    them (the middle of its outline). Two passes with no node locations: the courses' ways (and
    those of course relations), then where a few of each one's nodes are."""
    golf_rels = {rid: (tags, [ref for t, ref, _ in ms if t == "w"]) for rid, tags, ms in rels if tags.get("leisure") == "golf_course"}
    rel_ways = {w for _, ws in golf_rels.values() for w in ws}
    way_nodes, need = {}, set()
    for o in osmium.FileProcessor(pbf, osmium.osm.WAY):
        if o.id in rel_ways or (o.tags and o.tags.get("leisure") == "golf_course"):
            refs = [n.ref for n in o.nodes]
            refs = refs[::max(1, len(refs) // 12)]
            way_nodes[o.id] = (dict(o.tags) if o.tags.get("leisure") == "golf_course" else None, refs)
            need.update(refs)
    at, nodes = {}, []
    for o in osmium.FileProcessor(pbf, osmium.osm.NODE):
        if o.id in need and o.location.valid():
            at[o.id] = (o.location.lat, o.location.lon)
        if o.tags and o.tags.get("leisure") == "golf_course" and o.location.valid():
            nodes.append([round(o.location.lat, 4), round(o.location.lon, 4), "n", o.id, name_of(dict(o.tags))])

    def middle(refs):
        pts = [at[r] for r in refs if r in at]
        if not pts:
            return None
        b = bbox(pts)
        return round((b[0] + b[2]) / 2, 4), round((b[1] + b[3]) / 2, 4)

    out = nodes
    for wid, (tags, refs) in way_nodes.items():
        if tags is not None:
            m = middle(refs)
            if m:
                out.append([m[0], m[1], "w", wid, name_of(tags)])
    for rid, (tags, ws) in golf_rels.items():
        m = middle([r for w in ws if w in way_nodes for r in way_nodes[w][1]])
        if m:
            out.append([m[0], m[1], "r", rid, name_of(tags)])
    return out


def name_of(tags):
    """As courseName in lib/realdata.js"""
    for k in ("name", "name:en", "official_name", "loc_name", "alt_name", "short_name", "operator", "brand"):
        if tags.get(k):
            return tags[k]
    return ""


def write_blob(obj):
    meta = save_blob(gzip.compress(json.dumps(obj, separators=(",", ":"), ensure_ascii=False).encode("utf-8"), 9, mtime=0))
    meta["date"] = obj.get("date", "") if isinstance(obj, dict) else ""
    return meta


def save_blob(data):
    sha = hashlib.sha1(data).hexdigest()
    path = os.path.join(OUT, sha + ".json.gz")
    if not os.path.exists(path):
        with open(path, "wb") as f:
            f.write(data)
    return {"sha1": sha, "size": len(data)}


def fetch(url, path):
    """Download unless what's here is as new as Geofabrik's (by Last-Modified)."""
    req = urllib.request.Request(url, method="HEAD", headers={"User-Agent": UA})
    with urllib.request.urlopen(req) as r:
        remote = r.headers.get("Last-Modified")
    stamp = path + ".modified"
    if os.path.exists(path) and os.path.exists(stamp) and open(stamp).read() == remote:
        return
    if os.path.exists(path) and not os.path.exists(stamp) and path.endswith(".pbf"):
        # (downloaded by hand: kept, taken as this one)
        open(stamp, "w").write(remote or "")
        return
    print("Downloading %s…" % url)
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req) as r, open(path + ".part", "wb") as f:
        shutil.copyfileobj(r, f, 1 << 20)
    os.replace(path + ".part", path)
    open(stamp, "w").write(remote or "")


# ---------------------------------------------------------------- the index

def write_index():
    """osm-index.json from every region made: each tile in the pack of the newest data that has it."""
    region_dir = os.path.join(BUILD, "regions")
    packs, bigs, tiles, courses = {}, {}, {}, {}
    regions = []
    for n in sorted(os.listdir(region_dir)) if os.path.isdir(region_dir) else []:
        with open(os.path.join(region_dir, n), encoding="utf-8") as f:
            regions.append(json.load(f))
    regions.sort(key=lambda r: r.get("date", ""))
    for r in regions:
        bigs.update(r["big"])
        for c in r.get("courses", []):
            courses[c[2] + str(c[3])] = c
        for pk, meta in r["packs"].items():
            packs[pk] = {k: v for k, v in meta.items() if k != "tiles"}
            for t in meta["tiles"]:
                tiles[t] = pk
    used = set(tiles.values())
    packs = {k: v for k, v in packs.items() if k in used}
    index = {
        "v": VERSION, "made": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), "tileDeg": TILE,
        "credit": "Map data (c) OpenStreetMap contributors, ODbL (openstreetmap.org/copyright)",
        "packs": packs, "big": bigs, "tiles": tiles,
        # (the golf courses in the regions made: [lat, lon, n|w|r, id, name], for the builder's map
        # and to find a course's tiles by its id)
        "courses": sorted(courses.values(), key=lambda c: c[3]),
    }
    path = os.path.join(OUT, "osm-index.json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(index, f, separators=(",", ":"))
    print("osm-index.json: %d tiles in %d packs, %d big elements (%.1f MB to host in all)" % (
        len(tiles), len(packs), len(bigs), (sum(p["size"] for p in packs.values()) + sum(b["size"] for b in bigs.values())) / 1e6))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if "--all" in sys.argv:
        with open(os.path.join(ROOT, "scripts", "osm-regions.txt"), encoding="utf-8") as f:
            args += [l.split("#")[0].strip() for l in f if l.split("#")[0].strip()]
    if args:
        with gzip.open(os.path.join(ROOT, "lib", "world-courses.json.gz"), "rt", encoding="utf-8") as f:
            courses = [(r[0], r[1]) for r in json.load(f)["rows"]]
        for region in args:
            build_region(region, courses)
    write_index()


if __name__ == "__main__":
    main()
