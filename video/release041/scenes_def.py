"""The 0.41 "what's new" video's scenes, in order: (voice-over key, minimum seconds, render(t, dur) -> image).

Stills shot at 1600x900 are drawn at 1920x1080, so their boxes here are their 1600 pixels x 1.2 (S12).
"""
import os

from PIL import Image, ImageDraw, ImageFilter

SITE = "socman1984-hub.github.io/OpenTeeGolf"
GITHUB = "github.com/socman1984-hub/OpenTeeGolf"
DISCORD = "discord.gg/YNsyWkCayd"


def S12(*b):
    return tuple(round(v * 1.2) for v in b)


def build(g):
    W, H = g["W"], g["H"]
    SHOTS = g["SHOTS"]
    Seq, still, caption, badge, highlight, shadow_text, panel = (g[k] for k in (
        "Seq", "still", "caption", "badge", "highlight", "shadow_text", "panel"))
    ease, ease_out, lerp, load = g["ease"], g["ease_out"], g["lerp"], g["load"]
    F_BLACK, F_BOLD, F_SEMI, F_REG = g["F_BLACK"], g["F_BOLD"], g["F_SEMI"], g["F_REG"]
    GREEN, GOLD, WHITE, DARK = g["GREEN"], g["GOLD"], g["WHITE"], g["DARK"]
    vignette_dim = g["vignette_dim"]
    shot = lambda n: os.path.join(SHOTS, n + ".png")
    BLUE = (150, 160, 250)

    hero = Seq("c_hero")
    to_rough, rough_lie = Seq("w_to_rough"), Seq("w_rough_lie")
    tee, ask, ground, tshot = Seq("w_tee_caddie"), Seq("w_caddie_ask"), Seq("w_ground"), Seq("w_shot")
    storm_tee, storm_shot = Seq("w_storm_tee"), Seq("w_storm_shot")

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

    def number(img, t, n, start=0.15):
        """The feature's number, top left: a small gold disc, so the video reads as a list."""
        a = ease((t - start) / 0.3)
        if a <= 0:
            return
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        d.ellipse((60, 52, 140, 132), fill=GOLD + (int(240 * a),))
        d.text((100, 92), str(n), font=F_BLACK(46), fill=DARK + (int(255 * a),), anchor="mm")
        img.paste(layer, (0, 0), layer)

    def blend_cut(a_img, b_fn, t, cut, fade=0.4):
        """b after `cut`, crossfading from a_img over `fade` seconds."""
        if t < cut:
            return a_img
        b = b_fn()
        return b if t >= cut + fade else Image.blend(a_img, b, ease((t - cut) / fade))

    def ui(name, t, dur, z0, z1, c0, c1, boxes=()):
        """A menu still: highlights (box, start, end, colour) drawn on it, then a slow zoom c0 -> c1."""
        img = load(shot(name)).copy()
        for b, t0, t1, *col in boxes:
            highlight(img, t, b, start=t0, dur=t1, color=col[0] if col else GOLD)
        u = ease(t / dur)
        return zoom(img, lerp(z0, z1, u), (lerp(c0[0], c1[0], u), lerp(c0[1], c1[1], u)))

    # ---- 1. open, title ---------------------------------------------------------------------------
    def s_open(t, dur):
        img = hero.frame(t).copy()
        a = ease((t - 1.0) / 0.6) * (1 - ease((t - (dur - 0.8)) / 0.5))
        shadow_text(img, (W - 90, 110), "Majestic Springs  ·  the 6th", F_SEMI(40), anchor="ra", alpha=a)
        return img

    def s_title(t, dur):
        img = hero.frame(min(t + 5.0, hero.seconds - 0.1)).copy()
        img = vignette_dim(img, 0.4 * ease(t / 0.8))
        a = ease((t - 0.2) / 0.5)
        y = 360 - 24 * (1 - ease_out((t - 0.2) / 0.7))
        shadow_text(img, (W / 2 - 4, y), "OpenTee", F_BLACK(140), anchor="rm", alpha=a)
        shadow_text(img, (W / 2 - 4, y), "Golf", F_BLACK(140), fill=GREEN, anchor="lm", alpha=a)
        # (the version pops in like a stamp)
        s = ease_out((t - 0.8) / 0.35)
        if s > 0:
            shadow_text(img, (W / 2, y + 150), "0.41", F_BLACK(int(110 + 40 * (1 - s))), fill=GOLD, anchor="mm", alpha=s)
        shadow_text(img, (W / 2, y + 255), "What's new", F_SEMI(56), anchor="mm", alpha=ease((t - 1.3) / 0.5))
        for k, (txt, col) in enumerate([("Virtual caddie", GOLD), ("Second screen", GREEN), ("Shape the ground", GOLD)]):
            badge(img, t, txt, (W / 2 - 610 + k * 430, y + 400), start=2.4 + k * 0.7, f=F_BLACK(44), fill=col)
        return img

    # ---- 2. the caddie ------------------------------------------------------------------------------
    CADDIE_LINE = (28, 182, 362, 230)          # (the HUD's caddie line, top left)

    def s_caddie(t, dur):
        img = tee.frame(t).copy()
        highlight(img, t, CADDIE_LINE, start=1.2, dur=dur)
        img = zoom(img, lerp(1.0, 2.1, ease((t - 0.4) / 2.2)), (0.18, 0.2))
        caption(img, t, dur, "Virtual caddie", "A club for every shot, from your own distances", x=1000, y=860)
        return img

    def bubble(img, t, text, who, xy, start, col):
        """A chat line: who said what (the caddie's is its real answer from the run's log)."""
        a = ease((t - start) / 0.35)
        if a <= 0:
            return
        f, fw = F_SEMI(42), F_BOLD(30)
        d = ImageDraw.Draw(img)
        tw = d.textlength(text, font=f)
        x, y = xy[0], xy[1] + (1 - ease_out((t - start) / 0.45)) * 24
        panel(img, (x, y, x + tw + 64, y + 118), radius=26, alpha=0.84 * a)
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        ld.rounded_rectangle((x, y, x + 8, y + 118), radius=4, fill=col + (int(255 * a),))
        ld.text((x + 32, y + 16), who, font=fw, fill=col + (int(255 * a),))
        ld.text((x + 32, y + 52), text, font=f, fill=WHITE + (int(255 * a),))
        img.paste(layer, (0, 0), layer)

    def s_ask(t, dur):
        img = ask.frame(t).copy()
        img = zoom(img, lerp(1.0, 1.12, ease(t / dur)), (0.5, 0.45))
        badge(img, t, "Hold C, or say \u201cHey Caddie\u201d", (1150, 160), start=0.4, f=F_BOLD(40), dur=dur)
        bubble(img, t, "What's the play off this tee?", "YOU", (560, 560), 1.0, GOLD)
        bubble(img, t, "Driver, about 222 yards.", "CADDIE", (760, 710), 2.6, GREEN)
        caption(img, t, dur, "Ask it anything", "It answers out loud", x=80, y=900)
        return img

    def s_setup(t, dur):
        img = ui("caddie_setup", t, dur, 1.12, 1.28, (0.44, 0.3), (0.44, 0.33),
                 boxes=[(S12(50, 342, 1540, 436), 0.8, dur), (S12(50, 230, 1540, 310), 3.8, dur, GREEN)])
        caption(img, t, dur, "Settings › Caddie", "Claude, a model on your PC, or the game's own words", x=80, y=860)
        return img

    # ---- 3. second screen ---------------------------------------------------------------------------
    def monitor(img, src, box, a, label):
        x0, y0, x1, y1 = box
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        d.rounded_rectangle((x0 - 14, y0 - 14, x1 + 14, y1 + 14), radius=16, fill=(12, 14, 13, int(255 * a)))
        d.rectangle(((x0 + x1) / 2 - 50, y1 + 14, (x0 + x1) / 2 + 50, y1 + 70), fill=(30, 33, 31, int(255 * a)))
        d.rounded_rectangle(((x0 + x1) / 2 - 140, y1 + 66, (x0 + x1) / 2 + 140, y1 + 84), radius=8, fill=(30, 33, 31, int(255 * a)))
        sh = layer.filter(ImageFilter.GaussianBlur(18))
        img.paste((0, 0, 0), (0, 0), sh.split()[3].point(lambda v: v * 0.6))
        img.paste(layer, (0, 0), layer)
        pic = load(shot(src)).resize((x1 - x0, y1 - y0), Image.LANCZOS)
        if a < 1:
            pic = Image.blend(Image.new("RGB", pic.size, (12, 14, 13)), pic, a)
        img.paste(pic, (x0, y0))
        shadow_text(img, ((x0 + x1) / 2, y1 + 120), label, F_BOLD(42), anchor="mm", alpha=a)

    def s_second(t, dur):
        bg = hero.frame(2.0).filter(ImageFilter.GaussianBlur(14))
        img = vignette_dim(bg, 0.55)
        a1, a2 = ease((t - 0.2) / 0.5), ease((t - 1.6) / 0.5)
        dy1 = (1 - ease_out((t - 0.2) / 0.6)) * 60
        dy2 = (1 - ease_out((t - 1.6) / 0.6)) * 60
        monitor(img, "second_main", (90, int(250 + dy1), 930, int(250 + dy1) + 472), a1, "Your course screen")
        monitor(img, "second_screen_dragged", (990, int(250 + dy2), 1830, int(250 + dy2) + 472), a2, "Your second screen")
        if a2 > 0:
            shadow_text(img, (960, 486), "→", F_BLACK(90), fill=GOLD, anchor="mm", alpha=a2)
        shadow_text(img, (W / 2, 120), "A second screen", F_BLACK(76), anchor="mm", alpha=ease((t - 0.1) / 0.4))
        chips(img, t, [("Shot data", 3.0, 4.6), ("Minimap", 4.6, 6.0), ("Wind and the hole", 6.0, 7.4),
                       ("Drag each where you like", 7.4, dur)], (760, 920))
        return img

    # ---- 4. shape the ground ------------------------------------------------------------------------
    def s_ground(t, dur):
        img = ground.frame(t).copy()
        img = zoom(img, lerp(1.0, 1.08, ease(t / dur)), (0.6, 0.5))
        chips(img, t, [("A mound", 1.5, 3.6), ("Raise the ground", 3.9, 6.9), ("A ramp", 7.5, dur)], (700, 120))
        caption(img, t, dur, "Shape the ground", "The designer's new Ground tab (R)", x=1000, y=860)
        return img

    # ---- 5. share -----------------------------------------------------------------------------------
    def s_share(t, dur):
        cut = dur * 0.5
        a = ui("play_shared", t, cut + 0.4, 1.3, 1.65, (0.62, 0.25), (0.62, 0.25),
               boxes=[(S12(812, 258, 936, 280), 0.6, cut + 1), (S12(812, 282, 1140, 300), 1.6, cut + 1, GREEN)])
        img = blend_cut(a, lambda: ui("play_loadshared", t - cut, dur - cut, 1.6, 1.75, (0.2, 0.22), (0.2, 0.22),
                                      boxes=[(S12(48, 178, 534, 322), 0.4, dur)]), t, cut).copy()
        caption(img, t, dur, "Share a course", "One small file, with all your changes" if t < cut else "Load shared: built on their PC", x=80, y=860)
        return img

    # ---- 6. lies, club boost ----------------------------------------------------------------------------
    LIE = [("Driver", 20), ("3 Wood", 17.5), ("5 Wood", 15), ("4 Iron", 12.5), ("4 Hybrid", 11.3), ("7 Iron", 10), ("Wedge", 10)]

    LIE_HUD = (24, 150, 430, 205)       # (the lie line: ball speed, spin, carry for the club in hand)

    def s_lies(t, dur):
        cut = 6.6
        img = rough_lie.frame(min(t, rough_lie.seconds - 0.1)).copy()
        if t < cut + 1.2:
            highlight(img, t, LIE_HUD, start=1.2, dur=cut)
            z = lerp(1.0, 2.4, ease((t - 0.2) / 1.6)) if t < cut else lerp(2.4, 1.0, ease((t - cut) / 1.0))
            img = zoom(img, z, (0.16, 0.2))
            chips(img, t, [("4 Hybrid: 11% less ball speed", 0.9, 2.0), ("5 Wood: 15%", 2.0, 3.3),
                           ("3 Wood: 17%", 3.3, 4.6), ("Driver: 20%", 4.6, cut - 0.2)], (900, 760))
        if t >= cut + 0.6:
            tt = t - (cut + 0.6)
            img = vignette_dim(img, 0.35 * ease(tt / 0.5))
            a = ease(tt / 0.4)
            x0, y0, w = 1000, 150, 840
            panel(img, (x0, y0, x0 + w, y0 + 600), radius=24, alpha=0.84 * a)
            shadow_text(img, (x0 + 40, y0 + 34), "Ball speed lost from the rough", F_BOLD(42), alpha=a, shadow=2)
            d = ImageDraw.Draw(img)
            for i, (club, pct) in enumerate(LIE):
                u = ease_out((tt - 0.3 - i * 0.22) / 0.5)
                y = y0 + 110 + i * 66
                col = GREEN if club == "4 Hybrid" else (GOLD if pct >= 15 else (200, 210, 200))
                if a > 0.5:
                    d.text((x0 + 40, y + 22), club, font=F_SEMI(34), fill=(230, 240, 230), anchor="lm")
                bw = 480 * pct / 20 * u
                if bw > 2:
                    d.rounded_rectangle((x0 + 230, y + 4, x0 + 230 + bw, y + 40), radius=8, fill=col)
                if u > 0.6:
                    d.text((x0 + 248 + bw, y + 22), "11%" if club == "4 Hybrid" else f"{pct:g}%", font=F_BOLD(32), fill=WHITE, anchor="lm")
            badge(img, t, "The caddie counts it", (x0 + 260, y0 + 660), start=dur - 2.6, f=F_BOLD(40), fill=GREEN, dur=dur + 1)
        return img

    def s_boost(t, dur):
        img = ui("settings_2", t, dur, 1.2, 1.4, (0.42, 0.42), (0.44, 0.44),
                 boxes=[((322, 438, 1448, 532), 0.6, dur)])
        badge(img, t, "+3% to +25% ball speed", (1120, 250), start=1.6, f=F_BOLD(44), dur=dur)
        chip(img, t, "Online: everyone sees who has it on", xy=(640, 860), start=4.2, dur=dur)
        return img

    # ---- 7. replays -----------------------------------------------------------------------------------
    def s_replays(t, dur):
        img = ui("replays_past", t, dur, 1.1, 1.45, (0.5, 0.45), (0.5, 0.38),
                 boxes=[(S12(436, 258, 1162, 300), 0.8, 3.8), (S12(436, 362, 1162, 438), 3.6, dur, GREEN)])
        caption(img, t, dur, "Replays (H)", "Every shot of your past rounds here", x=80, y=860)
        return img

    # ---- 8. storms ---------------------------------------------------------------------------------------
    def s_storm(t, dur):
        cut = 4.6
        if t < cut + 0.5:
            before = load(shot("storm_before"))
            after = storm_tee.frame(min(t, storm_tee.seconds - 0.1))
            # (a wipe from left to right: before | now)
            u = ease((t - 0.9) / 1.6)
            xw = int(W * (1 - u * 0.5))
            img = before.copy()
            img.paste(after.crop((xw, 0, W, H)), (xw, 0))
            if 0 < u:
                ImageDraw.Draw(img).rectangle((xw - 3, 0, xw + 3, H), fill=WHITE)
            shadow_text(img, (80, 470), "0.40", F_BLACK(64), alpha=ease((t - 0.3) / 0.4))
            shadow_text(img, (W - 80, 470), "0.41", F_BLACK(64), fill=GREEN, anchor="ra", alpha=ease((t - 1.6) / 0.4))
            if t >= cut:
                img = Image.blend(img, storm_shot.frame(0), ease((t - cut) / 0.5))
        else:
            img = storm_shot.frame(t - cut).copy()
        caption(img, t, dur, "Storms you can play in", "Lighter haze, green turf, a softer sky", x=80, y=860)
        return img

    # ---- 9. turf -------------------------------------------------------------------------------------------
    def s_rough(t, dur):
        cut = dur * 0.5
        a = zoom(to_rough.frame(min(6.2 + t * 0.8, to_rough.seconds - 0.1)), 1.5, (0.52, 0.55))
        img = blend_cut(a, lambda: zoom(tshot.frame(min(6.0 + (t - cut), tshot.seconds - 0.1)), 1.5, (0.45, 0.55)), t, cut, 0.5).copy()
        if t < cut:
            caption(img, t, cut + 0.6, "Rough like rough", "Thin, still blades in soft patches", x=80, y=860)
        else:
            caption(img, t - cut, dur - cut, "Stripes down every fairway", "One way across each fairway, green and tee", x=80, y=860)
        return img

    # ---- 10. building ----------------------------------------------------------------------------------------
    def s_builder(t, dur):
        cut = dur * 0.48
        a = ui("builder_area", t, cut + 0.4, 1.15, 1.35, (0.38, 0.5), (0.38, 0.52),
               boxes=[(S12(1206, 744, 1408, 774), 2.0, cut + 1, GREEN)])
        img = blend_cut(a, lambda: ui("editor_find_1", t - cut, dur - cut, 1.2, 1.45, (0.32, 0.5), (0.34, 0.55)), t, cut).copy()
        if t < cut:
            caption(img, t, cut + 0.6, "Course builder", "Drag a box: build what's in it", x=1000, y=860)
        else:
            caption(img, t - cut, dur - cut, "Course editor", "Shapes traced from the aerial photo", x=1000, y=860)
        return img

    # ---- 11. and more ---------------------------------------------------------------------------------------
    MORE = [("settings_0", "Tidier settings", (0.36, 0.4), ()),
            ("history_round_shots", "Export your rounds", (0.25, 0.22), [(S12(80, 145, 440, 166), 0.3, 99)]),
            ("settings_5", "ProTee VX (experimental)", (0.3, 0.3), [((20, 890, 760, 930), 0.3, 99)]),
            ("settings_1", "Speakers and microphone", (0.35, 0.4), ())]

    def s_more(t, dur):
        seg = dur / len(MORE)
        k = min(len(MORE) - 1, int(t / seg))

        def one(i):
            n, label, c, boxes = MORE[i]
            return ui(n, t - i * seg, seg + 0.5, 1.25, 1.4, c, c, boxes=boxes)
        img = one(k)
        if k > 0 and t - k * seg < 0.35:
            img = Image.blend(one(k - 1), img, ease((t - k * seg) / 0.35))
        img = img.copy()
        shadow_text(img, (W - 80, 1000), "And more", F_BLACK(64), anchor="rm", alpha=ease((t - 0.1) / 0.3))
        chip(img, t - k * seg, MORE[k][1], xy=(80, 880), start=0.1, dur=seg + 0.2, fill=(16, 40, 22))
        return img

    # ---- 12. update, call to action ----------------------------------------------------------------------------
    def s_update(t, dur):
        img = hero.frame(max(0.0, hero.seconds - 0.1 - t)).copy()
        img = vignette_dim(img, 0.3 * ease(t / 0.6))
        shadow_text(img, (W / 2, 470), "Already playing?", F_BLACK(84), anchor="mm", alpha=ease((t - 0.2) / 0.4))
        badge(img, t, "The game offers the update when you start it", (W / 2 - 520, 610), start=0.9, f=F_BOLD(42), fill=GREEN)
        return img

    def s_cta(t, dur):
        img = hero.frame(min(t * 0.9 + 1.0, hero.seconds - 0.1)).copy()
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
        ("02_title", 7.6, s_title),
        ("03_caddie", 0, s_caddie),
        ("04_ask", 0, s_ask),
        ("05_setup", 0, s_setup),
        ("06_second", 0, s_second),
        ("07_ground", 0, s_ground),
        ("08_share", 0, s_share),
        ("09_lies", 0, s_lies),
        ("10_boost", 0, s_boost),
        ("11_replays", 0, s_replays),
        ("12_storm", 0, s_storm),
        ("13_rough", 0, s_rough),
        ("14_builder", 0, s_builder),
        ("15_more", 0, s_more),
        ("16_update", 5.5, s_update),
        ("17_cta", 9.5, s_cta),
    ]
