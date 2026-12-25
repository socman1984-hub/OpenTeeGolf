"""Write a timed console-command script for the game and run it, for recording video footage.

The game runs at a fixed 30 fps time step (-benchmark -fps=30), so however slowly each frame is
captured, the footage plays back at true speed. Every command is an `OTG.Later <t> <cmd>` timer,
scheduled when the round starts (-roundexec=0.2:exec <file>), so t is round time in seconds.

    python capture.py <name>          (the scenes are defined in SCENES below)
"""
import ctypes
import math
import os
import subprocess
import sys

GAME = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "unreal", "OpenTeeGolf")
# (the editor in -game mode: the packaged dev exe is out of date. Ordinary graphics, not Simple.)
EXE = r"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
UPROJECT = os.path.join(GAME, "OpenTeeGolf.uproject")
# (exec looks in ../../Binaries/ from the engine's folder unless the name holds "Binaries": the
# project's Binaries by its short, space-free path)
def short_path(path):
    buf = ctypes.create_unicode_buffer(1024)
    n = ctypes.windll.kernel32.GetShortPathNameW(path, buf, len(buf))
    return buf.value if 0 < n < len(buf) else path


EXEC_DIR = short_path(os.path.join(GAME, "Binaries")).replace("\\", "/") + "/"
FPS = 30


class Script:
    def __init__(self):
        self.lines = []
        self.end = 0

    def at(self, t, cmd):
        self.lines.append((t, cmd))
        self.end = max(self.end, t)

    def record(self, t0, t1, name):
        """A screenshot (HUD and all) every frame from t0 to t1, as <name>/f00000.png..."""
        n = int(round((t1 - t0) * FPS))
        for i in range(n):
            # (half a frame in, so exactly one fires per frame)
            self.at(t0 + (i + 0.5) / FPS, f"OTG.Shot vid/{name}/f{i:05d}")

    def per_frame(self, t0, t1, fn):
        """fn(u) -> a command, for u from 0 to 1 over the frames from t0 to t1 (run just before each shot)."""
        n = int(round((t1 - t0) * FPS))
        for i in range(n):
            u = i / max(1, n - 1)
            self.at(t0 + (i + 0.25) / FPS, fn(u))

    def write(self, path):
        with open(path, "w") as f:
            f.write("zen.indicator.show 0\n")
            for t, c in sorted(self.lines, key=lambda x: x[0]):
                f.write(f"OTG.Later {max(0.01, t):.4f} {c}\n")
            f.write(f"OTG.Later {self.end + 1.5:.3f} quit\n")


def ease(u):
    return u * u * (3 - 2 * u)


def lerp(a, b, u):
    return a + (b - a) * u


def run(name, script, course, extra=()):
    fname = f"otg_vid_{name}.txt"
    script.write(os.path.join(GAME, "Binaries", fname))
    args = [EXE, UPROJECT, "-game", "-ini:GameUserSettings:[OpenTeeGolf]:Cartoon=False",
            "-windowed", "-ResX=1920", "-ResY=1080", "-nosound", "-noupdate",
            "-benchmark", "-fps=30", f"-course={course}", f"-roundexec=0.2:OTG.Later 0.05 exec {EXEC_DIR}{fname}",
            "-dpcvars=zen.indicator.show=0"] + list(extra)
    print(" ".join(args))
    subprocess.run(args, cwd=GAME, timeout=int(os.environ.get("CAP_TIMEOUT", "3600")))


if __name__ == "__main__":
    import scenes
    scenes.SCENES[sys.argv[1]]()
