"""A first look: the course's species and grass, the designer's tabs, a pick and an edit (stills)."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from capture import Script, run

S = 18.0
s = Script()
s.at(0.1, "OTG.Round.Hole 26")
s.at(0.2, "OTG.Round.Time 15.0")
s.at(S - 3, "OTG.Round.LookAt pin 6500 1500 235")
s.at(S, "OTG.Trees.List")
s.at(S, "OTG.Grass.List")
s.at(S + 0.5, "OTG.Shot vid/bx/ex_view")
s.at(S + 1, "OTG.Round.GrassDesigner")
s.at(S + 2.5, "OTG.Shot vid/bx/ex_grass")
s.at(S + 3, "OTG.Round.GrassDesigner")
s.at(S + 3.01, "OTG.Round.GrassDesigner trees")
s.at(S + 4.5, "OTG.Shot vid/bx/ex_trees")
for k, sp in enumerate(["oak", "pine", "palm", "loblolly", "cypress"]):
    t = S + 5 + k * 2
    s.at(t, f"OTG.Trees.Show {sp}")
    s.at(t + 1.5, f"OTG.Shot vid/bx/ex_show_{sp}")
T = S + 16
s.at(T, "OTG.Trees.Click 0.5 0.5 pick")
s.at(T + 1, "OTG.Shot vid/bx/ex_picked")
s.at(T + 1.5, "OTG.Trees.Edit size 1.7")
s.at(T + 3, "OTG.Shot vid/bx/ex_bigger")
s.at(T + 3.5, "OTG.Trees.Click 0.72 0.8 tree")
s.at(T + 5, "OTG.Shot vid/bx/ex_added")
s.at(T + 6, "OTG.Round.GrassDesigner")
s.at(T + 6.01, "OTG.Round.GrassDesigner rocks")
s.at(T + 6.5, "OTG.Trees.Click 0.4 0.8 rock")
s.at(T + 8, "OTG.Shot vid/bx/ex_rocks")
s.at(T + 9, "OTG.Round.GrassDesigner")
s.at(T + 9.01, "OTG.Round.GrassDesigner bushes")
s.at(T + 9.5, "OTG.Trees.Click 0.3 0.8 bush")
s.at(T + 11, "OTG.Shot vid/bx/ex_bushes")
s.at(T + 12, "OTG.Round.GrassDesigner")
s.at(T + 12.5, "OTG.Grass.Show rough")
s.at(T + 14, "OTG.Shot vid/bx/ex_rough")
s.at(T + 14.5, "OTG.Grass.Set rough height 3")
s.at(T + 16, "OTG.Shot vid/bx/ex_rough_tall")
run("explore", s, "TPC_Sawgrass", ["-weather=calm"])
