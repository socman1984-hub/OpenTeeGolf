"""The course designer in a round (R), one long run on TPC Sawgrass, each part recorded with its HUD
into vid/<name>/f00000.png...   python designer.py
"""
import glob, os, shutil, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from capture import Script, run, ease, lerp, GAME

VID = os.path.join(GAME, "Saved", "Screenshots", "vid")
S = 18.0
ISL = "OTG.Round.LookAt pin 6500 1500 235"
s = Script()
names = []


def rec(t0, t1, name):
    s.record(t0, t1, name)
    names.append(name)


def reopen(t, tab=""):
    """The designer closed and opened again at once: its sliders read the course afresh."""
    s.at(t, "OTG.Round.GrassDesigner")
    s.at(t + 0.002, ("OTG.Round.GrassDesigner " + tab).strip())


def ramp(t0, t1, fn, steps):
    for k in range(steps + 1):
        s.at(t0 + (t1 - t0) * k / steps, fn(k / steps))


s.at(0.1, "OTG.Round.Hole 26")
s.at(0.2, "OTG.Round.Time 15.0")
s.at(S - 3, "OTG.Round.LookAt pin 6800 1600 228")

# 1. R: the designer opens over the island green
s.per_frame(S, S + 5, lambda u: f"OTG.Round.LookAt pin {lerp(6800, 6500, ease(u)):.0f} {lerp(1600, 1500, ease(u)):.0f} {lerp(228, 235, ease(u)):.3f}")
s.at(S + 1.5, "OTG.Round.GrassDesigner")
rec(S, S + 5, "d_open")

# 2. to a stretch of rough and tall grass (as the first look found it)
t = S + 5.3
s.at(t, ISL)
for k, sp in enumerate(["oak", "pine", "palm", "loblolly"]):
    s.at(t + 0.5 + k * 1.5, f"OTG.Trees.Show {sp}")

# 3. grass: the rough longer, its colour golder, the tall grass gold, more flowers
G = S + 12.0
s.at(G + 1.2, "OTG.Grass.Set rough height 1.6")
s.at(G + 1.2, "OTG.Grass.Set rough_clump height 1.5")
s.at(G + 2.6, "OTG.Grass.Set rough height 2.3")
s.at(G + 2.6, "OTG.Grass.Set rough_clump height 2.0")
ramp(G + 4.0, G + 6.0, lambda u: f"OTG.Grass.Set rough hue {-26 * ease(u):.2f}", 30)
ramp(G + 6.2, G + 8.2, lambda u: f"OTG.Grass.Set meadow hue {-40 * ease(u):.2f}", 30)
ramp(G + 6.2, G + 8.2, lambda u: f"OTG.Grass.Set fescue hue {-40 * ease(u):.2f}", 30)
s.at(G + 9.0, "OTG.Grass.Set flowers_white density 260")
s.at(G + 9.0, "OTG.Grass.Set flowers_yellow density 200")
rec(G, G + 11.5, "d_grass")
s.at(G + 12.0, "OTG.Grass.Reset")
reopen(G + 12.1)

# 4. trees: the whole course's How many, then a species drawn another way
T = G + 13.0
s.at(T - 0.6, "OTG.Round.LookAt pin 9500 2700 200")
reopen(T - 0.5, "trees")
s.per_frame(T, T + 13, lambda u: f"OTG.Round.LookAt pin {lerp(9500, 9000, u):.0f} {lerp(2700, 2550, u):.0f} {lerp(200, 212, u):.3f}")
for k, d in enumerate([0.7, 0.4, 0.15, 0.0, 0.5, 1.2, 1.8, 2.4]):
    s.at(T + 1.0 + k * 0.75, f"OTG.Trees.Set all density {d}")
    reopen(T + 1.0 + k * 0.75 + 0.01, "trees")
rec(T, T + 8.0, "d_trees_all")
s.at(T + 7.8, "OTG.Trees.Set all density 1")
reopen(T + 7.81, "trees")
s.at(T + 9.0, "OTG.Trees.Set pine model beech")
reopen(T + 9.01, "trees")
s.at(T + 10.6, "OTG.Trees.Set pine size 1.6")
reopen(T + 10.61, "trees")
rec(T + 8.0, T + 13.0, "d_species")
s.at(T + 13.2, "OTG.Trees.Set pine model auto")
s.at(T + 13.3, "OTG.Trees.Set pine size 1")
reopen(T + 13.31, "trees")

# 5. one tree picked: bigger, autumn colours, moved, taken out; then trees added
P = T + 15.0
s.at(P - 1.5, ISL)
s.at(P - 1.0, "OTG.Trees.Show oak")
s.at(P + 0.8, "OTG.Trees.Click 0.5 0.5 pick")
ramp(P + 2.0, P + 3.4, lambda u: f"OTG.Trees.Edit size {1 + 0.5 * u:.2f}", 7)
ramp(P + 4.2, P + 5.8, lambda u: f"OTG.Trees.Edit hue {-60 * u:.1f}", 8)
s.at(P + 6.6, "OTG.Trees.Edit bright 1.25")
rec(P, P + 8.0, "d_pick")
s.at(P + 8.6, "OTG.Trees.Edit move 9,0")
s.at(P + 10.6, "OTG.Trees.Edit out")
rec(P + 8.0, P + 12.5, "d_move")
A = P + 12.5
s.at(A + 0.7, "OTG.Trees.Click 0.36 0.80 tree")
s.at(A + 1.7, "OTG.Trees.Click 0.66 0.84 tree")
s.at(A + 2.7, "OTG.Trees.Click 0.84 0.72 tree")
rec(A, A + 4.5, "d_add")

# 6. rocks, then bushes
R = A + 4.6
reopen(R, "rocks")
s.at(R + 1.0, "OTG.Trees.Click 0.44 0.90 rock")
s.at(R + 1.8, "OTG.Trees.Click 0.58 0.92 rock")
s.at(R + 2.6, "OTG.Trees.Click 0.58 0.92 pick")
ramp(R + 3.0, R + 4.0, lambda u: f"OTG.Trees.Edit size {lerp(1.2, 2.6, u):.2f}", 6)
reopen(R + 5.0, "bushes")
s.at(R + 5.8, "OTG.Trees.Click 0.38 0.78 bush")
s.at(R + 6.6, "OTG.Trees.Click 0.76 0.86 bush")
s.at(R + 7.4, "OTG.Trees.Click 0.92 0.76 bush")
rec(R, R + 9.0, "d_rocks")

# 7. back on the tee: two trees on the island, saved, then the shot past them
E = R + 9.5
s.at(E, "OTG.Round.FreeView")
reopen(E + 0.1, "trees")
s.at(E + 1.2, "OTG.Trees.Click 0.675 0.325 tree")
s.at(E + 2.2, "OTG.Trees.Click 0.725 0.33 tree")
s.at(E + 3.5, "OTG.Trees.Save")
rec(E + 0.3, E + 5.0, "d_tee_add")
s.at(E + 5.3, "OTG.Round.GrassDesigner")
s.at(E + 6.5, "OTG.Round.TestShot")
rec(E + 5.3, E + 17.0, "d_play")

for n in names:
    shutil.rmtree(os.path.join(VID, n), ignore_errors=True)
run("designer", s, "TPC_Sawgrass", ["-weather=calm"])
for n in names:
    print(n, len(glob.glob(os.path.join(VID, n, "*.png"))), "frames")
