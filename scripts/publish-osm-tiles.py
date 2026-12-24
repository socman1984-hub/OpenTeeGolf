"""Put the OpenStreetMap map tiles (made by scripts/osm-tiles.py) on GitHub, for the course helper
(lib/osmtiles.js) to download.

    python scripts/publish-osm-tiles.py            (upload what's new, then the index)
    python scripts/publish-osm-tiles.py --dry-run  (say what would go up, change nothing)
    python scripts/publish-osm-tiles.py --prune    (and then delete files the index no longer names)

The files go on pre-releases tagged osm-data, osm-data-2, osm-data-3... (GitHub takes 1000 files a
release; pre-releases, so the game's updater and the website's "latest" never pick them). Each file
is named by its SHA-1, so one already up isn't sent again. The index (osm-index.json, on osm-data)
goes up last, with every file's own download address: a player never gets an index naming a file
that isn't there yet. With --prune, files of older tiles go after it, so a player midway through
a build with the old index may find one gone: their helper asks Overpass for that once.

Map data (c) OpenStreetMap contributors, under the ODbL: said on each release.
"""
import json
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "unreal"))
from publish_release import gh, GH  # noqa: E402  (the GitHub CLI, with its waits and retries)

OUT = os.path.join(ROOT, "data", "osm-build", "out")
TAG = "osm-data"
PER_RELEASE = 990
NOTES = ("OpenStreetMap map data for Big Splash Golf's course builder, so building a course needn't ask the "
         "public Overpass servers. Made from Geofabrik's extracts by scripts/osm-tiles.py.\n\n"
         "Map data (c) OpenStreetMap contributors, available under the Open Database License (ODbL): "
         "https://www.openstreetmap.org/copyright")


def main():
    dry = "--dry-run" in sys.argv
    if not GH:
        sys.exit("The GitHub CLI isn't installed: https://cli.github.com, then gh auth login")
    repo = gh("repo", "view", "--json", "nameWithOwner", "-q", ".nameWithOwner").strip()
    with open(os.path.join(OUT, "osm-index.json"), encoding="utf-8") as f:
        index = json.load(f)
    metas = list(index["packs"].values()) + list(index["big"].values())

    # what's up already, release by release
    rels = [r for page in json.loads(gh("api", "repos/%s/releases?per_page=100" % repo, "--paginate", "--slurp")) for r in page]
    ours = sorted((r for r in rels if r["tag_name"] == TAG or r["tag_name"].startswith(TAG + "-")),
                  key=lambda r: 1 if r["tag_name"] == TAG else int(r["tag_name"].rsplit("-", 1)[1]))
    where = {}   # file name -> tag
    count = {}
    for r in ours:
        names = [a["name"] for page in json.loads(gh("api", "repos/%s/releases/%d/assets?per_page=100" % (repo, r["id"]), "--paginate", "--slurp")) for a in page]
        count[r["tag_name"]] = len(names)
        for n in names:
            where.setdefault(n, r["tag_name"])

    todo = [m for m in metas if m["sha1"] + ".json.gz" not in where]
    size = sum(m["size"] for m in todo)
    print("%d files in the index, %d up already, %d to upload (%.1f MB)" % (len(metas), len(metas) - len(todo), len(todo), size / 1e6))
    if dry:
        return

    def ensure(tag):
        if tag in count:
            return
        title = "OpenStreetMap map tiles" + ("" if tag == TAG else " (" + tag[len(TAG) + 1:] + ")")
        gh("release", "create", tag, "--prerelease", "--title", title, "--notes", NOTES, "--target", "main")
        count[tag] = 0

    def room():
        n = 1
        while True:
            tag = TAG if n == 1 else "%s-%d" % (TAG, n)
            ensure(tag)
            if count[tag] < PER_RELEASE:
                return tag
            n += 1

    batch = []
    for i, m in enumerate(todo):
        batch.append(m)
        tag = room()
        if len(batch) >= 50 or count[tag] + len(batch) >= PER_RELEASE or i == len(todo) - 1:
            gh("release", "upload", tag, *[os.path.join(OUT, x["sha1"] + ".json.gz") for x in batch], "--clobber")
            for x in batch:
                where[x["sha1"] + ".json.gz"] = tag
            count[tag] += len(batch)
            print("  %d / %d" % (i + 1, len(todo)), flush=True)
            batch = []

    # the index, with every file's address, last
    for m in metas:
        m["url"] = "https://github.com/%s/releases/download/%s/%s.json.gz" % (repo, where[m["sha1"] + ".json.gz"], m["sha1"])
    tmp = os.path.join(tempfile.mkdtemp(), "osm-index.json")
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(index, f, separators=(",", ":"))
    ensure(TAG)
    gh("release", "upload", TAG, tmp, "--clobber")
    print("osm-index.json up: https://github.com/%s/releases/download/%s/osm-index.json" % (repo, TAG))

    if "--prune" in sys.argv:
        keep = {m["sha1"] + ".json.gz" for m in metas} | {"osm-index.json"}
        gone = [(n, t) for n, t in where.items() if n not in keep]
        for n, t in gone:
            gh("release", "delete-asset", t, n, "--yes")
        print("%d files of older tiles deleted" % len(gone))


if __name__ == "__main__":
    main()
