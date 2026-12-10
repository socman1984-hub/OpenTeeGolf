"""The course builder video's scenes, in order: (voice-over key, minimum seconds, render(t, dur) -> image)."""
import glob
import os
import re

from PIL import Image, ImageDraw, ImageFilter

SITE = "socman1984-hub.github.io/OpenTeeGolf"
GITHUB = "github.com/socman1984-hub/OpenTeeGolf"
DISCORD = "discord.gg/YNsyWkCayd"

# boxes on the screen (1920x1080) to draw attention to
BOX = {
    "edit_this": (975, 272, 1115, 304),          # (Play page: Edit this course)
    "d_tabs": (26, 196, 412, 230),               # (the designer's tabs)
    "d_save_trees": (36, 886, 218, 920),         # (Save for this course, the Trees tab)
    "d_save_rocks": (36, 694, 218, 728),
    "d_all_trees": (30, 394, 526, 456),          # (All trees: Size, How many - nothing picked)
    "d_pine": (30, 648, 526, 742),               # (Pine: Drawn as, Size, How many)
    "d_picked": (30, 392, 526, 548),             # (the picked tree's species, model, height, colour)
    "d_picked_btns": (100, 552, 292, 580),       # (Move it, Take it out, As it was)
    "d_addtool": (130, 312, 222, 334),           # (Add a tree)
    "d_addrow": (30, 340, 526, 418),             # (its species and height)
    "d_grass_list": (30, 510, 526, 850),
}


def build(g):
    W, H = g["W"], g["H"]
    SHOTS = g["SHOTS"]
    Seq, still, caption, badge, highlight, shadow_text, panel = (g[k] for k in (
        "Seq", "still", "caption", "badge", "highlight", "shadow_text", "panel"))
    ease, ease_out, lerp, load = g["ease"], g["ease_out"], g["lerp"], g["load"]
    F_BLACK, F_BOLD, F_SEMI, F_REG = g["F_BLACK"], g["F_BOLD"], g["F_SEMI"], g["F_REG"]
    GREEN, GOLD, WHITE, DARK = g["GREEN"], g["GOLD"], g["WHITE"], g["DARK"]
    timer_chip, vignette_dim, font = g["timer_chip"], g["vignette_dim"], g["font"]
    vid = lambda *p: os.path.join(SHOTS, "vid", *p)
    bx = lambda n: vid("bx", n + ".png")

    fly_open, fly_ready, fly_end = Seq("fly_open"), Seq("fly_ready"), Seq("fly_end")
    D = {n: Seq(n) for n in ("d_open", "d_grass", "d_trees_all", "d_species", "d_pick", "d_move", "d_add",
                             "d_rocks", "d_tee_add", "d_play")}
    edit_all = Seq("edit_all")
    builds = sorted(glob.glob(vid("bld_*.png")))

    def zoom(im, z, c):
        """im zoomed by z about the centre c (fractions)."""
        if z <= 1.0001:
            return im
        w, h = W / z, H / z
        x0 = min(max(c[0] * W - w / 2, 0), W - w)
        y0 = min(max(c[1] * H - h / 2, 0), H - h)
        return im.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)

    def lit(img, boxes):
        """Highlights drawn on a copy: [(box, start, end, colour)] against the scene's t."""
        return img

    def chip(img, t, text, xy=(80, 80), start=0.2, dur=None, fill=None):
        a = ease((t - start) / 0.3)
        if dur is not None:
            a *= 1 - ease((t - (dur - 0.35)) / 0.3)
        if a <= 0:
            return
        f = F_BOLD(40)
        d = ImageDraw.Draw(img)
        tw = d.textlength(text, font=f)
        panel(img, (xy[0], xy[1], xy[0] + tw + 56, xy[1] + 72), radius=36, alpha=0.75 * a,
              fill=fill or (10, 20, 14))
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).text((xy[0] + 28, xy[1] + 36), text, font=f, fill=WHITE + (int(255 * a),), anchor="lm")
        img.paste(layer, (0, 0), layer)

    def foot(name, t, dur, start=0.0, z0=1.0, z1=1.0, c=(0.5, 0.5), boxes=(), cap=None, chips=()):
        """A designer recording from `start`, held on its last frame, a slow zoom, highlights, a caption
        bottom right (clear of the designer on the left) and chips [(text, t0, t1)] top right."""
        img = D[name].frame(start + t).copy()
        for b, t0, t1, *col in boxes:
            highlight(img, t, BOX[b], start=t0, dur=t1, color=col[0] if col else GOLD)
        img = zoom(img, lerp(z0, z1, ease(t / dur)), c)
        for text, t0, t1 in chips:
            chip(img, t - t0, text, xy=(1080, 300), start=0.0, dur=t1 - t0)
        if cap:
            caption(img, t, dur, cap[0], cap[1] if len(cap) > 1 else None, x=1000, y=860)
        return img

    # ---- 1. open, title ---------------------------------------------------------------------------
    def s_open(t, dur):
        return fly_open.frame(t)

    def s_title(t, dur):
        img = fly_open.frame(t + 5.4).copy()
        img = vignette_dim(img, 0.36 * ease(t / 0.8))
        a = ease((t - 0.3) / 0.6)
        y = 400 - 20 * (1 - ease_out((t - 0.3) / 0.8))
        shadow_text(img, (W / 2 - 4, y), "OpenTee", F_BLACK(140), anchor="rm", alpha=a)
        shadow_text(img, (W / 2 - 4, y), "Golf", F_BLACK(140), fill=GREEN, anchor="lm", alpha=a)
        shadow_text(img, (W / 2, y + 125), "The course builder", F_SEMI(60), anchor="mm", alpha=ease((t - 0.9) / 0.5))
        for k, (txt, col) in enumerate([("Build it", GOLD), ("Change it", GREEN), ("Play it", GOLD)]):
            badge(img, t, txt, (W / 2 - 470 + k * 330, y + 260), start=2.0 + k * 0.6, f=F_BLACK(46), fill=col)
        return img

    # ---- 2. the builder -----------------------------------------------------------------------------
    def s_map(t, dur):
        keys = ["builder_world", "builder_ohio", "builder_near"]
        seg = dur / 3
        k = min(2, int(t / seg))
        img = still(bx(keys[k]), t - k * seg, seg + 0.5, 1.0, 1.12, (0.4, 0.5), (0.38, 0.5))
        if k > 0 and t - k * seg < 0.45:
            prev = still(bx(keys[k - 1]), t - (k - 1) * seg, seg + 0.5, 1.0, 1.12, (0.4, 0.5), (0.38, 0.5))
            img = Image.blend(prev, img, ease((t - k * seg) / 0.45))
        img = img.copy()
        caption(img, t, dur, "Course builder", "Every course mapped in OpenStreetMap")
        badge(img, t, "≈ 40,000 courses", (1380, 180), start=3.0, dur=dur)
        return img

    def s_search(t, dur):
        base = load(bx("builder_picked")).copy()
        for b, t0, t1 in SEARCH_BOXES:
            highlight(base, t, b, start=t0, dur=t1)
        img = zoom(base, lerp(1.0, 1.5, ease(t / dur)), (lerp(0.6, 0.83, ease(t / dur)), lerp(0.5, 0.45, ease(t / dur))))
        caption(img, t, dur, "Search, pick, check", "Holes, greens, fairways, bunkers, water")
        return img

    def s_build(t, dur):
        per = (dur - 1.2) / len(builds)
        i = min(len(builds) - 1, int(max(0, t - 0.6) / per))
        img = still(builds[i], t, dur, 1.25, 1.35, (0.74, 0.62), (0.76, 0.66)).copy()
        secs = int(re.search(r"bld_(\d+)", builds[i]).group(1))
        timer_chip(img, t, f"{secs // 60}:{secs % 60:02d}", xy=(1640, 110))
        caption(img, t, dur, "Press Build", "A real build, with the real clock")
        return img

    def s_ready(t, dur):
        if t < 1.8:
            img = still(vid("builder_done.png"), t, 1.8, 1.3, 1.35, (0.75, 0.72), (0.75, 0.72)).copy()
            badge(img, t, "Ready to play", (1380, 140), start=0.2, dur=1.8)
            return img
        img = fly_ready.frame(t - 1.8).copy()
        if t < 2.3:
            prev = still(vid("builder_done.png"), 1.8, 1.8, 1.3, 1.35, (0.75, 0.72), (0.75, 0.72))
            img = Image.blend(prev, img, ease((t - 1.8) / 0.5))
        caption(img, t - 1.8, dur - 1.8, "TPC Sawgrass", "Built in the game")
        return img

    # ---- 3. the course editor ---------------------------------------------------------------------
    def s_editor(t, dur):
        cut = 4.2
        if t < cut:
            base = load(vid("menu_play.png")).copy()
            highlight(base, t, BOX["edit_this"], start=1.0, dur=cut + 1)
            img = zoom(base, lerp(1.0, 1.6, ease(t / cut)), (0.6, 0.27))
        else:
            img = still(bx("ed_hole"), t - cut, dur - cut, 1.0, 1.05, (0.4, 0.5), (0.4, 0.5)).copy()
            if t < cut + 0.45:
                prev = load(vid("menu_play.png")).copy()
                prev = zoom(prev, 1.6, (0.6, 0.27))
                img = Image.blend(prev, img, ease((t - cut) / 0.45))
        caption(img, t, dur, "Course editor", "Play page: Edit this course")
        return img

    def s_hole(t, dur):
        base = load(bx("ed_hole")).copy()
        for b, t0, t1 in ED_BOXES["hole"]:
            highlight(base, t, b, start=t0, dur=t1)
        img = zoom(base, lerp(1.0, 1.35, ease(t / dur)), (0.62, 0.55))
        caption(img, t, dur, "Hole tab", "Par, tees, aim points, a pin for each day")
        return img

    def s_shapes(t, dur):
        base = load(bx("ed_shapes")).copy()
        for b, t0, t1 in ED_BOXES["shapes"]:
            highlight(base, t, b, start=t0, dur=t1)
        img = zoom(base, lerp(1.05, 1.3, ease(t / dur)), (0.45, 0.5))
        caption(img, t, dur, "Shapes tab", "Greens, fairways, bunkers, water, paths")
        return img

    def s_edit(t, dur):
        # the map on hole 1's green; the changes land 2.2 s in (frame 26 of the recording, saved from 40)
        f = 20 if t < 2.2 else min(39, 26 + int((t - 2.2) * 30))
        img = load(vid("edit_all", f"f{f:05d}.png")).copy()
        highlight(img, t, (722, 492, 788, 558), start=2.4, dur=dur)                 # (the bunker)
        highlight(img, t, (566, 486, 626, 546), start=3.4, dur=dur, color=GREEN)    # (the tree)
        highlight(img, t, (1194, 168, 1260, 202), start=dur - 3.0, dur=dur + 1)    # (Undo)
        img = zoom(img, lerp(1.25, 1.6, ease(t / dur)), (0.4, 0.42))
        caption(img, t, dur, "Draw it on the photo", "A new bunker, a new tree")
        return img

    def s_tabs(t, dur):
        keys = ["ed_trees", "ed_tall", "ed_course", "ed_grass"]
        labels = ["Trees and forests", "Tall grass", "The course's look", "Grass on every surface"]
        seg = dur / 4
        k = min(3, int(t / seg))
        img = still(bx(keys[k]), t - k * seg, seg + 0.5, 1.0, 1.08, (0.6, 0.5), (0.62, 0.5))
        if k > 0 and t - k * seg < 0.4:
            img = Image.blend(still(bx(keys[k - 1]), t - (k - 1) * seg, seg + 0.5, 1.0, 1.08, (0.6, 0.5), (0.62, 0.5)), img, ease((t - k * seg) / 0.4))
        img = img.copy()
        chip(img, t - k * seg, labels[k], xy=(80, 880), start=0.1, dur=seg + 0.2)
        return img

    def s_save_ed(t, dur):
        f = 39 if t < 0.8 else min(150, 40 + int((t - 0.8) * 30))
        base = load(vid("edit_all", f"f{f:05d}.png")).copy()
        highlight(base, t, (1536, 168, 1606, 202), start=0.3, dur=dur + 1, color=GREEN)   # (Save)
        img = zoom(base, lerp(1.0, 1.5, ease(t / dur)), (0.62, 0.2))
        badge(img, t, "In the game in seconds: only what changed", (700, 620), start=1.8, f=F_BOLD(42), fill=GREEN)
        return img

    # ---- 4. the designer in a round ------------------------------------------------------------------
    def s_designer(t, dur):
        img = foot("d_open", t, dur, z0=1.0, z1=1.06, c=(0.5, 0.5), boxes=[("d_tabs", 2.6, dur)],
                   cap=("Press R in a round", "The course designer: every change at once"))
        badge(img, t, "R", (1100, 150), start=0.9, f=F_BLACK(70), dur=2.6)
        return img

    def s_grass(t, dur):
        return foot("d_grass", t, dur, start=0.4, chips=[("Rough: longer", 0.6, 3.2), ("Rough: golder", 3.4, 5.6),
                                                          ("Tall grass: gold", 5.7, 8.2), ("More wildflowers", 8.3, dur)],
                    cap=("Grass tab", "How much, how tall, what colour"))

    def s_trees_all(t, dur):
        return foot("d_trees_all", t, dur, boxes=[("d_all_trees", 0.6, dur)],
                    cap=("Trees tab", "All trees: How many"))

    def s_species(t, dur):
        return foot("d_species", t, dur, boxes=[("d_pine", 0.5, dur)],
                    chips=[("Pines drawn as beeches", 1.0, 2.6), ("…and 160% as big", 2.7, dur)],
                    cap=("Each species", "Its model, its size, how many"))

    def s_pick(t, dur):
        return foot("d_pick", t, dur, boxes=[("d_picked", 1.2, dur)],
                    chips=[("Autumn red", 2.0, 4.1), ("Brighter leaves", 4.2, 5.5), ("Another model", 5.6, 6.9), ("120% as big", 7.0, dur)],
                    cap=("Click a tree to pick it", "Species, model, height, leaf colour"))

    def s_move(t, dur):
        return foot("d_move", t, dur, boxes=[("d_picked_btns", 0.2, 2.6)],
                    chips=[("Move it", 0.4, 2.5), ("Take it out", 2.6, dur)],
                    cap=("Move it, or take it out",))

    ADD_ZOOM = 4.0

    def s_add(t, dur):
        if t < ADD_ZOOM:
            base = D["d_add"].frame(99).copy()
            highlight(base, t, BOX["d_addtool"], start=0.4, dur=ADD_ZOOM + 1)
            highlight(base, t, BOX["d_addrow"], start=1.6, dur=ADD_ZOOM + 1, color=GREEN)
            img = zoom(base, 2.0, (0.15, 0.33))
            if t > ADD_ZOOM - 0.45:
                img = Image.blend(img, D["d_add"].frame(0), ease((t - (ADD_ZOOM - 0.45)) / 0.45))
            return img
        return foot("d_add", t - ADD_ZOOM, dur - ADD_ZOOM, chips=[("Click: a tree", 0.6, dur - ADD_ZOOM)],
                    cap=("Add a tree", "Any species, any height, anywhere"))

    def s_rocks(t, dur):
        return foot("d_rocks", t, dur, boxes=[("d_tabs", 0.2, dur)],
                    chips=[("Rocks", 0.5, 4.9), ("Bushes", 5.0, dur)],
                    cap=("Rocks and bushes", "Click to add, pick one to change it"))

    def s_save(t, dur):
        img = foot("d_tee_add", t, dur, start=1.0, z0=1.0, z1=1.25, c=(0.3, 0.6), boxes=[("d_save_trees", 2.0, dur, GREEN)])
        badge(img, t, "Saved for this course", (1080, 520), start=2.6, f=F_BOLD(42), fill=GREEN)
        return img

    def s_play(t, dur):
        img = D["d_play"].frame(t + 0.6).copy()
        caption(img, t, dur, "Play your version", "The ball meets what you added", x=80, y=760)
        return img

    # ---- 5. free, open source, call to action ---------------------------------------------------------
    def s_free(t, dur):
        img = fly_end.frame(t).filter(ImageFilter.GaussianBlur(4 * ease(t / 0.8)))
        img = vignette_dim(img, 0.5 * ease(t / 0.8))
        a = ease((t - 0.3) / 0.5)
        shadow_text(img, (W / 2, 400), "FREE", F_BLACK(200), fill=GOLD, anchor="mm", alpha=a, shadow=10)
        shadow_text(img, (W / 2, 600), "Open source  ·  GPL-3.0", F_BOLD(64), anchor="mm", alpha=ease((t - 1.6) / 0.5))
        return img

    def s_cta(t, dur):
        img = fly_end.frame(t + 18).copy()
        img = vignette_dim(img, 0.5 * ease(t / 0.8))
        a = ease((t - 0.3) / 0.6)
        shadow_text(img, (W / 2 - 4, 330), "OpenTee", F_BLACK(140), anchor="rm", alpha=a)
        shadow_text(img, (W / 2 - 4, 330), "Golf", F_BLACK(140), fill=GREEN, anchor="lm", alpha=a)
        shadow_text(img, (W / 2, 450), "Free for Windows  ·  " + SITE, F_SEMI(46), anchor="mm", alpha=ease((t - 1.0) / 0.5))
        badge(img, t, "Join the Discord: " + DISCORD, (W / 2 - 330, 600), start=2.4, f=F_BOLD(40), fill=(150, 160, 250))
        shadow_text(img, (W / 2, 730), "Contribute on GitHub  ·  " + GITHUB, F_SEMI(38), fill=(210, 235, 210), anchor="mm", alpha=ease((t - 3.4) / 0.5))
        return img

    return [
        ("01_open", 5.8, s_open),
        ("02_title", 6.8, s_title),
        ("03_map", 0, s_map),
        ("04_search", 0, s_search),
        ("05_build", 0, s_build),
        ("06_ready", 7.0, s_ready),
        ("07_editor", 0, s_editor),
        ("08_hole", 0, s_hole),
        ("09_shapes", 0, s_shapes),
        ("10_edit", 0, s_edit),
        ("11_tabs", 0, s_tabs),
        ("12_save", 0, s_save_ed),
        ("13_designer", 0, s_designer),
        ("14_grass", 0, s_grass),
        ("15_trees_all", 0, s_trees_all),
        ("16_species", 0, s_species),
        ("17_pick", 0, s_pick),
        ("18_move", 0, s_move),
        ("19_add", 0, s_add),
        ("20_rocks", 0, s_rocks),
        ("21_save", 0, s_save),
        ("22_play", 9.0, s_play),
        ("23_free", 6.0, s_free),
        ("24_cta", 10.0, s_cta),
    ]


# filled in from the editor and builder stills
SEARCH_BOXES = [((1450, 228, 1870, 264), 0.5, 3.4), ((1446, 420, 1872, 502), 3.4, 8.0), ((1450, 571, 1870, 608), 8.0, 99)]
ED_BOXES = {"hole": [((1446, 350, 1830, 486), 0.6, 3.4), ((1446, 528, 1808, 554), 3.0, 5.6), ((1750, 586, 1858, 786), 5.0, 8.4), ((1446, 958, 1862, 1036), 7.8, 99)], "shapes": [((1448, 344, 1870, 452), 0.6, 4.6), ((1448, 452, 1870, 512), 4.2, 99)]}
EDIT_AT = 3.0
EDIT_BOXES = []
EDIT_C = (0.4, 0.5)
SAVE_ED = (1538, 170, 1604, 200)
