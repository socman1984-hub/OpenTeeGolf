"""The game footage for the video: one function per recording run (python capture.py <name>).

Clean runs (no HUD) use the engine's -dumpmovie: every frame lands in Saved/Screenshots/Windows,
and the run quits right after its shot, so the shot is the last frames dumped (collect.py moves
them to vid/<name>). HUD runs take OTG.Shot screenshots every frame straight into vid/<name>.
"""
import os
import shutil
import glob

from capture import Script, run, ease, lerp, GAME

COURSE = "TPC_Sawgrass"
ISLAND = 26      # (the island green, Stadium 17)
SETTLE = 18.0    # (game seconds: the course streamed in and the round's tips gone)
# (-dumpmovie's folder: WindowsEditor under the editor)
DUMPS = [os.path.join(GAME, "Saved", "Screenshots", d) for d in ("WindowsEditor", "Windows")]
VID = os.path.join(GAME, "Saved", "Screenshots", "vid")


def orbit(s, t0, t1, dist0, dist1, h0, h1, yaw0, yaw1, target="pin"):
    s.per_frame(t0, t1, lambda u: f"OTG.Round.LookAt {target} {lerp(dist0, dist1, ease(u)):.1f} "
                                  f"{lerp(h0, h1, ease(u)):.1f} {lerp(yaw0, yaw1, ease(u)):.3f}")


def clean(name, s, seconds, weather="calm"):
    """Run with -dumpmovie and keep the last `seconds` of frames as vid/<name>."""
    for d in DUMPS:
        shutil.rmtree(d, ignore_errors=True)
    run(name, s, COURSE, [f"-weather={weather}", "-dumpmovie"])
    files = []
    for d in DUMPS:
        files = files or sorted(glob.glob(os.path.join(d, "MovieFrame*.png")))
    keep = files[-(int(seconds * 30) + 45):-45]   # (quit comes 1.5 s after the end)
    out = os.path.join(VID, name)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    for i, f in enumerate(keep):
        shutil.move(f, os.path.join(out, f"f{i:05d}.png"))
    print(name, len(keep), "frames")


def hud(name, s, weather="calm"):
    shutil.rmtree(os.path.join(VID, name), ignore_errors=True)
    run(name, s, COURSE, [f"-weather={weather}"])
    print(name, len(glob.glob(os.path.join(VID, name, "*.png"))), "frames")


def fly_open():
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {ISLAND}")
    s.at(0.2, "OTG.Round.Time 17.2")
    s.at(SETTLE - 3, "OTG.Round.LookAt pin 11000 4500 200")
    orbit(s, SETTLE, SETTLE + 14, 11000, 6000, 4500, 2200, 200, 265)
    clean("fly_open", s, 14)


def fly_end():
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {ISLAND}")
    s.at(0.2, "OTG.Round.Time 18.25")
    s.at(SETTLE - 3, "OTG.Round.LookAt pin 9000 2600 20")
    orbit(s, SETTLE, SETTLE + 30, 9000, 7000, 2600, 3400, 20, 110)
    clean("fly_end", s, 30)


def fly_ready():
    s = Script()
    s.at(0.2, "OTG.Round.Time 15.5")
    s.at(SETTLE - 3, "OTG.Round.LookAt pin 14000 5000 200")
    orbit(s, SETTLE, SETTLE + 9, 14000, 9500, 5000, 3000, 200, 225)
    clean("fly_ready", s, 9)


def tee_shot():
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {ISLAND}")
    s.at(0.2, "OTG.Round.Time 16.5")
    s.at(SETTLE + 1.2, "OTG.Round.TestShot")
    s.record(SETTLE, SETTLE + 12, "tee_shot")
    # (then the same shot again as a slow-motion replay, saved, and the replays list)
    R = SETTLE + 13.0
    s.at(R, "OTG.Round.Replay 0.6")
    s.record(R, R + 15, "replay")
    s.at(R + 15.5, "OTG.Round.SaveShot")
    s.at(R + 16.5, "OTG.Round.Replays")
    s.record(R + 16.5, R + 20, "replays_list")
    hud("tee_shot", s)
    for k in ("replay", "replays_list"):
        print(k, len(glob.glob(os.path.join(VID, k, "*.png"))), "frames")


def designer():
    s = Script()
    s.at(0.2, "OTG.Round.Time 15.0")
    s.at(0.3, "OTG.Trees.Set all density 0.3")
    s.at(SETTLE - 9, "OTG.Round.LookAt pin 15000 4200 215")
    s.at(SETTLE - 2, "OTG.Round.GrassDesigner trees")
    orbit(s, SETTLE, SETTLE + 7, 15000, 14000, 4200, 4000, 215, 220)
    s.at(SETTLE + 1.6, "OTG.Trees.Set all density 1.0")
    s.at(SETTLE + 3.6, "OTG.Trees.Set all density 2.2")
    s.record(SETTLE, SETTLE + 7, "designer")
    hud("designer", s)


def wx(key):
    def go():
        s = Script()
        s.at(0.1, f"OTG.Round.Hole {ISLAND}")
        s.at(0.2, "OTG.Round.Time 14.0")
        s.at(SETTLE - 3, "OTG.Round.LookAt pin 6500 1500 235")
        orbit(s, SETTLE, SETTLE + 3, 6500, 6000, 1500, 1400, 235, 241)
        clean(f"wx_{key}", s, 3, weather=key)
    return go


def wx_panel():
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {ISLAND}")
    s.at(0.2, "OTG.Round.Time 13.0")
    s.at(SETTLE - 2, "OTG.Round.WeatherPanel")
    for k in range(12):
        t = SETTLE + 0.8 + k * 0.55
        s.at(t, f"OTG.Round.Weather wind {4 + k * 2}")
        s.at(t + 0.1, f"OTG.Round.Weather cloud {min(1.0, 0.15 + k * 0.07):.2f}")
        if k >= 5:
            s.at(t + 0.2, f"OTG.Round.Weather rain {(k - 4) * 0.6:.1f}")
    s.record(SETTLE, SETTLE + 9.5, "wx_panel")
    hud("wx_panel", s)


def tod():
    s = Script()
    s.at(0.1, f"OTG.Round.Hole {ISLAND}")
    s.at(0.2, "OTG.Round.Time 6.0")
    s.at(SETTLE - 2, "OTG.Round.WeatherPanel")
    s.per_frame(SETTLE, SETTLE + 9, lambda u: f"OTG.Round.Time {lerp(6.0, 19.5, u):.3f}")
    s.record(SETTLE, SETTLE + 9, "tod")
    hud("tod", s)


SCENES = {
    "fly_open": fly_open, "fly_end": fly_end, "fly_ready": fly_ready, "tee_shot": tee_shot,
    "designer": designer, "wx_panel": wx_panel, "tod": tod,
    **{f"wx_{k}": wx(k) for k in ("calm", "windy", "fog", "rain", "storm")},
}
SCENES["all"] = lambda: [f() for k, f in list(SCENES.items()) if k != "all"]
