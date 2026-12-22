"""The 0.45 "what's new" video's scenes, in order: (voice-over key, minimum seconds, render(t, dur) -> image).

Footage from capture045.py (Saved/Screenshots/vid/<name>), menu stills in stills/. Never Pebble Beach:
Majestic Springs, Banff and TPC Sawgrass here.
"""
import os

from PIL import Image, ImageDraw, ImageFilter

SITE = "socman1984-hub.github.io/OpenTeeGolf"
GITHUB = "github.com/socman1984-hub/OpenTeeGolf"
DISCORD = "discord.gg/YNsyWkCayd"
HERE = os.path.dirname(os.path.abspath(__file__))
STILLS = os.path.join(HERE, "stills")


def build(g):
    W, H = g["W"], g["H"]
    SHOTS = g["SHOTS"]
    Seq, caption, badge, highlight, shadow_text, panel = (g[k] for k in (
        "Seq", "caption", "badge", "highlight", "shadow_text", "panel"))
    ease, ease_out, lerp, load = g["ease"], g["ease_out"], g["lerp"], g["load"]
    F_BLACK, F_BOLD, F_SEMI, F_REG = g["F_BLACK"], g["F_BOLD"], g["F_SEMI"], g["F_REG"]
    GREEN, GOLD, WHITE, DARK = g["GREEN"], g["GOLD"], g["WHITE"], g["DARK"]
    vignette_dim = g["vignette_dim"]
    st = lambda n: os.path.join(STILLS, n + ".png")
    BLUE = (150, 160, 250)
    CYAN = (110, 210, 235)
    ORANGE = (235, 150, 90)

    def seq(name, fallback=None):
        try:
            return Seq(name)
        except SystemExit:
            return Seq(fallback) if fallback else None

    hero = seq("c_hero", "c_mist_a")
    mist_a, mist_b = seq("c_mist_a"), seq("c_mist_b")
    slope_lie, slope_shot = seq("w_slope_lie"), seq("w_slope_shot")
    cloud = seq("c_cloudt_hi", "c_mist_a")   # (a fixed view, 20 s played at 5x: the soft shadows visibly sweep across)
    alpine = seq("c_alpine", "c_mist_a")
    warm = seq("c_warm", "c_mist_a")
    floor = seq("c_floor", "c_alpine") or alpine
    divot, splash = seq("c_divot3", "c_mist_b"), seq("c_splash3", "c_mist_b")
    bunker = seq("c_bunker3", "c_mist_b")
    ducks, mower = seq("c_ducks2", "c_mist_a"), seq("c_mower3", "c_mist_a")   # (25 m and 80 m back)
    building = seq("c_building", "c_alpine")

    def zoom(im, z, c):
        if z <= 1.0001:
            return im
        w, h = W / z, H / z
        x0 = min(max(c[0] * W - w / 2, 0), W - w)
        y0 = min(max(c[1] * H - h / 2, 0), H - h)
        return im.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)

    def chip(img, t, text, xy=(80, 80), start=0.0, dur=None, fill=(10, 20, 14), f=None):
        a = ease((t - start) / 0.3)
        if dur is not None:
            a *= 1 - ease((t - (dur - 0.35)) / 0.3)
        if a <= 0:
            return
        f = f or F_BOLD(40)
        d = ImageDraw.Draw(img)
        tw = d.textlength(text, font=f)
        dx = (1 - ease_out((t - start) / 0.4)) * 30
        panel(img, (xy[0] + dx, xy[1], xy[0] + dx + tw + 56, xy[1] + 72), radius=36, alpha=0.78 * a, fill=fill)
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).text((xy[0] + dx + 28, xy[1] + 36), text, font=f, fill=WHITE + (int(255 * a),), anchor="lm")
        img.paste(layer, (0, 0), layer)

    def chips(img, t, items, xy):
        """[(text, t0, t1)]: one at a time at xy."""
        for text, t0, t1 in items:
            if t0 <= t < t1 + 0.4:
                chip(img, t - t0, text, xy=xy, dur=t1 - t0)

    def seqs(t, parts):
        """[(Seq, seconds, speed, start)]: played one after another with a short crossfade."""
        t0 = 0.0
        for i, (sq, secs, speed, s0) in enumerate(parts):
            if t < t0 + secs or i == len(parts) - 1:
                im = sq.frame(s0 + (t - t0) * speed)
                if i > 0 and t - t0 < 0.35:
                    p, ps, pspeed, ps0 = parts[i - 1]
                    im = Image.blend(p.frame(ps0 + ps * pspeed), im, ease((t - t0) / 0.35))
                return im.copy()
            t0 += secs
        return parts[-1][0].frame(0).copy()

    def ui(name, t, dur, z0, z1, c0, c1, boxes=(), dim_right=None):
        """A menu still: highlights (box, start, end[, colour]) drawn on it, then a slow zoom c0 -> c1."""
        img = load(st(name)).copy()
        if dim_right:
            right = img.crop((dim_right, 0, W, H)).filter(ImageFilter.GaussianBlur(30))
            img.paste(Image.blend(right, Image.new("RGB", right.size, (8, 16, 11)), 0.6), (dim_right, 0))
        for b, t0, t1, *col in boxes:
            highlight(img, t, b, start=t0, dur=t1, color=col[0] if col else GOLD)
        u = ease(t / dur)
        return zoom(img, lerp(z0, z1, u), (lerp(c0[0], c1[0], u), lerp(c0[1], c1[1], u)))

    def stills_seq(t, parts):
        """[(still name, seconds, z0, z1, c0, c1)] one after another, crossfaded."""
        t0 = 0.0
        prev = None
        for i, (name, secs, z0, z1, c0, c1) in enumerate(parts):
            if t < t0 + secs or i == len(parts) - 1:
                u = ease((t - t0) / secs)
                im = zoom(load(st(name)).copy(), lerp(z0, z1, u), (lerp(c0[0], c1[0], u), lerp(c0[1], c1[1], u)))
                if prev and t - t0 < 0.4:
                    pn, ps, pz0, pz1, pc0, pc1 = prev
                    pim = zoom(load(st(pn)).copy(), pz1, pc1)
                    im = Image.blend(pim, im, ease((t - t0) / 0.4))
                return im
            t0 += secs
            prev = parts[i]

    def corner(img, t, text, dur, start=0.4):
        a = ease((t - start) / 0.5) * (1 - ease((t - (dur - 0.8)) / 0.5))
        shadow_text(img, (W - 80, 100), text, F_SEMI(40), anchor="ra", alpha=a)

    # ---- 1. open, title ---------------------------------------------------------------------------
    def s_open(t, dur):
        img = mist_a.frame(t).copy()
        corner(img, t, "Majestic Springs  ·  an early tee time", dur, 1.0)
        return img

    def s_title(t, dur):
        img = hero.frame(min(t + 1.0, hero.seconds - 0.1)).copy()
        img = vignette_dim(img, 0.42 * ease(t / 0.8))
        a = ease((t - 0.2) / 0.5)
        y = 330 - 24 * (1 - ease_out((t - 0.2) / 0.7))
        shadow_text(img, (W / 2 - 4, y), "OpenTee", F_BLACK(140), anchor="rm", alpha=a)
        shadow_text(img, (W / 2 - 4, y), "Golf", F_BLACK(140), fill=GREEN, anchor="lm", alpha=a)
        s = ease_out((t - 0.8) / 0.35)
        if s > 0:
            shadow_text(img, (W / 2, y + 150), "0.45", F_BLACK(int(110 + 40 * (1 - s))), fill=GOLD, anchor="mm", alpha=s)
        shadow_text(img, (W / 2, y + 255), "What's new", F_SEMI(56), anchor="mm", alpha=ease((t - 1.3) / 0.5))
        items = [("Sloped lies", GOLD), ("Regional scenery", GREEN), ("Online with a code", GOLD), ("Your own AI assistant", GREEN)]
        d = ImageDraw.Draw(img)
        f = F_BLACK(40)
        widths = [d.textlength(x, font=f) + 52 for x, _ in items]
        x = (W - sum(widths) - 30 * (len(items) - 1)) / 2 + 26
        for k, ((txt, col), w_) in enumerate(zip(items, widths)):
            badge(img, t, txt, (x, y + 400), start=2.0 + k * 0.7, f=f, fill=col)
            x += w_ + 30
        return img

    # ---- 2. sloped lies ---------------------------------------------------------------------------
    # w_slope_lie: 5 s at the ball, 54 yd out on the 1st, ball below the feet; w_slope_shot: struck at 0.3 s
    LIE_BOX = (26, 122, 400, 192)     # (the lie, its effect and the caddie: top left of the HUD)

    def s_slope(t, dur):
        a_end = 6.5
        if t < a_end:
            img = slope_lie.frame(min(t * slope_lie.seconds / a_end * 0.98, slope_lie.seconds - 0.05)).copy()
            highlight(img, t, LIE_BOX, start=1.6, dur=a_end)
            img = zoom(img, lerp(1.0, 2.6, ease((t - 0.6) / 1.4)), (0.12, 0.12))
            chips(img, t, [("Uphill: higher  ·  downhill: lower", 0.4, 3.4), ("The line under your lie says what to expect", 3.4, a_end)], (700, 900))
        else:
            ct = t - a_end
            img = slope_shot.frame(min(ct * 0.9, slope_shot.seconds - 0.05)).copy()
            if ct < 0.4:
                im0 = zoom(slope_lie.frame(slope_lie.seconds - 0.05).copy(), 2.6, (0.12, 0.12))
                img = Image.blend(im0, img, ease(ct / 0.4))
            chips(img, ct, [("Ball below your feet: it starts right and fades", 0.5, 5.0),
                            ("Your caddie allows for it in the club and the aim", 5.0, dur - a_end)], (80, 900))
        if t < 3.0:
            shadow_text(img, (W - 80, 120), "Sloped lies", F_BLACK(72), anchor="ra", alpha=ease((t - 0.2) / 0.4) * (1 - ease((t - 2.4) / 0.5)))
        return img

    # ---- 3. scenery for each region ------------------------------------------------------------------
    def s_region(t, dur):
        seg = dur / 3
        img = seqs(t, [(hero, seg, 1.0, 1.0), (alpine, seg, 1.0, 0.0), (warm, seg, 1.0, 0.0)])
        chips(img, t, [("Parkland  ·  Majestic Springs", 0.4, seg), ("Alpine  ·  Banff", seg + 0.2, 2 * seg),
                       ("Warm  ·  TPC Sawgrass", 2 * seg + 0.2, dur)], (80, 900))
        if t < 2.2:
            shadow_text(img, (W - 80, 110), "Scenery for every region", F_BOLD(56), anchor="ra",
                        alpha=ease((t - 0.2) / 0.4) * (1 - ease((t - 1.8) / 0.4)))
        return img

    def s_air(t, dur):
        seg = dur / 3
        if t < seg:
            img = zoom(load(st("floor")).copy(), lerp(1.45, 1.6, ease(t / seg)), (0.36, 0.62))
        else:
            img = seqs(t - seg, [(mist_b, seg, 1.0, 0.5), (cloud, seg, 5.0, 0.0)])
            if t - seg < 0.35:
                img = Image.blend(zoom(load(st("floor")).copy(), 1.6, (0.36, 0.62)), img, ease((t - seg) / 0.35))
        chips(img, t, [("A forest floor under the trees", 0.4, seg), ("Morning mist and dew", seg + 0.2, 2 * seg),
                       ("Cloud shadows drifting across (5× speed)", 2 * seg + 0.2, dur)], (80, 900))
        return img

    def s_turf(t, dur):
        seg = dur / 3
        img = stills_seq(t, [("editor_grass", seg, 1.15, 1.3, (0.25, 0.4), (0.25, 0.42))])
        if t >= seg:
            # (the 6th's smooth front-left bunker, filmed from well back: no close-up of the sand)
            img = bunker.frame(min(t - seg, bunker.seconds - 0.05)).copy()
            if t - seg < 0.4:
                img = Image.blend(zoom(load(st("editor_grass")).copy(), 1.3, (0.25, 0.42)), img, ease((t - seg) / 0.4))
        if t >= 2 * seg:
            img = building.frame(t - 2 * seg).copy()
            if t - 2 * seg < 0.4:
                img = Image.blend(bunker.frame(min(seg, bunker.seconds - 0.05)).copy(), img, ease((t - 2 * seg) / 0.4))
        chips(img, t, [("Bentgrass · Bermuda · ryegrass · fine fescue", 0.3, seg), ("Bunkers with their proper depth", seg + 0.2, 2 * seg),
                       ("Buildings to suit the region", 2 * seg + 0.2, dur)], (80, 900))
        return img

    def s_marks(t, dur):
        # (the divot and the bunker splash as filmed from a couple of metres back, never pushed in; ducks; the mower)
        if t < 3.2:
            img = zoom(divot.frame(0.4 + t * 1.1).copy(), lerp(1.0, 1.1, ease(t / 3.2)), (0.5, 0.5))
        elif t < 6.4:
            u = (t - 3.2) / 3.2
            img = zoom(splash.frame(0.6 + (t - 3.2) * 1.2).copy(), lerp(1.0, 1.08, ease(u)), (0.5, 0.5))
        elif t < 9.2:
            img = ducks.frame(0.5 + (t - 6.4) * 1.5).copy()
        else:
            # (the mower driving its lane, at 4x: it creeps along at walking pace)
            img = zoom(mower.frame(min(40.0 + (t - 9.2) * 4.0, mower.seconds - 0.05)).copy(), 1.35, (0.6, 0.55))
        chips(img, t, [("A divot from an iron", 0.3, 3.1), ("Sand from a bunker", 3.3, 6.3),
                       ("Ducks on the ponds", 6.5, 9.1), ("Mowers out in the distance", 9.3, dur)], (80, 900))
        return img

    # ---- 4. online, swing meter -----------------------------------------------------------------------
    def s_online(t, dur):
        img = ui("menu_1", t, dur, 1.15, 1.35, (0.6, 0.38), (0.7, 0.36), boxes=[((1078, 350, 1862, 418), 0.8, dur)], dim_right=None)
        chips(img, t, [("Host, and give them the game code", 0.6, 3.6), ("No router set-up for most homes", 3.6, dur)], (80, 900))
        return img

    def s_swing(t, dur):
        seg = dur / 3
        img = stills_seq(t, [("swing_power", seg, 1.5, 1.7, (0.5, 0.36), (0.5, 0.33)), ("swing_strike", seg, 1.7, 1.8, (0.5, 0.33), (0.5, 0.33)),
                             ("swing_flight", seg, 1.0, 1.06, (0.5, 0.5), (0.5, 0.5))])
        chips(img, t, [("X: the swing meter", 0.3, seg), ("Set the power at the gold tick", seg + 0.1, 2 * seg),
                       ("Strike on the line: straight", 2 * seg + 0.1, dur)], (80, 110))
        return img

    # ---- 5. practice plan, handicap, highlights, conditions ----------------------------------------------
    def s_better(t, dur):
        seg = dur / 3
        img = stills_seq(t, [("plan_menu_2", seg * 1.2, 1.08, 1.16, (0.5, 0.4), (0.45, 0.36)),
                             ("plan_menu_4", seg * 0.9, 1.2, 1.3, (0.35, 0.45), (0.35, 0.45)),
                             ("settings_2", seg * 0.9, 1.3, 1.4, (0.45, 0.32), (0.45, 0.3))])
        chips(img, t, [("Your practice plan: where you lose strokes", 0.3, seg * 1.2),
                       ("A handicap and highlights from your rounds", seg * 1.2 + 0.2, seg * 2.1),
                       ("Course conditions: firm or soft", seg * 2.1 + 0.2, dur)], (80, 900))
        return img

    # ---- 6. camera, brightness -------------------------------------------------------------------------
    def s_camera(t, dur):
        a_end = dur * 0.45
        if t < a_end:
            img = slope_shot.frame(min(3.0 + t * 0.8, slope_shot.seconds - 0.05)).copy()
            chip(img, t, "The ball and the pin, both in the picture", xy=(80, 900), start=0.3, dur=a_end)
            return img
        ct = t - a_end
        seg = (dur - a_end) / 2
        img = stills_seq(ct, [("roundmenu_camera", seg, 1.5, 1.65, (0.75, 0.48), (0.75, 0.48)),
                              ("settings_0", seg, 1.6, 1.75, (0.35, 0.38), (0.35, 0.38))])
        if ct < 0.4:
            img = Image.blend(slope_shot.frame(min(3.0 + a_end * 0.8, slope_shot.seconds - 0.05)).copy(), img, ease(ct / 0.4))
        chips(img, ct, [("The Camera tab: press M", 0.2, seg), ("Picture brightness", seg + 0.2, dur - a_end)], (80, 900))
        return img

    # ---- 7. your own AI assistant ------------------------------------------------------------------------
    PROMPT = "Hole 7 at Majestic Springs: make it look like my photo across the pond"
    REPLIES = ["Looking at hole 7 from above, and at your photo...",
               "The photo shows a broken line of stacked stones behind the green,",
               "and two rock piles at the water's edge on the far bank.",
               "Laid 4 lines of field stones and 2 piles. They're on the",
               "AI assistant tab, with Keep or Remove for each."]

    def terminal(img, t, x=1010, y=150, w=850, h=560):
        """A Claude Code window, the request typed, then its answer line by line."""
        a = ease(t / 0.4)
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        d.rounded_rectangle((x, y, x + w, y + h), radius=18, fill=(22, 22, 26, int(238 * a)), outline=(80, 80, 90, int(255 * a)), width=2)
        d.rounded_rectangle((x, y, x + w, y + 50), radius=18, fill=(40, 40, 46, int(255 * a)))
        d.rectangle((x, y + 32, x + w, y + 50), fill=(40, 40, 46, int(255 * a)))
        for k, c in enumerate(((237, 106, 94), (245, 191, 79), (98, 197, 84))):
            d.ellipse((x + 22 + k * 28, y + 17, x + 38 + k * 28, y + 33), fill=c + (int(255 * a),))
        d.text((x + w / 2, y + 25), "Claude Code  ·  OpenTeeGolf course helper", font=F_SEMI(24), fill=(200, 200, 210, int(255 * a)), anchor="mm")
        f, fb = F_REG(27), F_BOLD(27)
        n = int(max(0, t - 0.6) * 32)
        typed = PROMPT[:n]
        lines = []
        import textwrap
        for k, ln in enumerate(textwrap.wrap(typed, 46)):
            lines.append(("> " if k == 0 else "  ") + ln)
        yy = y + 80
        for ln in lines:
            d.text((x + 30, yy), ln, font=fb, fill=(235, 235, 240, int(255 * a)))
            yy += 40
        done = 0.6 + len(PROMPT) / 32 + 0.4
        if t > done:
            yy += 18
            shown = int((t - done) / 0.55) + 1
            for k, r in enumerate(REPLIES[:shown]):
                col = (217, 119, 87) if k == 0 else (210, 210, 215)
                d.text((x + 30, yy), ("● " if k == 0 else "  ") + r, font=f, fill=col + (int(255 * a),))
                yy += 40
        img.paste(layer, (0, 0), layer)

    def s_ai(t, dur):
        a_end = dur * 0.5
        if t < a_end:
            img = load(st("editor_assist")).copy()
            img = vignette_dim(img, 0.35)
            terminal(img, t)
            chip(img, t, "Claude Code, Claude Desktop and the like", xy=(80, 900), start=0.3, dur=a_end)
            return img
        ct = t - a_end
        img = ui("editor_assist", ct, dur - a_end, 1.0, 1.3, (0.6, 0.6), (0.72, 0.7),
                 boxes=[((1446, 700, 1874, 1050), 0.5, dur - a_end)])
        if ct < 0.4:
            im0 = vignette_dim(load(st("editor_assist")).copy(), 0.35)
            terminal(im0, a_end)
            img = Image.blend(im0, img, ease(ct / 0.4))
        chips(img, ct, [("Every change marked on the map", 0.3, (dur - a_end) / 2),
                        ("Keep or Remove each one", (dur - a_end) / 2, dur - a_end)], (80, 900))
        return img

    def s_ai_future(t, dur):
        a_end = dur * 0.6
        if t < a_end:
            img = vignette_dim(hero.frame(min(t * 0.8 + 2, hero.seconds - 0.1)).copy(), 0.5 * ease(t / 0.6))
            shadow_text(img, (W / 2, 330), "Experimental", F_BLACK(110), fill=GOLD, anchor="mm", alpha=ease((t - 0.2) / 0.4))
            shadow_text(img, (W / 2, 450), "and a work in progress", F_SEMI(60), anchor="mm", alpha=ease((t - 0.8) / 0.4))
            badge(img, t, "The future of course creation: it will keep getting better", (W / 2 - 660, 620), start=2.6, f=F_BOLD(44), fill=GREEN)
            return img
        ct = t - a_end
        img = ui("editor_versions", ct, dur - a_end, 1.0, 1.12, (0.7, 0.4), (0.75, 0.38))
        chip(img, ct, "Versions: every save kept, put any one back", xy=(80, 900), start=0.3, dur=dur - a_end)
        if ct < 0.4:
            im0 = vignette_dim(hero.frame(min(a_end * 0.8 + 2, hero.seconds - 0.1)).copy(), 0.5)
            img = Image.blend(im0, img, ease(ct / 0.4))
        return img

    # ---- 8. and more ------------------------------------------------------------------------------------
    def s_more(t, dur):
        img = vignette_dim(alpine.frame(min(t, alpine.seconds - 0.1)).copy(), 0.4)
        shadow_text(img, (W / 2, 260), "And more", F_BLACK(84), anchor="mm", alpha=ease((t - 0.1) / 0.3))
        items = ["Spin fixed for launch monitors whose numbers don't add up", "Canadian courses on Canada's own 1 m lidar",
                 "Streams that keep to their channels"]
        f = F_BOLD(44)
        d = ImageDraw.Draw(img)
        for i, it in enumerate(items):
            tw = d.textlength(it, font=f)
            badge(img, t, it, (W / 2 - tw / 2, 430 + i * 120), start=0.3 + i * 0.9, f=f, fill=GREEN if i % 2 else GOLD)
        return img

    # ---- 9. update, call to action ----------------------------------------------------------------------
    def s_update(t, dur):
        img = hero.frame(max(0.0, hero.seconds - 0.1 - t)).copy()
        img = vignette_dim(img, 0.3 * ease(t / 0.6))
        shadow_text(img, (W / 2, 470), "Already playing?", F_BLACK(84), anchor="mm", alpha=ease((t - 0.2) / 0.4))
        badge(img, t, "The game offers the update when you start it", (W / 2 - 520, 610), start=0.9, f=F_BOLD(42), fill=GREEN)
        return img

    def s_cta(t, dur):
        img = mist_a.frame(min(t * 0.9 + 1.0, mist_a.seconds - 0.1)).copy()
        img = vignette_dim(img, 0.5 * ease(t / 0.8))
        a = ease((t - 0.3) / 0.6)
        shadow_text(img, (W / 2 - 4, 330), "OpenTee", F_BLACK(140), anchor="rm", alpha=a)
        shadow_text(img, (W / 2 - 4, 330), "Golf", F_BLACK(140), fill=GREEN, anchor="lm", alpha=a)
        shadow_text(img, (W / 2, 450), "Free for Windows  ·  " + SITE, F_SEMI(46), anchor="mm", alpha=ease((t - 1.0) / 0.5))
        badge(img, t, "Join the Discord: " + DISCORD, (W / 2 - 330, 600), start=2.2, f=F_BOLD(40), fill=BLUE)
        shadow_text(img, (W / 2, 730), "Contribute on GitHub  ·  " + GITHUB, F_SEMI(38), fill=(210, 235, 210), anchor="mm", alpha=ease((t - 3.2) / 0.5))
        return img

    return [
        ("01_open", 5.6, s_open),
        ("02_title", 8.0, s_title),
        ("03_slope", 0, s_slope),
        ("04_region", 0, s_region),
        ("05_air", 0, s_air),
        ("06_turf", 0, s_turf),
        ("07_marks", 12.5, s_marks),
        ("08_online", 0, s_online),
        ("09_swing", 0, s_swing),
        ("10_better", 0, s_better),
        ("11_camera", 0, s_camera),
        ("12_ai", 0, s_ai),
        ("13_ai_future", 0, s_ai_future),
        ("14_more", 0, s_more),
        ("15_update", 5.5, s_update),
        ("16_cta", 9.5, s_cta),
    ]
