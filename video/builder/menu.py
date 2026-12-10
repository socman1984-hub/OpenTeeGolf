"""Menu, builder and course editor runs (no round): an exec file of OTG.Later timers through -ExecCmds.

    python menu.py <name>
"""
import os, shutil, subprocess, sys, glob
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from capture import Script, EXE, UPROJECT, GAME, EXEC_DIR

SHOTS = os.path.join(GAME, "Saved", "Screenshots")
VID = os.path.join(SHOTS, "vid")
HOLE1 = "99,97"      # (hole 1's green, course metres: where -editortestall draws)
ISLAND = "490,-900"  # (the island green, 17 on the Stadium course)


def launch(name, script, extra=(), timeout=1500, pre=""):
    fname = f"otg_vid_{name}.txt"
    script.write(os.path.join(GAME, "Binaries", fname))
    args = [EXE, UPROJECT, "-game", "-ini:GameUserSettings:[OpenTeeGolf]:Cartoon=False", "-windowed",
            "-ResX=1920", "-ResY=1080", "-nosound", "-noupdate", "-dpcvars=zen.indicator.show=0",
            f"-ExecCmds={pre}exec {EXEC_DIR}{fname}"] + list(extra)
    print(" ".join(args), flush=True)
    try:
        subprocess.run(args, cwd=GAME, timeout=timeout)
    except subprocess.TimeoutExpired:
        print("timed out", flush=True)
        subprocess.run(["taskkill", "/F", "/IM", "UnrealEditor.exe"])
    subprocess.run(["taskkill", "/F", "/IM", "LiveCodingConsole.exe"], capture_output=True)


def take(src, dst):
    p = os.path.join(SHOTS, src + ".png")
    if os.path.exists(p):
        os.makedirs(os.path.join(VID, "bx"), exist_ok=True)
        shutil.copy(p, os.path.join(VID, "bx", dst + ".png"))
        print("took", dst)
    else:
        print("MISSING", src)


def editor_tab(tab, at, zoom, name, more=()):
    """A still of one editor tab (the test's own editor_open shot)."""
    s = Script()
    s.at(600, "quit")
    p = os.path.join(SHOTS, "editor_open.png")
    if os.path.exists(p): os.remove(p)
    launch(name, s, pre="OTG.Menu.Edit TPC_Sawgrass, ", extra=["-editortest=TPC_Sawgrass", f"-editortesttab={tab}",
                     f"-editortestat={at}", f"-editortestzoom={zoom}"] + list(more))
    take("editor_open", name)


def world():
    s = Script()
    s.at(900, "quit")
    launch("world", s, ["-buildertest=world"])
    for k in ("world", "ohio", "near"):
        take(f"builder_{k}", f"builder_{k}")


def search(q="Whistling+Straits"):
    s = Script()
    s.at(900, "quit")
    launch("search", s, [f"-buildertest={q}"])
    take("builder_picked", "builder_picked")


def edit_all():
    """The editor's own test of every tool: a bunker by hole 1's green, a tree, a tall grass stroke, a
    found tree removed (then two undone), saved. Every frame recorded while it works."""
    out = os.path.join(VID, "edit_all")
    shutil.rmtree(out, ignore_errors=True)
    s = Script()
    s.record(4.0, 4.0 + 75, "edit_all")
    s.at(200, "quit")
    for f in ("editor_open", "editor_fixed"):
        p = os.path.join(SHOTS, f + ".png")
        if os.path.exists(p): os.remove(p)
    launch("edit_all", s, pre="OTG.Menu.Edit TPC_Sawgrass, ", extra=["-editortest=TPC_Sawgrass", "-editortesttab=1",
                           f"-editortestat={HOLE1}", "-editortestzoom=3.5", "-editortestall", "-benchmark", "-fps=30"])
    take("editor_open", "edit_before")
    take("editor_fixed", "edit_after")
    print(len(glob.glob(os.path.join(out, "*.png"))), "frames")


RUNS = {
    "world": world, "search": search, "edit_all": edit_all,
    "ed_hole": lambda: editor_tab(0, HOLE1, 2.2, "ed_hole"),
    "ed_shapes": lambda: editor_tab(1, ISLAND, 3, "ed_shapes"),
    "ed_trees": lambda: editor_tab(2, ISLAND, 2.2, "ed_trees"),
    "ed_tall": lambda: editor_tab(3, ISLAND, 2.2, "ed_tall"),
    "ed_course": lambda: editor_tab(4, ISLAND, 1.2, "ed_course"),
    "ed_grass": lambda: editor_tab(5, ISLAND, 2.2, "ed_grass", ["-editortestopen=fairway"]),
}

if __name__ == "__main__":
    for n in sys.argv[1:]:
        RUNS[n]()
