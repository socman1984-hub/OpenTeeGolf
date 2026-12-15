"""Footage for the 0.41 "what's new" video, recorded frame by frame into Saved/Screenshots/vid/<name>/.

    python capture041.py pebble|cassel|storm|all

Uses ../capture.py (the game at a fixed 30 fps step, a timed console script per run).
"""
import glob
import os
import shutil
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from capture import Script, run, ease, lerp, GAME  # noqa: E402

VID = os.path.join(GAME, "Saved", "Screenshots", "vid")
S = 16.0   # (round seconds before recording: the grass and textures streamed in)


def start(s):
    s.at(0.05, "DisableAllScreenMessages")   # (no dev-build warnings over the picture)


def finish(name, s, course, extra, names):
    for n in names:
        shutil.rmtree(os.path.join(VID, n), ignore_errors=True)
    run(name, s, course, extra)
    for n in names:
        print(n, len(glob.glob(os.path.join(VID, n, "*.png"))), "frames")


def pebble():
    s, names = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 7")
    s.at(0.2, "OTG.Round.Time 17.6")
    s.at(S - 2, "OTG.Round.LookAt pin 7000 2600 160")
    # the 7th green from out over the sea, slowly round
    s.per_frame(S, S + 10, lambda u: f"OTG.Round.LookAt pin {lerp(7000, 5200, ease(u)):.0f} {lerp(2600, 1500, ease(u)):.0f} {lerp(160, 215, u):.2f}")
    s.record(S, S + 10, "w_hero"); names.append("w_hero")
    # and from high behind the tee, the hole and the coast
    T = S + 11
    s.per_frame(T, T + 8, lambda u: f"OTG.Round.LookAt pin {lerp(16000, 13000, ease(u)):.0f} {lerp(6000, 4200, ease(u)):.0f} {lerp(20, 45, u):.2f}")
    s.record(T + 0.2, T + 8, "w_hero2"); names.append("w_hero2")
    finish("pebble041", s, "Pebble_Beach_Golf_Course", ["-weather=calm"], names)


def cassel():
    s, names = Script(), []
    start(s)
    # 1. on the tee: the caddie's club under yours, as clubs change
    s.at(S + 2.2, "OTG.Round.Club -1")
    s.at(S + 3.6, "OTG.Round.Club -1")
    s.at(S + 5.0, "OTG.Round.Club 1")
    s.at(S + 5.8, "OTG.Round.Club 1")
    s.record(S, S + 7, "w_tee_caddie"); names.append("w_tee_caddie")
    # 2. a question for the caddie, its answer on the HUD
    A = S + 7.5
    s.at(A + 0.6, "OTG.Caddie.Ask What's the play off this tee?")
    s.record(A, A + 11, "w_caddie_ask"); names.append("w_caddie_ask")
    # 3. the ground tab: a mound, raised ground, a ramp - then all undone (nothing saved)
    G = A + 12
    s.at(G, "OTG.Round.GrassDesigner ground")
    s.at(G + 1.0, "OTG.Ground.Tool mound")
    s.at(G + 1.01, "OTG.Ground.Brush size 24")
    s.at(G + 1.02, "OTG.Ground.Brush mound 4")
    s.at(G + 1.6, "OTG.Ground.Stamp 115 300")
    s.at(G + 3.6, "OTG.Ground.Tool raise")
    s.at(G + 3.61, "OTG.Ground.Brush size 16")
    s.at(G + 4.0, "OTG.Ground.Hold 130 330 2.2")
    s.at(G + 7.0, "OTG.Ground.Tool ramp")
    s.at(G + 7.01, "OTG.Ground.Brush size 10")
    s.at(G + 7.6, "OTG.Ground.Ramp 90 250 90 200")
    s.record(G, G + 11, "w_ground"); names.append("w_ground")
    for k in range(3):
        s.at(G + 11.5 + k * 0.2, "OTG.Ground.Undo")
    s.at(G + 12.4, "OTG.Round.GrassDesigner")
    # 4. the tee shot, with its tracer
    T = G + 13.5
    s.at(T + 0.8, "OTG.Round.TestShot")
    s.record(T, T + 12, "w_shot"); names.append("w_shot")
    # 5. low over the new rough by the green, then high over the stripes
    R = T + 13
    s.at(R - 0.5, "OTG.Round.LookAt pin 2000 170 150")
    s.per_frame(R, R + 8, lambda u: f"OTG.Round.LookAt pin {lerp(2000, 1500, ease(u)):.0f} {lerp(170, 140, u):.0f} {lerp(150, 185, u):.2f}")
    s.record(R, R + 8, "w_rough"); names.append("w_rough")
    U = R + 9
    s.at(U - 0.5, "OTG.Round.LookAt pin 30000 9000 190")
    s.per_frame(U, U + 8, lambda u: f"OTG.Round.LookAt pin {lerp(30000, 24000, ease(u)):.0f} {lerp(9000, 6500, ease(u)):.0f} {lerp(190, 200, u):.2f}")
    s.record(U, U + 8, "w_stripes"); names.append("w_stripes")
    finish("cassel041", s, "Cassel_Hills", ["-weather=breezy"], names)


def storm():
    s, names = Script(), []
    start(s)
    s.record(S, S + 7, "w_storm_tee"); names.append("w_storm_tee")
    s.at(S + 7.8, "OTG.Round.TestShot")
    s.record(S + 7.5, S + 18, "w_storm_shot"); names.append("w_storm_shot")
    finish("storm041", s, "Cassel_Hills", ["-weather=storm"], names)


DUMPS = [os.path.join(GAME, "Saved", "Screenshots", d) for d in ("WindowsEditor", "Windows")]


def clean(name, s, course, seconds, weather="calm"):
    """A run with no HUD (-dumpmovie: every frame dumped; the run quits 1.5 s after its shot), kept as vid/<name>."""
    for d in DUMPS:
        shutil.rmtree(d, ignore_errors=True)
    run(name, s, course, [f"-weather={weather}", "-dumpmovie"])
    files = []
    for d in DUMPS:
        files = files or sorted(glob.glob(os.path.join(d, "MovieFrame*.png")))
    keep = files[-(int(seconds * 30) + 45):-45]
    out = os.path.join(VID, name)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    for i, f in enumerate(keep):
        shutil.move(f, os.path.join(out, f"f{i:05d}.png"))
    for d in DUMPS:
        shutil.rmtree(d, ignore_errors=True)
    print(name, len(keep), "frames")


def orbit(s, t0, t1, d0, d1, h0, h1, y0, y1):
    s.per_frame(t0, t1, lambda u: f"OTG.Round.LookAt pin {lerp(d0, d1, ease(u)):.0f} {lerp(h0, h1, ease(u)):.0f} {lerp(y0, y1, ease(u)):.2f}")


HERO_COURSE = "Majestic_Springs_Golf_Club"   # (never Pebble Beach in the videos: it doesn't look good)


def c_hero(hole=None, name="c_hero"):
    hole = hole or int(os.environ.get("HERO_HOLE", "6"))
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {hole}")
    s.at(0.2, "OTG.Round.Time 17.6")
    s.at(S - 2, "OTG.Round.LookAt pin 7000 2600 160")
    orbit(s, S, S + 12, 7000, 5000, 2600, 1400, 160, 222)
    clean(name, s, HERO_COURSE, 12)


def c_end():
    s = Script()
    s.at(0.1, "OTG.Round.Hole 18")
    s.at(0.2, "OTG.Round.Time 17.9")
    s.at(S - 2, "OTG.Round.LookAt pin 9000 3500 250")
    orbit(s, S, S + 16, 9000, 6000, 3500, 2200, 250, 310)
    clean("c_end", s, "Pebble_Beach_Golf_Course", 16)


def c_rough():
    s = Script()
    s.at(S - 2, "OTG.Round.LookAt pin 2000 170 150")
    orbit(s, S, S + 9, 2000, 1400, 170, 130, 150, 190)
    clean("c_rough", s, "Cassel_Hills", 9, "breezy")


def c_stripes():
    s = Script()
    s.at(S - 2, "OTG.Round.LookAt pin 30000 9000 190")
    orbit(s, S, S + 9, 30000, 23000, 9000, 6000, 190, 200)
    clean("c_stripes", s, "Cassel_Hills", 9, "breezy")


def in_rough():
    s, names = Script(), []
    start(s)
    s.at(S - 1, "OTG.Round.Aim 13")
    s.at(S, "OTG.Round.TestShot")
    s.record(S, S + 10, "w_to_rough"); names.append("w_to_rough")
    s.at(S + 13, "OTG.Round.Continue")
    R = S + 17
    for k, d in enumerate((1, 1, 1, 1, 1)):
        s.at(R + 2.0 + k * 1.3, f"OTG.Round.Club {d}")
    s.record(R, R + 10.5, "w_rough_lie"); names.append("w_rough_lie")
    finish("rough041", s, "Cassel_Hills", ["-weather=breezy"], names)


if __name__ == "__main__":
    which = sys.argv[1] if len(sys.argv) > 1 else "all"
    if which == "herotry":   # (python capture041.py herotry 1 4 9: a flyover of each hole, as vid/hero_try<n>)
        for h in sys.argv[2:]:
            c_hero(int(h), f"hero_try{h}")
        sys.exit()
    for name, fn in (("pebble", pebble), ("cassel", cassel), ("storm", storm),
                     ("hero", c_hero), ("end", c_end), ("rough", c_rough), ("stripes", c_stripes), ("inrough", in_rough)):
        if which == name or (which == "all" and name in ("pebble", "cassel", "storm")) or (which == "clean" and name in ("hero", "end", "rough", "stripes")):
            fn()
