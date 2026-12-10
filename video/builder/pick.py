"""A re-take of the picked tree: autumn colours, a brighter leaf, another model, a little bigger; then
moved and taken out.   python pick.py
"""
import glob, os, shutil, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from capture import Script, run, GAME

VID = os.path.join(GAME, "Saved", "Screenshots", "vid")
S = 18.0
s = Script()
s.at(0.1, "OTG.Round.Hole 26")
s.at(0.2, "OTG.Round.Time 15.0")
s.at(S - 4, "OTG.Round.LookAt pin 6500 1500 235")
s.at(S - 3, "OTG.Round.GrassDesigner trees")
s.at(S - 2.5, "OTG.Trees.Show oak")
P = S
s.at(P + 0.8, "OTG.Trees.Click 0.5 0.5 pick")
for k in range(11):
    s.at(P + 2.0 + k * 0.16, f"OTG.Trees.Edit hue {-6 * k}")
s.at(P + 4.2, "OTG.Trees.Edit bright 1.3")
s.at(P + 5.6, "OTG.Trees.Edit model hornbeam")
s.at(P + 7.0, "OTG.Trees.Edit size 1.2")
s.record(P, P + 8.5, "d_pick")
s.at(P + 9.1, "OTG.Trees.Edit move 9,0")
s.at(P + 11.1, "OTG.Trees.Edit out")
s.record(P + 8.5, P + 13.0, "d_move")
for n in ("d_pick", "d_move"):
    shutil.rmtree(os.path.join(VID, n), ignore_errors=True)
run("pick", s, "TPC_Sawgrass", ["-weather=calm"])
for n in ("d_pick", "d_move"):
    print(n, len(glob.glob(os.path.join(VID, n, "*.png"))), "frames")
