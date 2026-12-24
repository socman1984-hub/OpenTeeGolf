"""Put the OpenTeeGolf Unreal release (built by make_release.ps1) on GitHub, for its updater.

    python unreal/publish_release.py            (publish dist/OpenTeeGolf-Unreal-<version>-win-x64)
    python unreal/publish_release.py --dry-run  (say what would go up, change nothing)

Needs the GitHub CLI, signed in (gh auth login). Each release is tagged unreal-v<version>, and is
never marked "latest" (the web version's releases share the repository, and its website links to
the latest one).

What goes up:
- each file of the game that no earlier release already has, named by its SHA-1 - so an update
  uploads only what changed, and the game downloads only that;
- manifest.json: every file with its size, SHA-1 and download address (an earlier release's, for
  files that haven't changed);
- the installer, BigSplashGolf-Setup-<version>.exe (Inno Setup, unreal/installer/OpenTeeGolf.iss),
  and a starter zip: the game without its scenery (pakchunk1 on: too big for one file on
  GitHub). Installed or unzipped and started, the game finds the scenery listed and missing and
  downloads it.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def find_gh():
    """The GitHub CLI: on the path, or where its installer puts it (a terminal opened before it was
    installed doesn't have it on the path yet)"""
    for p in (shutil.which("gh"), os.path.join(os.environ.get("ProgramFiles", r"C:\Program Files"), "GitHub CLI", "gh.exe"),
              os.path.join(os.environ.get("LOCALAPPDATA", ""), "Programs", "GitHub CLI", "gh.exe")):
        if p and os.path.exists(p):
            return p
    return None


GH = find_gh()


def gh(*args, capture=True):
    """gh, its output read (capture=False: echoed as well). Past GitHub's API limit (5000 calls an
    hour: a release of a few thousand files uses it up - each upload is two) it waits for the limit
    to reset and goes on; any other failure is tried twice more, a minute apart (an upload batch
    once failed with no reason given)"""
    import time
    tries = 0
    while True:
        r = subprocess.run([GH, *args], cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if not capture and r.stdout:
            print(r.stdout, end="", flush=True)
        if r.returncode == 0:
            return r.stdout
        err = (r.stderr or r.stdout or "").strip()
        # (past the limit gh can say only "release not found": the limit itself is asked - free)
        left, reset = 1, 0
        try:
            q = subprocess.run([GH, "api", "rate_limit", "-q", ".resources.core | \"\\(.remaining) \\(.reset)\""], cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
            left, reset = (int(v) for v in q.stdout.split())
        except Exception:
            pass
        if "rate limit" in err.lower() or left == 0:
            wait = max(60, reset - int(time.time()) + 30) if reset else 120
            print("(GitHub's API limit reached: waiting %d min for it to reset)" % (wait // 60 + 1), flush=True)
            time.sleep(wait)
            continue
        tries += 1
        if tries >= 3:
            raise RuntimeError("gh %s failed: %s" % (" ".join(args[:3]), err[:2000]))
        print("(gh %s failed, trying again in a minute: %s)" % (" ".join(args[:3]), err[:300]), flush=True)
        time.sleep(60)


MAX_ON_RELEASE = 950   # (new files on the release itself; GitHub's limit is 1000 assets)
MAX_ON_EXTRA = 990     # (on each companion pre-release: -files2, -files3, ...)


def scenery(path):
    name = os.path.basename(path)
    return name.startswith("pakchunk") and not name.startswith("pakchunk0")


def whats_new(version):
    # (this version's changes from release/WHATS_NEW.md: the "- [New] ..." lines under "## <version> - <date>",
    # each label's under a heading of its own)
    heads = {"News": "About the game", "New": "New", "Improved": "Improved", "Fixed": "Fixed"}
    parts, inside = {k: [] for k in heads}, False
    with open(os.path.join(ROOT, "unreal", "release", "WHATS_NEW.md"), encoding="utf-8") as fh:
        for line in fh:
            if line.startswith("## "):
                inside = line[3:].split(" - ")[0].strip() == version
            elif inside and line.startswith("- "):
                m = re.match(r"- \[(\w+)\] (.*)", line.rstrip())
                if not m or m[1] not in heads:
                    sys.exit("release/WHATS_NEW.md, %s: a change without a label (News, New, Improved or Fixed): %s" % (version, line.strip()[:80]))
                parts[m[1]].append("- " + m[2])
    return "\n\n".join("### %s\n%s" % (heads[k], "\n".join(v)) for k, v in parts.items() if v)


def main():
    dry = "--dry-run" in sys.argv
    version = json.load(open(os.path.join(ROOT, "package.json"), encoding="utf-8"))["version"]
    name = "OpenTeeGolf-Unreal-%s-win-x64" % version
    stage = os.path.join(ROOT, "dist", name)
    original = open(os.path.join(stage, "manifest.json"), encoding="utf-8").read()
    manifest = json.loads(original)
    if manifest["version"] != version:
        sys.exit("dist/%s is %s, package.json says %s: run make_release.ps1 again" % (name, manifest["version"], version))
    repo, tag = manifest["repo"], "unreal-v" + version
    if not GH:
        if not dry:
            sys.exit("The GitHub CLI isn't installed: https://cli.github.com, then gh auth login")
        print("(no GitHub CLI: a dry run as if this were the first release)")
        releases = []
    else:
        gh("auth", "status")
        releases = json.loads(gh("release", "list", "--limit", "100", "--json", "tagName,isDraft,isPrerelease"))
    if any(r["tagName"] == tag and not r["isDraft"] for r in releases):
        sys.exit("%s is already on GitHub: raise the version in package.json for a new release" % tag)

    # what the earlier releases already hold (the newest Unreal one's file list)
    known = {}
    earlier = [r["tagName"] for r in releases if r["tagName"].startswith("unreal-v") and not r["isDraft"] and not r["isPrerelease"]]
    tmp = tempfile.mkdtemp(prefix="otg_publish_")
    if earlier:
        gh("release", "download", earlier[0], "-p", "manifest.json", "-D", tmp)
        for f in json.load(open(os.path.join(tmp, "manifest.json"), encoding="utf-8"))["files"]:
            if f.get("url"):
                known[f["sha1"]] = f["url"]
        os.remove(os.path.join(tmp, "manifest.json"))

    up = os.path.join(tmp, "up")
    os.makedirs(up)
    # (GitHub holds at most 1000 files a release: past MAX_ON_RELEASE new ones - with the installer,
    # the starter zip and manifest.json - the rest go on a companion pre-release, EXTRA; the manifest
    # gives each file's own address, and the game's updater skips pre-releases)
    # (each companion holds MAX_ON_EXTRA: a release that changes a lot of files - 0.41.0's 3900 - needs
    # several, -files2, -files3 and on; one alone filled at 1000 and the upload stopped)
    def extra_of(n):   # (the companion of the n-th new file past the release's own)
        k = (n - MAX_ON_RELEASE) // MAX_ON_EXTRA
        return tag + "-files%d" % (k + 2), os.path.join(tmp, "extra%d" % (k + 2))
    new_shas = []
    new_bytes = reused = 0
    for f in manifest["files"]:
        if f["sha1"] in known:
            f["url"] = known[f["sha1"]]
            reused += 1
            continue
        if f["sha1"] not in new_shas:
            new_shas.append(f["sha1"])
        n = new_shas.index(f["sha1"])
        on_tag, folder = extra_of(n) if n >= MAX_ON_RELEASE else (tag, up)
        os.makedirs(folder, exist_ok=True)
        f["url"] = "https://github.com/%s/releases/download/%s/%s" % (repo, on_tag, f["sha1"])
        dest = os.path.join(folder, f["sha1"])
        if not os.path.exists(dest):
            src = os.path.join(stage, f["path"])
            try:
                os.link(src, dest)            # (no copy of gigabytes: the same file)
            except OSError:
                shutil.copyfile(src, dest)
            new_bytes += f["size"]
    with open(os.path.join(stage, "manifest.json"), "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=1)
    shutil.copyfile(os.path.join(stage, "manifest.json"), os.path.join(up, "manifest.json"))

    # the starter zip: everything but the scenery (Windows' own tar writes zips)
    starter = os.path.join(up, name + ".zip")
    excludes = [x for f in manifest["files"] if scenery(f["path"]) for x in ("--exclude", name + "/" + f["path"])]
    subprocess.run([os.path.join(os.environ["SystemRoot"], "System32", "tar.exe"), "-a", "-c", "-f", starter, *excludes, "-C", os.path.dirname(stage), name], check=True)
    if os.path.getsize(starter) >= 2 * 1024 ** 3:
        sys.exit("The starter zip is over 2 GB")

    # the installer, with this manifest (so a fresh install knows where to download the scenery)
    iscc = os.path.join(os.environ["LOCALAPPDATA"], "Programs", "Inno Setup 6", "ISCC.exe")
    if not os.path.exists(iscc):
        sys.exit("No Inno Setup 6 (jrsoftware.org): the installer can't be built")
    subprocess.run([iscc, "/Q", "/DVersion=" + version, "/DSource=" + stage, "/DOutDir=" + up,
                    os.path.join(HERE, "installer", "OpenTeeGolf.iss")], check=True)
    setup = os.path.join(up, "BigSplashGolf-Setup-%s.exe" % version)
    if os.path.getsize(setup) >= 2 * 1024 ** 3:
        sys.exit("The installer is over 2 GB")

    files = sorted(os.listdir(up))
    extras = []   # (each companion: its tag, its folder, its files)
    k = 2
    while os.path.isdir(os.path.join(tmp, "extra%d" % k)):
        extras.append((tag + "-files%d" % k, os.path.join(tmp, "extra%d" % k), sorted(os.listdir(os.path.join(tmp, "extra%d" % k)))))
        k += 1
    extra = [f for e in extras for f in e[2]]
    print("%s: %d files to upload (%.2f GB; %d of them on %s), %d already on earlier releases; installer %.0f MB, starter zip %.0f MB"
          % (tag, len(files) - 3 + len(extra), new_bytes / 1024 ** 3, len(extra), ", ".join(e[0] for e in extras) or "no companion", reused, os.path.getsize(setup) / 1024 ** 2, os.path.getsize(starter) / 1024 ** 2))
    if dry:
        # (the release folder as it was: a dry run changes nothing)
        with open(os.path.join(stage, "manifest.json"), "w", encoding="utf-8") as fh:
            fh.write(original)
        print("(dry run: nothing published; the files are in %s)" % up)
        return
    notes = ("Big Splash Golf for Unreal Engine %s.\n\nNew here: download BigSplashGolf-Setup-%s.exe and run it (no admin needed; "
             "Windows may say it protected your PC: More info, Run anyway). Or download %s.zip, unzip it anywhere and run "
             "OpenTeeGolf.exe. On its first start the game downloads its scenery (about 4.5 GB) and restarts.\n\n"
             "Already have it: the game updates itself (it checks when it starts)." % (version, version, name))
    changes = whats_new(version)
    if changes:
        notes = "## What's new\n\n" + changes + "\n\n" + notes
    else:
        print("(release/WHATS_NEW.md has no part for %s: the release says only how to install it)" % version)
    # (picking up a publish that stopped part way: a release already there, a draft too, isn't made
    # again, and the files already on it aren't sent again)
    all_releases = json.loads(gh("api", "repos/%s/releases?per_page=100" % repo, "--paginate", "--slurp"))
    all_releases = [x for page in all_releases for x in page] if all_releases and isinstance(all_releases[0], list) else all_releases
    by_tag = {x["tag_name"]: x for x in all_releases}
    def create(t, *args):
        if t in by_tag:
            print("(%s is already there: carrying on with it)" % t, flush=True)
        else:
            gh("release", "create", t, *args, capture=False)
            by_tag[t] = None
    def already(t):
        x = by_tag.get(t)
        if x is None:
            x = next((y for y in json.loads(gh("api", "repos/%s/releases?per_page=100" % repo)) if y["tag_name"] == t), None)
        if not x:
            return {}
        pages = json.loads(gh("api", "repos/%s/releases/%d/assets?per_page=100" % (repo, x["id"]), "--paginate", "--slurp"))
        return {a["name"]: a for page in pages for a in page}
    def whole(a, path):
        # (an upload cut short leaves an asset that's listed but not "uploaded", and GitHub later
        # drops it: counted as there, 0.41.0 went out with six files missing and the update failed)
        return a is not None and a.get("state") == "uploaded" and a.get("size") == os.path.getsize(path)
    def upload(t, folder, names):
        assets = already(t)
        have = {n for n in names if whole(assets.get(n), os.path.join(folder, n))}
        if have:
            print("%s: %d of its %d files already there" % (t, len([n for n in names if n in have]), len(names)), flush=True)
        names = [n for n in names if n not in have]
        # (in batches: Windows' command line holds about 32,000 characters)
        for i in range(0, len(names), 100):
            gh("release", "upload", t, *[os.path.join(folder, f) for f in names[i:i + 100]], "--clobber", capture=False)
            print("%s: uploaded %d of %d" % (t, min(i + 100, len(names)), len(names)), flush=True)
        # every file whole on GitHub before going on (the manifest must never name a missing one)
        for attempt in range(3):
            assets = already(t)
            bad = [n for n in names if not whole(assets.get(n), os.path.join(folder, n))]
            if not bad:
                return
            print("%s: %d files not whole on GitHub, sending them again" % (t, len(bad)), flush=True)
            for i in range(0, len(bad), 100):
                gh("release", "upload", t, *[os.path.join(folder, f) for f in bad[i:i + 100]], "--clobber", capture=False)
        sys.exit("%s: files still not whole on GitHub after three tries - the manifest isn't published" % t)
    # the companion first (published as a pre-release, so its addresses work), then the release
    for extra_tag, extra_up, extra in extras:
        create(extra_tag, "--title", "Big Splash Golf for Unreal %s (more files)" % version, "--notes",
           "Files of Big Splash Golf for Unreal %s that didn't fit on its release (GitHub holds 1000 a release). Download the game from %s." % (version, tag),
           "--prerelease", "--latest=false", "--draft")
        upload(extra_tag, extra_up, extra)
        gh("release", "edit", extra_tag, "--draft=false", "--prerelease", "--latest=false", capture=False)
    # (a draft while its files go up: the game's updater skips drafts, so it never finds a release half there)
    create(tag, "--title", "Big Splash Golf for Unreal %s" % version, "--notes", notes, "--latest=false", "--draft")
    # (manifest.json last, so the game's updater never reads one whose files aren't up yet)
    upload(tag, up, [f for f in files if f != "manifest.json"])
    gh("release", "upload", tag, os.path.join(up, "manifest.json"), "--clobber", capture=False)
    gh("release", "edit", tag, "--draft=false", "--latest", capture=False)
    shutil.rmtree(tmp, ignore_errors=True)
    print("Published %s" % tag)


if __name__ == "__main__":
    main()
