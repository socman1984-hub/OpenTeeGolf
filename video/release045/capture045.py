"""Footage for the 0.45 "what's new" video, recorded frame by frame into Saved/Screenshots/vid/<name>/.

    python capture045.py scout|menus|slope|mist|regions|marks|swing|camera|editor ...

Uses ../capture.py's Script (the game at a fixed 30 fps step, a timed console script per run), run here with
UnrealEditor-Cmd.exe and -abslog. Never Pebble Beach: Majestic Springs, Banff and Miami Shores.
"""
import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
from capture import Script, ease, lerp, GAME, UPROJECT, EXEC_DIR  # noqa: E402

EXE = r"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
LOGS = os.path.join(HERE, "logs")
VID = os.path.join(GAME, "Saved", "Screenshots", "vid")
SHOTS = os.path.join(GAME, "Saved", "Screenshots")
STILLS = os.path.join(HERE, "stills")
S = 16.0   # (round seconds before recording: the grass and textures streamed in)
MAJ = "Majestic_Springs_Golf_Club"
BANFF = "The_Fairmont_Banff_Springs_Golf_Course"
MIAMI = "Miami_Shores_Golf_Course"
DUMPS = [os.path.join(GAME, "Saved", "Screenshots", d) for d in ("WindowsEditor", "Windows")]


def run(name, script, course, extra=()):
    os.makedirs(LOGS, exist_ok=True)
    fname = f"otg_vid_{name}.txt"
    script.write(os.path.join(GAME, "Binaries", fname))
    args = [EXE, UPROJECT, "-game", "-ini:GameUserSettings:[OpenTeeGolf]:Cartoon=False",
            "-windowed", "-ResX=1920", "-ResY=1080", "-nosound", "-noupdate",
            "-benchmark", "-fps=30", f"-course={course}", f"-roundexec=0.2:OTG.Later 0.05 exec {EXEC_DIR}{fname}",
            "-dpcvars=zen.indicator.show=0", f"-abslog={os.path.join(LOGS, name + '.log')}"] + list(extra)
    print(" ".join(args), flush=True)
    subprocess.run(args, cwd=GAME, timeout=int(os.environ.get("CAP_TIMEOUT", "3600")),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def start(s):
    s.at(0.05, "DisableAllScreenMessages")


def finish(name, s, course, extra, names):
    for n in names:
        shutil.rmtree(os.path.join(VID, n), ignore_errors=True)
    run(name, s, course, extra)
    for n in names:
        print(n, len(glob.glob(os.path.join(VID, n, "*.png"))), "frames")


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


def orbit_at(s, t0, t1, xyz, d0, d1, h0, h1, y0, y1):
    p = "pin" if xyz == "pin" else " ".join(f"{v:.0f}" for v in xyz)
    s.per_frame(t0, t1, lambda u: f"OTG.Round.LookAt {p} {lerp(d0, d1, ease(u)):.0f} {lerp(h0, h1, ease(u)):.0f} {lerp(y0, y1, ease(u)):.2f}")


def keep_stills(names, sub=""):
    os.makedirs(STILLS, exist_ok=True)
    for n in names:
        src = os.path.join(SHOTS, sub, n + ".png")
        if os.path.exists(src):
            shutil.copy(src, os.path.join(STILLS, n + ".png"))
            print("kept", n)
        else:
            print("MISSING", n)


# ---- scouting: stills to choose what to film ----------------------------------------------------

def scout():
    """Majestic Springs: the 6th at dawn (mist, dew), the 1st's sloped lie and its shot's marks, cloud shade."""
    s = Script()
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(0.2, "OTG.Round.Time 6.6")
    s.at(S - 2, "OTG.Round.LookAt pin 7000 2600 160")
    s.at(S, "OTG.Shot vid/scout/mist_h6")
    s.at(S + 1, "OTG.Round.LookAt pin 3000 300 160")
    s.at(S + 4, "OTG.Shot vid/scout/mist_h6_low")
    T = S + 5
    s.at(T, "OTG.Round.Hole 1")
    s.at(T + 0.1, "OTG.Round.Time 15")
    s.at(T + 8, "OTG.Round.Drop 54")
    s.at(T + 12, "OTG.Shot vid/scout/slope_lie")
    s.at(T + 13, "OTG.Round.TestShot")
    s.at(T + 19, "OTG.Shot vid/scout/slope_flight")
    s.at(T + 27, "OTG.Shot vid/scout/slope_rest")
    s.at(T + 28, "OTG.Scenery.Inspect strike")
    s.at(T + 32, "OTG.Shot vid/scout/mark_strike")
    s.at(T + 33, "OTG.Scenery.Inspect landing")
    s.at(T + 37, "OTG.Shot vid/scout/mark_landing")
    s.at(T + 38, "OTG.Scenery.Inspect pond")
    s.at(T + 42, "OTG.Shot vid/scout/life_pond")
    s.at(T + 43, "OTG.Scenery.Inspect mower")
    s.at(T + 47, "OTG.Shot vid/scout/life_mower")
    C = T + 48
    s.at(C, "OTG.Round.Weather cloud 0.52")
    s.at(C + 1, "OTG.Round.LookAt pin 11600 1400 60")
    s.at(C + 9, "OTG.Shot vid/scout/cloudshade_a")
    s.at(C + 13, "OTG.Shot vid/scout/cloudshade_b")
    shutil.rmtree(os.path.join(VID, "scout"), ignore_errors=True)
    run("scout045", s, MAJ, ["-weather=calm"])


def scout_regions():
    """A look round Banff and Miami Shores: 3 holes' pins from a few sides each."""
    for course, tag, holes in [x for x in ((BANFF, "banff", (1, 8, 15)), (MIAMI, "miami", (1, 5, 9, 14)), ("TPC_Sawgrass", "sawgrass", (4, 11, 17)), ("Snoqualmie_Falls_Golf_Course", "snoq", (2, 7, 12))) if x[1] in os.environ.get("SCOUT", "banff,miami")]:
        s = Script()
        start(s)
        t = 2.0
        for h in holes:
            s.at(t, f"OTG.Round.Hole {h}")
            s.at(t + 0.1, "OTG.Round.Time 15.5")
            for k, (d, hh, yaw) in enumerate(((6500, 700, 0), (6500, 700, 140), (3000, 500, 250))):
                s.at(t + 10 + k * 3, f"OTG.Round.LookAt pin {d} {hh} {yaw}")
                s.at(t + 12.5 + k * 3, f"OTG.Shot vid/scout/{tag}_h{h}_{k}")
            t += 20
        run(f"scout_{tag}045", s, course, ["-weather=calm"])


def menus():
    """Menu pages: -menutest (Play, Online, Practice, Shots, History, Players...), -settingstest, -roundmenutest."""
    base = [EXE, UPROJECT, "-game", "-windowed", "-ResX=1920", "-ResY=1080", "-nosound", "-noupdate"]
    os.makedirs(LOGS, exist_ok=True)
    subprocess.run(base + ["-menutest", f"-abslog={LOGS}/menutest.log"], cwd=GAME, timeout=900)
    keep_stills([f"menu_{i}" for i in range(8)])
    subprocess.run(base + ["-settingstest", f"-abslog={LOGS}/settingstest.log"], cwd=GAME, timeout=900)
    keep_stills([f"settings_{i}" for i in range(10)])


def slope():
    """Hole 1 from 54 yd (ball below the feet, uphill): the lie line and the caddie, then the shot (HUD on)."""
    s, names = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 15.5")
    s.at(S - 4, "OTG.Round.Drop 54")
    s.record(S, S + 5, "w_slope_lie"); names.append("w_slope_lie")
    s.at(S + 5.3, "OTG.Round.TestShot")
    s.record(S + 5, S + 17, "w_slope_shot"); names.append("w_slope_shot")
    finish("slope045", s, MAJ, ["-weather=calm"], names)


def marks():
    """No HUD: hole 1's 54 yd shot, then where it was struck (the divot) and where it landed (the pitch mark);
    then hole 6 from 40 yd aimed into the left bunker, played out of it (the splash), the bunker's dent."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 15.5")
    s.at(S - 4, "OTG.Round.Drop 54")
    s.at(S, "OTG.Round.TestShot")
    s.at(S + 9, "OTG.Scenery.Inspect strike")
    segs.append(("c_divot", S + 11, S + 15))
    s.at(S + 15.2, "OTG.Scenery.Inspect landing")
    segs.append(("c_pitch", S + 17, S + 21))
    B = S + 22
    s.at(B, "OTG.Round.Hole 6")
    s.at(B + 8, "OTG.Round.Drop 40")
    s.at(B + 9, f"OTG.Round.Aim {os.environ.get('BUNKER_AIM', '-10')}")
    s.at(B + 10, "OTG.Round.TestShot")
    s.at(B + 20, "OTG.Round.Continue")
    segs.append(("c_bunker_play", B + 22, B + 32))
    s.at(B + 22.5, "OTG.Round.TestShot")
    s.at(B + 32, "OTG.Scenery.Inspect strike")
    segs.append(("c_splash", B + 33, B + 37))
    s.at(B + 37.2, "OTG.Scenery.Inspect pond")
    segs.append(("c_ducks", B + 38, B + 43))
    s.at(B + 43.2, "OTG.Scenery.Inspect mower")
    segs.append(("c_mower", B + 44, B + 49))
    clean_multi("marks045", s, MAJ, segs, "calm")


def mist():
    """Majestic Springs at dawn, no HUD: the 6th and the 3rd low over the dips, mist and dew."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(S - 8, "OTG.Round.Time 6.2")
    s.at(S - 8, f"OTG.Mist.Amount {os.environ.get('MIST', '2')}")
    s.at(S - 2, "OTG.Round.LookAt pin 9000 900 165")
    orbit_at(s, S, S + 10, "pin", 9000, 7400, 900, 700, 165, 190); segs.append(("c_mist_a", S, S + 10))
    T = S + 11
    s.at(T - 1.5, "OTG.Round.LookAt pin 2600 260 200")
    orbit_at(s, T, T + 8, "pin", 2600, 2000, 260, 200, 200, 230); segs.append(("c_mist_b", T, T + 8))
    clean_multi("mist045", s, MAJ, segs, "calm")


def regions():
    """No HUD, slowly round: parkland (Majestic Springs' 6th, cloud shade drifting), alpine Banff, warm Miami Shores."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(0.2, "OTG.Round.Time 16.5")
    s.at(S - 2, "OTG.Round.LookAt pin 7000 2600 160")
    orbit_at(s, S, S + 12, "pin", 7000, 5000, 2600, 1400, 160, 222); segs.append(("c_hero", S, S + 12))
    C = S + 13
    s.at(C - 10, "OTG.Round.Weather cloud 0.5")
    s.at(C - 1.5, "OTG.Round.LookAt pin 16000 4200 120")
    orbit_at(s, C, C + 10, "pin", 16000, 14500, 4200, 3800, 120, 135); segs.append(("c_cloudshade", C, C + 10))
    clean_multi("regions_maj045", s, MAJ, segs, "calm")
    for course, tag, hole, view in ((BANFF, "c_alpine", 8, (6500, 5200, 700, 600, 140, 170)),
                                    ("TPC_Sawgrass", "c_warm", int(os.environ.get("WARM_HOLE", "17")), tuple(float(v) for v in os.environ.get("WARM_VIEW", "7000,5600,1500,1200,200,235").split(",")))):
        s, segs = Script(), []
        start(s)
        s.at(0.1, f"OTG.Round.Hole {hole}")
        s.at(0.2, "OTG.Round.Time 16.0")
        d0, d1, h0, h1, y0, y1 = view
        s.at(S - 2, f"OTG.Round.LookAt pin {d0} {h0} {y0}")
        orbit_at(s, S, S + 9, "pin", d0, d1, h0, h1, y0, y1); segs.append((tag, S, S + 9))
        if course == BANFF:
            # (the forest floor under the woods by the 9th, and the clubhouse in the alpine style)
            F = S + 10
            s.at(F - 1.5, "OTG.Round.LookAt 198500 199500 2900 1600 160 143")
            orbit_at(s, F, F + 7, (198500, 199500, 2900), 1600, 1300, 160, 140, 143, 160); segs.append(("c_floor", F, F + 7))
            B = F + 8
            s.at(B - 1.5, "OTG.Round.LookAt 222535 168575 2710 8000 3620 -149")
            orbit_at(s, B, B + 7, (222535, 168575, 2710), 8000, 6800, 3620, 3000, -149, -135); segs.append(("c_building", B, B + 7))
        clean_multi(tag + "045", s, course, segs, "calm")


BASE = [EXE, UPROJECT, "-game", "-windowed", "-ResX=1920", "-ResY=1080", "-nosound", "-noupdate"]


def game(tag, args, timeout=900):
    os.makedirs(LOGS, exist_ok=True)
    print(tag, flush=True)
    subprocess.run(BASE + args + [f"-abslog={LOGS}/{tag}.log"], cwd=GAME, timeout=timeout,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def take(src, dst):
    p = os.path.join(SHOTS, src + ".png")
    if os.path.exists(p):
        os.makedirs(STILLS, exist_ok=True)
        shutil.move(p, os.path.join(STILLS, dst + ".png"))
        print("kept", dst)
    else:
        print("MISSING", src)


def editor():
    """The course editor on Majestic Springs: the AI assistant tab (hole 7's stones), Versions, Grass."""
    ed = ["-ExecCmds=OTG.Menu.Edit " + MAJ, "-editortest=" + MAJ]
    for tab, extra, name in ((8, ["-editortestassistopen", "-editortestat=-215,-520", "-editortestzoom=3"], "editor_assist"),
                             (9, [], "editor_versions"),
                             (5, ["-editortestopen=fairway"], "editor_grass")):
        game(name, ed + [f"-editortesttab={tab}"] + extra)
        take("editor_open", name)


def roundmenus():
    """The round's menu tabs (roundmenu_round, _camera...), the swing meter, the replays list."""
    game("roundmenu", [f"-course={MAJ}", "-weather=calm", "-roundmenutest"])
    for n in ("roundmenu_hud", "roundmenu_round", "roundmenu_settings", "roundmenu_camera"):
        take(n, n)
    game("swing", [f"-course={MAJ}", "-weather=calm", "-swingtest"])
    for n in ("swing_power", "swing_strike", "swing_flight"):
        take(n, n)


def plan():
    """The Practice and Players pages with made-up rounds (Saved/HistoryTest: -historyautoplay= picks that folder)."""
    game("menutest_plan", ["-menutest", "-historyautoplay=0"])
    for i in range(8):
        take(f"menu_{i}", f"plan_menu_{i}")




def scout_marks():
    """Practice on Majestic Springs: hole 1's 54 yd shot watched from a few metres off (the divot), then a ball
    dropped in the 6th's front-left bunker and played out (the splash), stills to place the cameras."""
    s = Script()
    start(s)
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 15.5")
    s.at(S - 4, "OTG.Round.Drop 54")
    D = "118312 122826 1514"
    s.at(S - 1, f"OTG.Round.LookAt {D} 700 260 200")
    s.at(S, "OTG.Shot vid/scout2/div_before")
    s.at(S + 0.5, "OTG.Round.TestShot")
    s.at(S + 1.0, "OTG.Shot vid/scout2/div_strike")
    s.at(S + 6, f"OTG.Round.LookAt {D} 700 260 200")
    s.at(S + 8, "OTG.Shot vid/scout2/div_after_200")
    s.at(S + 9, f"OTG.Round.LookAt {D} 700 260 20")
    s.at(S + 11, "OTG.Shot vid/scout2/div_after_20")
    s.at(S + 12, f"OTG.Round.LookAt {D} 1200 400 110")
    s.at(S + 14, "OTG.Shot vid/scout2/div_after_110")
    B = S + 16
    s.at(B, "OTG.Round.Hole 6")
    s.at(B + 8, f"OTG.Practice.Drop {os.environ.get('BUNKER_XZ', '-30.4 -522.3')}")
    s.at(B + 11, "OTG.Shot vid/scout2/bunker_lie")
    s.at(B + 12, "OTG.Round.TestShot")
    s.at(B + 12.4, "OTG.Shot vid/scout2/bunker_strike")
    s.at(B + 20, "OTG.Shot vid/scout2/bunker_after")
    shutil.rmtree(os.path.join(VID, "scout2"), ignore_errors=True)
    run("scout_marks045", s, MAJ, ["-weather=calm", "-practice"])



def marks2():
    """No HUD, the camera held a few metres off each frame: hole 1's 54 yd iron (the divot) from two sides, then the
    6th's front-left bunker (a smooth one) played out twice, from two sides (the splash)."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 15.5")
    D = (118312, 122826, 1514)
    T = S
    for k, yaw in enumerate((20, 200)):
        s.at(T - 4, "OTG.Round.Drop 54")
        orbit_at(s, T - 0.5, T + 5, D, 420, 380, 170, 150, yaw, yaw + 12)
        s.at(T + 1.0, "OTG.Round.TestShot")
        segs.append((f"c_divot2_{k}", T, T + 5))
        T += 14
    B = T + 2
    s.at(B, "OTG.Round.Hole 6")
    SP = (97757, 153027, 1113)
    T = B + 12
    for k, yaw in enumerate((51, 231)):
        s.at(T - 4, f"OTG.Practice.Drop {os.environ.get('BUNKER_XZ', '-30.4 -522.3')}")
        orbit_at(s, T - 0.5, T + 5, SP, 650, 600, 260, 230, yaw, yaw + 10)
        s.at(T + 1.0, "OTG.Round.TestShot")
        segs.append((f"c_splash2_{k}", T, T + 5))
        T += 14
    clean_multi("marks2_045", s, MAJ, segs, "calm", ["-practice"])



def marks3():
    """Medium distance (no close-ups): hole 1's iron divot, the 6th's smooth front-left bunker played out (splash),
    its pitch mark on the green, and a wide shot of that bunker by the green."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 1")
    s.at(0.2, "OTG.Round.Time 15.5")
    D = (118312, 122826, 1514)
    T = S
    s.at(T - 4, "OTG.Round.Drop 54")
    orbit_at(s, T - 0.5, T + 5, D, 260, 240, 200, 190, 20, 32)
    s.at(T + 1.0, "OTG.Round.TestShot")
    segs.append(("c_divot3", T, T + 5))
    B = T + 8
    s.at(B, "OTG.Round.Hole 6")
    SP = (97757, 153027, 1113)
    T = B + 12
    s.at(T - 4, f"OTG.Practice.Drop {os.environ.get('BUNKER_XZ', '-30.4 -522.3')}")
    orbit_at(s, T - 0.5, T + 5, SP, 420, 400, 330, 320, 231, 241)
    s.at(T + 1.0, "OTG.Round.TestShot")
    segs.append(("c_splash3", T, T + 5))
    PM = (96630, 151590, 1283)
    T += 9
    orbit_at(s, T - 0.5, T + 4, PM, 260, 250, 170, 165, 200, 212)
    segs.append(("c_pitch3", T, T + 4))
    T += 6
    orbit_at(s, T - 0.5, T + 6, SP, 1500, 1450, 800, 780, 51, 69)
    segs.append(("c_bunker3", T, T + 6))
    clean_multi("marks3_045", s, MAJ, segs, "calm", ["-practice"])



def where_life():
    """Where hole 6's first duck and mower are: the camera's spot after Inspect, read back from the log."""
    s = Script()
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(S, "OTG.Scenery.Inspect pond")
    s.at(S + 1.5, "getall PlayerCameraManager CameraCachePrivate")
    s.at(S + 2, "OTG.Shot vid/scout3/pond")
    s.at(S + 3, "OTG.Scenery.Inspect mower")
    s.at(S + 4.5, "getall PlayerCameraManager CameraCachePrivate")
    s.at(S + 5, "OTG.Shot vid/scout3/mower")
    run("where045", s, MAJ, ["-weather=calm"])



def life2():
    """Hole 6, from well back: the first pond's ducks (25 m), the first mower working its lane (80 m: it parks
    when a viewer is within 57 m), then broken cloud shadows sliding across in a stiff wind (high view)."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(0.2, "OTG.Round.Time 15.5")
    DK = (101406, 133439, 1402)
    T = S
    orbit_at(s, T - 1, T + 8, DK, 2600, 2300, 520, 470, 35, 50); segs.append(("c_ducks2", T, T + 8))
    MW = (124359, 89277, 1479)
    T += 10
    orbit_at(s, T - 1, T + 32, MW, 8200, 8000, 1300, 1250, 50, 58); segs.append(("c_mower2", T, T + 32))
    T += 34
    s.at(T - 14, "OTG.Round.Weather wind 25")
    s.at(T - 14, f"OTG.Round.Weather cloud {os.environ.get('CLOUD', '0.36')}")
    s.at(T - 14, "OTG.Weather.PassingShade 0.8")
    orbit_at(s, T - 1, T + 14, "pin", 24000, 23000, 8000, 7600, 150, 158); segs.append(("c_cloud2", T, T + 14))
    clean_multi("life2_045", s, MAJ, segs, "calm")



def life3():
    """Hole 6: the first mower watched for 65 s from 80 m (it drives 36 s, rests 31 s), then broken cloud shade in a
    10 mph wind at two cloud amounts, from a lower view over the fairway."""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(0.2, "OTG.Round.Time 15.5")
    MW = (124359, 89277, 1479)
    T = S
    orbit_at(s, T - 1, T + 65, MW, 8200, 8100, 1300, 1280, 52, 54); segs.append(("c_mower3", T, T + 65))
    T += 66
    s.at(T, "OTG.Round.Weather wind 10")
    s.at(T, "OTG.Round.Weather cloud 0.3")
    s.at(T, "OTG.Weather.PassingShade 0.8")
    T += 12
    orbit_at(s, T - 1, T + 16, "pin", 12000, 11500, 2600, 2500, 160, 166); segs.append(("c_cloud3a", T, T + 16))
    T += 17
    s.at(T, "OTG.Round.Weather cloud 0.42")
    T += 10
    orbit_at(s, T - 1, T + 16, "pin", 12000, 11500, 2600, 2500, 160, 166); segs.append(("c_cloud3b", T, T + 16))
    clean_multi("life3_045", s, MAJ, segs, "calm")



def cloudtest():
    """Static cameras, 20 s each, breezy with passing shade at 0.8: do the cloud shadows show moving?"""
    s, segs = Script(), []
    start(s)
    s.at(0.1, "OTG.Round.Hole 6")
    s.at(0.2, "OTG.Round.Time 14.5")
    s.at(0.3, "OTG.Weather.PassingShade 0.8")
    T = S
    s.at(T - 1, "OTG.Round.LookAt pin 30000 9000 150"); segs.append(("c_cloudt_hi", T, T + 20))
    T += 21
    s.at(T - 1, "OTG.Round.LookAt pin 12000 2600 160"); segs.append(("c_cloudt_lo", T, T + 20))
    clean_multi("cloudtest045", s, MAJ, segs, os.environ.get("WX", "breezy"))


if __name__ == "__main__":
    globals()[sys.argv[1]]()
