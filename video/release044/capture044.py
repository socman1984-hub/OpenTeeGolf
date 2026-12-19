"""Footage for the 0.44 "what's new" video, recorded frame by frame into Saved/Screenshots/vid/<name>/.

    python capture044.py explore|round|hero|scenery|banff|menus

Uses ../capture.py (the game at a fixed 30 fps step, a timed console script per run). Never Pebble Beach.
"""
import glob
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from capture import Script, run, ease, lerp, GAME, EXE, UPROJECT  # noqa: E402

VID = os.path.join(GAME, "Saved", "Screenshots", "vid")
S = 16.0   # (round seconds before recording: the grass and textures streamed in)
COURSE = "Majestic_Springs_Golf_Club"
HOLE = int(os.environ.get("HOLE", "6"))
DUMPS = [os.path.join(GAME, "Saved", "Screenshots", d) for d in ("WindowsEditor", "Windows")]


def start(s):
    s.at(0.05, "DisableAllScreenMessages")


def finish(name, s, course, extra, names):
    for n in names:
        shutil.rmtree(os.path.join(VID, n), ignore_errors=True)
    run(name, s, course, extra)
    for n in names:
        print(n, len(glob.glob(os.path.join(VID, n, "*.png"))), "frames")


def clean(name, s, course, seconds, weather="calm", extra=()):
    """A run with no HUD (-dumpmovie: every frame dumped), the last `seconds` before its end kept as vid/<name>."""
    for d in DUMPS:
        shutil.rmtree(d, ignore_errors=True)
    run(name, s, course, [f"-weather={weather}", "-dumpmovie", *extra])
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


def orbit_at(s, t0, t1, xyz, d0, d1, h0, h1, y0, y1):
    p = "pin" if xyz == "pin" else " ".join(f"{v:.0f}" for v in xyz)
    s.per_frame(t0, t1, lambda u: f"OTG.Round.LookAt {p} {lerp(d0, d1, ease(u)):.0f} {lerp(h0, h1, ease(u)):.0f} {lerp(y0, y1, ease(u)):.2f}")


def explore():
    """Stills from the tee of a few holes (HUD and all), to find what to film: vid/explore/h<n>."""
    s = Script()
    start(s)
    t = S
    for h in (1, 3, 6, 9, 12, 15):
        s.at(t, f"OTG.Round.Hole {h}")
        s.at(t + 12, f"OTG.Shot vid/explore/h{h}")
        t += 14
    shutil.rmtree(os.path.join(VID, "explore"), ignore_errors=True)
    run("explore044", s, COURSE, ["-weather=calm", "-puttautoaim", "-gimmes"])


def round_():
    """On the tee (the caddie's club and aim), the drive, then putts with the aim line and the gimme circle."""
    s, names = Script(), []
    start(s)
    s.at(0.1, f"OTG.Round.Hole {HOLE}")
    s.at(0.2, "OTG.Round.Time 16.8")
    s.record(S, S + 6, "w_tee"); names.append("w_tee")
    T = S + 6.5
    s.at(T + 0.8, "OTG.Round.TestShot")
    s.record(T, T + 13, "w_drive"); names.append("w_drive")
    P = T + 14
    for k in range(4):
        s.at(P - 0.6, "OTG.Round.Continue")
        s.at(P, "OTG.Round.Drop 10")
        s.record(P + 3, P + 7, f"w_putt_aim{k}"); names.append(f"w_putt_aim{k}")
        s.at(P + 7.2, "OTG.Round.TestShot")
        s.record(P + 7, P + 16, f"w_putt{k}"); names.append(f"w_putt{k}")
        P += 18
    finish("round044", s, COURSE, ["-weather=calm", "-puttautoaim", "-gimmes"], names)


def round2():
    """For the crowd: hole 6's approach after the drive, and two tries at hole 1's pond with a long iron."""
    s, names = Script(), []
    start(s)
    s.at(0.1, f"OTG.Round.Hole {HOLE}")
    s.at(0.2, "OTG.Round.Time 16.8")
    s.at(S, "OTG.Round.TestShot")
    s.at(S + 12, "OTG.Round.Continue")
    A = S + 17
    s.record(A, A + 14, "w_approach"); names.append("w_approach")
    s.at(A + 1.0, "OTG.Round.TestShot")
    W = A + 16
    for k, aim in enumerate((-4, -8)):
        s.at(W, "OTG.Round.Hole 1")
        for j in range(3):
            s.at(W + 8 + j * 0.3, "OTG.Round.Club -1")
        s.at(W + 9.2, f"OTG.Round.Aim {aim}")
        s.record(W + 10, W + 24, f"w_water{k}"); names.append(f"w_water{k}")
        s.at(W + 11, "OTG.Round.TestShot")
        W += 26
    finish("round2_044", s, COURSE, ["-weather=calm"], names)


def round3():
    """For the crowd again: a 7 iron at hole 1's pond, twice; chips on hole 6 from 20, 30 and 40 yards."""
    s, names = Script(), []
    start(s)
    W = 1.0
    for k, aim in enumerate((-4, -7)):
        s.at(W, "OTG.Round.Hole 1")
        for j in range(6):
            s.at(W + 8 + j * 0.3, "OTG.Round.Club -1")
        s.at(W + 10.2, f"OTG.Round.Aim {aim}")
        s.record(W + 11, W + 25, f"w_water{k + 2}"); names.append(f"w_water{k + 2}")
        s.at(W + 12, "OTG.Round.TestShot")
        W += 27
    s.at(W, f"OTG.Round.Hole {HOLE}")
    C = W + 9
    for k, yd in enumerate((20, 30, 40)):
        s.at(C, f"OTG.Round.Drop {yd}")
        s.record(C + 2, C + 14, f"w_chip{k}"); names.append(f"w_chip{k}")
        s.at(C + 3, "OTG.Round.TestShot")
        C += 15
    finish("round3_044", s, COURSE, ["-weather=calm", "-gimmes"], names)


def banff2():
    """Banff without the HUD: high over the 15th, slowly round, the woods climbing the mountains."""
    s = Script()
    s.at(0.1, "OTG.Round.Hole 15")
    s.at(0.2, "OTG.Round.Time 16.0")
    s.at(S - 2, "OTG.Round.LookAt pin 9000 2500 350")
    orbit_at(s, S, S + 9, "pin", 9000, 7000, 2500, 1800, 350, 400)
    clean("c_banff", s, "The_Fairmont_Banff_Springs_Golf_Course", 9)


def banff3():
    """Banff, low and level so the mountains stand behind: the 15th and the 1st, slowly round."""
    s, segs = Script(), []
    s.at(0.1, "OTG.Round.Hole 15")
    s.at(0.2, "OTG.Round.Time 16.0")
    s.at(S - 2, "OTG.Round.LookAt pin 6500 700 350")
    orbit_at(s, S, S + 9, "pin", 6500, 5200, 700, 600, 350, 385); segs.append(("c_banff_a", S, S + 9))
    T = S + 10
    s.at(T - 9, "OTG.Round.Hole 1")
    s.at(T - 8.9, "OTG.Round.Time 16.0")
    s.at(T - 1.5, "OTG.Round.LookAt pin 6500 700 0")
    orbit_at(s, T, T + 9, "pin", 6500, 5200, 700, 600, 0, 35); segs.append(("c_banff_b", T, T + 9))
    clean_multi("banff3_044", s, "The_Fairmont_Banff_Springs_Golf_Course", segs, "calm")


def coast():
    """Pebble Beach, only for the coast: the 7th from out over the sea, and the 8th's cliffs."""
    s, segs = Script(), []
    s.at(0.1, "OTG.Round.Hole 7")
    s.at(0.2, "OTG.Round.Time 17.0")
    s.at(S - 2, "OTG.Round.LookAt pin 6000 1400 170")
    orbit_at(s, S, S + 8, "pin", 6000, 4800, 1400, 1000, 170, 205); segs.append(("c_coast_a", S, S + 8))
    T = S + 10
    s.at(T - 9, "OTG.Round.Hole 8")
    s.at(T - 8.9, "OTG.Round.Time 17.0")
    s.at(T - 1.5, "OTG.Round.LookAt pin 7000 1600 120")
    orbit_at(s, T, T + 8, "pin", 7000, 5600, 1600, 1200, 120, 160); segs.append(("c_coast_b", T, T + 8))
    clean_multi("coast044", s, "Pebble_Beach_Golf_Course", segs, "calm")


def hero():
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {HOLE}")
    s.at(0.2, "OTG.Round.Time 17.6")
    s.at(S - 2, "OTG.Round.LookAt pin 7000 2600 160")
    orbit_at(s, S, S + 12, "pin", 7000, 5000, 2600, 1400, 160, 222)
    clean("c_hero", s, COURSE, 12)


def clean_multi(tag, s, course, segs, weather="calm", extra=()):
    """A run with no HUD (-dumpmovie), cut into segs [(name, t0, t1)] by round time, counted back from its end."""
    for d in DUMPS:
        shutil.rmtree(d, ignore_errors=True)
    end = s.end
    run(tag, s, course, [f"-weather={weather}", "-dumpmovie", *extra])
    files = []
    for d in DUMPS:
        files = files or sorted(glob.glob(os.path.join(d, "MovieFrame*.png")))
    n = len(files)
    for name, t0, t1 in segs:
        a, b = n - 45 - int((end - t0) * 30), n - 45 - int((end - t1) * 30)
        out = os.path.join(VID, name)
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        for i, f in enumerate(files[max(0, a):b]):
            shutil.copy(f, os.path.join(out, f"f{i:05d}.png"))
        print(name, b - max(0, a), "frames")
    for d in DUMPS:
        shutil.rmtree(d, ignore_errors=True)


def scenery():
    """Majestic Springs, no HUD: the 1st tee's sign and furniture, a green's bunkers, the woods far off."""
    s, segs = Script(), []
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 16.5")
    sign = (96829, 142872, 1600)
    s.at(S - 2, f"OTG.Round.LookAt {sign[0]} {sign[1]} {sign[2]} 900 220 20")
    orbit_at(s, S, S + 8, sign, 900, 700, 220, 160, 20, 75); segs.append(("c_teesign", S, S + 8))
    T = S + 9
    s.at(T - 1.5, f"OTG.Round.LookAt {sign[0]} {sign[1]} {sign[2]} 2600 700 200")
    orbit_at(s, T, T + 8, sign, 2600, 2000, 700, 500, 200, 250); segs.append(("c_teearea", T, T + 8))
    G = T + 9
    s.at(G - 1.5, "OTG.Round.LookAt pin 3200 600 200")
    orbit_at(s, G, G + 8, "pin", 3200, 2600, 600, 420, 200, 240); segs.append(("c_green", G, G + 8))
    F = G + 9
    s.at(F - 1.5, "OTG.Round.LookAt pin 26000 7000 20")
    orbit_at(s, F, F + 9, "pin", 26000, 21000, 7000, 5200, 20, 50); segs.append(("c_forests", F, F + 9))
    clean_multi("scenery044", s, COURSE, segs, "breezy")


def scenery2():
    """The 1st tee's sign from the front, and the 1st green's bunkers closer, from the open side."""
    s, segs = Script(), []
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 16.5")
    sign = (96829, 142872, 1600)
    s.at(S - 2, f"OTG.Round.LookAt {sign[0]} {sign[1]} {sign[2]} 900 220 200")
    orbit_at(s, S, S + 8, sign, 900, 700, 220, 160, 200, 255); segs.append(("c_teesign", S, S + 8))
    G = S + 9
    s.at(G - 1.5, "OTG.Round.LookAt pin 1900 350 250")
    orbit_at(s, G, G + 8, "pin", 1900, 1500, 350, 260, 250, 290); segs.append(("c_green", G, G + 8))
    clean_multi("scenery2_044", s, COURSE, segs, "breezy")


def banff():
    """Banff: the river and its banks, the woods and mountains, the clubhouse, from a few spots round each pin."""
    s, segs = Script(), []
    t = 2.0
    for h in (1, 2, 4, 8, 15):
        s.at(t, f"OTG.Round.Hole {h}")
        s.at(t + 0.1, "OTG.Round.Time 16.0")
        for k, yaw in enumerate((0, 120, 240)):
            s.at(t + 10 + k * 2, f"OTG.Round.LookAt pin 9000 2500 {yaw}")
            s.at(t + 11.5 + k * 2, f"OTG.Shot vid/banff/h{h}_{yaw}")
        t += 18
    shutil.rmtree(os.path.join(VID, "banff"), ignore_errors=True)
    run("banff044", s, "The_Fairmont_Banff_Springs_Golf_Course", ["-weather=calm"])


def menus():
    """The settings pages (settings_0..8: 5 launch monitor, 7 caddie, 8 commentary) at 1920x1080."""
    args = [EXE, UPROJECT, "-game", "-windowed", "-ResX=1920", "-ResY=1080", "-nosound", "-noupdate", "-settingstest"]
    subprocess.run(args, cwd=GAME, timeout=900)
    # (and the Course builder: builder_world)
    subprocess.run(args[:-1] + ["-buildertest=world"], cwd=GAME, timeout=900)


if __name__ == "__main__":
    {"explore": explore, "round": round_, "hero": hero, "menus": menus, "scenery": scenery, "banff": banff, "round2": round2, "scenery2": scenery2, "round3": round3, "banff2": banff2, "banff3": banff3, "coast": coast}[sys.argv[1]]()
