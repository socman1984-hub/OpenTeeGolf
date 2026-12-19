"""The 0.44 "what's new" video's scenes, in order: (voice-over key, minimum seconds, render(t, dur) -> image[, sounds]).

sounds: [(seconds into the scene, wav path, volume, caption or None)] - the commentators' lines and the crowd,
mixed in by mix.py. Menu stills are 1920x1080. Never Pebble Beach (Majestic Springs and Banff here).
"""
import json
import os

from PIL import Image, ImageDraw, ImageFilter

SITE = "socman1984-hub.github.io/OpenTeeGolf"
GITHUB = "github.com/socman1984-hub/OpenTeeGolf"
DISCORD = "discord.gg/YNsyWkCayd"
HERE = os.path.dirname(os.path.abspath(__file__))
CROWD = os.path.join(HERE, "..", "..", "public", "sounds", "crowd")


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
    CYAN = (110, 210, 235)

    hero = Seq("c_hero")
    tee, drive = Seq("w_tee"), Seq("w_drive")
    approach = Seq("w_approach")
    water = Seq(os.environ.get("WATER", "w_water0"))
    chipshot = Seq(os.environ.get("CHIP", "w_approach"))
    putt_aim, putt = Seq("w_putt_aim0"), Seq("w_putt0")
    teesign, teearea, green, forests = Seq("c_teesign"), Seq("c_teearea"), Seq("c_green"), Seq("c_forests")
    try:
        banffwide = Seq("c_banff_b")
    except SystemExit:
        banffwide = forests   # (until it's filmed)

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

    def blend_cut(a_img, b_fn, t, cut, fade=0.4):
        if t < cut:
            return a_img
        b = b_fn()
        return b if t >= cut + fade else Image.blend(a_img, b, ease((t - cut) / fade))

    menus = {}

    def menu(name):
        """A settings page with the course aerial behind it (right of the panels) blurred and darkened away."""
        if name not in menus:
            im = load(shot(name)).copy()
            right = im.crop((1150, 0, W, H)).filter(ImageFilter.GaussianBlur(40))
            right = Image.blend(right, Image.new("RGB", right.size, (8, 16, 11)), 0.7)
            im.paste(right, (1150, 0))
            menus[name] = im
        return menus[name]

    def ui(name, t, dur, z0, z1, c0, c1, boxes=()):
        """A menu still: highlights (box, start, end, colour) drawn on it, then a slow zoom c0 -> c1."""
        img = menu(name).copy()
        for b, t0, t1, *col in boxes:
            highlight(img, t, b, start=t0, dur=t1, color=col[0] if col else GOLD)
        u = ease(t / dur)
        return zoom(img, lerp(z0, z1, u), (lerp(c0[0], c1[0], u), lerp(c0[1], c1[1], u)))

    def seqs(t, parts):
        """[(Seq, seconds, speed, start)]: played one after another with a short crossfade."""
        t0 = 0.0
        for i, (sq, secs, speed, st) in enumerate(parts):
            if t < t0 + secs or i == len(parts) - 1:
                im = sq.frame(st + (t - t0) * speed)
                if i > 0 and t - t0 < 0.35:
                    p, ps, pspeed, pst = parts[i - 1]
                    im = Image.blend(p.frame(pst + ps * pspeed), im, ease((t - t0) / 0.35))
                return im.copy()
            t0 += secs
        return parts[-1][0].frame(0).copy()

    # ---- the commentators' lines, as commentary.mjs made them ----------------------------------------
    def comm(name):
        return json.load(open(os.path.join(HERE, "comm", name + ".json")))

    NAMES = ["GEORGE", "PUCK"]

    def subtitle(img, t, lines):
        """[(t0, t1, who, text)]: the commentator speaking, as a broadcast caption at the bottom."""
        for t0, t1, who, text in lines:
            if not (t0 - 0.1 <= t < t1 + 0.3):
                continue
            a = ease((t - t0 + 0.1) / 0.25) * (1 - ease((t - t1) / 0.3))
            f, fw = F_SEMI(44), F_BOLD(28)
            d = ImageDraw.Draw(img)
            tw = d.textlength(text, font=f)
            x, y = (W - tw) / 2 - 40, 800
            col = GOLD if who == 0 else CYAN
            panel(img, (x, y, x + tw + 80, y + 116), radius=22, alpha=0.86 * a)
            layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
            ld = ImageDraw.Draw(layer)
            ld.text((x + 40, y + 14), "🎙 " if False else NAMES[who], font=fw, fill=col + (int(255 * a),))
            ld.text((x + 40, y + 50), text, font=f, fill=WHITE + (int(255 * a),))
            img.paste(layer, (0, 0), layer)

    def place(events, starts):
        """The lines of each event placed from its moments: {(event name, 'now'|'flight'|'rest'): seconds}.
        Returns (subtitles, sounds)."""
        subs, sounds = [], []
        for ev in events:
            c = comm(ev)
            clock = {}
            for ln in c["lines"]:
                at = starts[(ev, ln["at"])]
                t0 = max(at, clock.get(ln["at"], at) + (ln["gap"] if ln["at"] in clock else 0))
                clock[ln["at"]] = t0 + ln["seconds"]
                subs.append((t0, t0 + ln["seconds"], ln["who"], ln["text"]))
                sounds.append((t0, os.path.join(HERE, "comm", ln["file"]), 1.0, None))
            for cr in c.get("crowd") or []:
                sounds.append((starts[(ev, cr["at"])] + cr["delay"], cr["file"], cr["volume"] * 1.6, None))
        return subs, sounds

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
        s = ease_out((t - 0.8) / 0.35)
        if s > 0:
            shadow_text(img, (W / 2, y + 150), "0.44", F_BLACK(int(110 + 40 * (1 - s))), fill=GOLD, anchor="mm", alpha=s)
        shadow_text(img, (W / 2, y + 255), "What's new", F_SEMI(56), anchor="mm", alpha=ease((t - 1.3) / 0.5))
        for k, (txt, col) in enumerate([("Commentators", GOLD), ("A crowd", GREEN), ("Smarter putting", GOLD), ("New scenery", GREEN)]):
            badge(img, t, txt, (W / 2 - 800 + k * 420, y + 400), start=2.2 + k * 0.6, f=F_BLACK(42), fill=col)
        return img

    # ---- 2. commentators ------------------------------------------------------------------------------
    def s_comm(t, dur):
        img = ui("settings_8", t, dur, 1.45, 1.6, (0.3, 0.45), (0.3, 0.45),
                 boxes=[((40, 236, 1140, 336), 0.8, dur)])
        caption(img, t, dur, "Commentators", "Settings › Commentary, or the round's menu", x=80, y=860)
        return img

    # the tee (played slower: the hole's introduction) then the drive, the lines as the game times them
    TEE_S = 9.4
    STRIKE = TEE_S + 0.8            # (w_drive: struck at 0.8 s)
    STOP = TEE_S + 11.4             # (the ball at rest in the fairway)
    LIVE_SUBS, LIVE_SOUNDS = place(["intro", "drive"], {("intro", "now"): 0.4, ("drive", "flight"): STRIKE + 1.0,
                                                       ("drive", "rest"): STOP})
    LIVE_DUR = max(e for _, e, _, _ in LIVE_SUBS) + 1.4

    DRIVE_HOLD = 12.3               # (w_drive's last sharp frame: the ball at rest, the shot bar full)

    def s_live(t, dur):
        if t < TEE_S:
            img = tee.frame(t * tee.seconds / TEE_S * 0.98).copy()
        else:
            ct = t - TEE_S
            if ct < DRIVE_HOLD:
                img = drive.frame(ct).copy()
            else:                   # (the clip ends in a blurred camera move: hold the ball at rest, pushing slowly in)
                k = 1 + 0.12 * ease(min(1, (ct - DRIVE_HOLD) / (dur - TEE_S - DRIVE_HOLD)))
                img = drive.frame(DRIVE_HOLD).copy()
                cw, chh = W / k, H / k
                cx, cy = (W - cw) * 0.42, (H - chh) * 0.55
                img = img.transform((W, H), Image.EXTENT, (cx, cy, cx + cw, cy + chh), Image.BICUBIC)
        chip(img, t, "Live, as it's played", xy=(1340, 120), start=0.3, dur=4.0, fill=(120, 20, 20))
        subtitle(img, t, LIVE_SUBS)
        return img

    def s_moods(t, dur):
        img = ui("settings_8", t, dur, 1.6, 1.6, (0.3, 0.5), (0.3, 0.5),
                 boxes=[((50, 368, 300, 400), 0.4, 2.6), ((50, 400, 320, 432), 2.6, 5.4, CYAN), ((50, 456, 720, 532), 5.4, 8.4),
                        ((56, 660, 950, 692), 8.8, 12.8, CYAN)])
        chips(img, t, [("One voice or two", 0.4, 2.6), ("Serious · Funny · Mean", 2.6, 5.0),
                       ("They remember your round", 5.6, 8.4), ("Fresh lines from your caddie's model", 8.8, 12.8)], (900, 880))
        badge(img, t, "A first version: it'll keep getting better", (W / 2 - 520, 150), start=13.0, f=F_BOLD(44), fill=GOLD, dur=dur + 1)
        return img

    # ---- 3. the crowd: a 20-yard chip that drops for an eagle (w_chip0: in at 4.8 s), the roar after the voice-over
    chipin = Seq("w_chip0")
    HOLED_AT, HOLED_CLIP = 8.6, 4.8
    CHIP_SUBS, CHIP_SOUNDS = place(["chipin"], {("chipin", "now"): HOLED_AT})
    CHIP_SOUNDS = [x for x in CHIP_SOUNDS if "crowd" in x[1]]      # (the crowd only: no commentators heard in this video)
    CHIP_DUR = HOLED_AT + 4.0

    def s_crowd(t, dur):
        ct = t - (HOLED_AT - HOLED_CLIP)
        img = chipin.frame(min(max(0.7, ct), chipin.seconds - 0.05)).copy()   # (from 0.7 s: the drop's test message gone)
        if ct < 0:
            img = zoom(img, lerp(1.0, 1.06, ease(t / (HOLED_AT - HOLED_CLIP))), (0.5, 0.6))
        caption(img, t, HOLED_AT - 0.6, "Crowd noise", "Applause, groans, and a roar for the big ones", x=80, y=860)
        return img

    # ---- 4. caddie ---------------------------------------------------------------------------------------
    CADDIE_ROWS = (28, 180, 425, 250)

    def s_caddie(t, dur):
        img = tee.frame(min(1.0 + t * 0.3, tee.seconds - 0.05)).copy()
        highlight(img, t, CADDIE_ROWS, start=0.8, dur=dur)
        img = zoom(img, lerp(1.0, 2.0, ease((t - 0.3) / 1.8)), (0.12, 0.2))
        chips(img, t, [("19 voices to pick from", 0.6, 3.4), ("Where to aim, every shot", 3.4, dur)], (1000, 860))
        return img

    # ---- 5. putting ----------------------------------------------------------------------------------------
    def s_putt(t, dur):
        cut = 4.4
        if t < cut:
            img = putt_aim.frame(min(t, putt_aim.seconds - 0.05)).copy()
            highlight(img, t, (28, 100, 280, 125), start=1.0, dur=cut, color=CYAN)
            img = zoom(img, lerp(1.0, 1.35, ease(t / cut)), (0.5, 0.55))
            chip(img, t, "The aim on every putt", xy=(1180, 760), start=0.6, dur=cut)
        else:
            img = putt.frame(min(1.5 + (t - cut), putt.seconds - 0.05)).copy()
            if t < cut + 0.4:
                img = Image.blend(zoom(putt_aim.frame(putt_aim.seconds - 0.05), 1.35, (0.5, 0.55)), img, ease((t - cut) / 0.4))
            chips(img, t, [("Auto-aim reads the break", cut, cut + 2.4), ("Gimmes: inside the circle is given", cut + 2.4, dur)], (1080, 760))
        return img

    # ---- 6. launch monitors -----------------------------------------------------------------------------------
    def s_lm(t, dur):
        img = ui("settings_5", t, dur, 1.5, 1.7, (0.3, 0.3), (0.32, 0.28),
                 boxes=[((770, 280, 1120, 312), 0.6, dur)])
        chips(img, t, [("Garmin R50 (experimental)", 0.8, 3.6), ("rēlā set to OpenGolfSim", 3.6, 6.2),
                       ("Square Home: every club", 6.2, dur)], (560, 880))
        return img

    # ---- 7. scenery -----------------------------------------------------------------------------------------------
    def s_scenery(t, dur):
        seg = dur / 3
        img = seqs(t, [(teesign, seg, 1.0, 0.0), (teearea, seg, 1.0, 4.0), (green, seg, 1.0, 0.5)])
        chips(img, t, [("Tee signs with the hole and par", 0.4, seg), ("Benches and ball washers", seg + 0.2, 2 * seg),
                       ("Flags, trees and grass in the same gusts", 2 * seg + 0.2, dur)], (80, 900))
        if t < 1.8:
            shadow_text(img, (W - 80, 110), "Scenery fitted to each course", F_BOLD(52), anchor="ra", alpha=ease((t - 0.2) / 0.4) * (1 - ease((t - 1.4) / 0.4)))
        return img

    def s_land(t, dur):
        seg = dur / 3
        img = seqs(t, [(forests, seg, 1.0, 0.0), (banffwide, seg, 1.0, 0.0), (teearea, seg, 1.0, 0.0)])
        chips(img, t, [("Real forests on the hills", 0.4, seg), ("Banff, among the mountains", seg + 0.2, 2 * seg),
                       ("Roads, car parks and paths fit the ground", 2 * seg + 0.2, dur)], (80, 900))
        return img

    # ---- 8. builder ---------------------------------------------------------------------------------------------------
    def s_builder(t, dur):
        img = load(os.path.join(HERE, "stills_builder_terrain.png")).copy()
        highlight(img, t, (527, 790, 1393, 968), start=0.6, dur=dur)
        img = zoom(img, lerp(1.25, 1.6, ease(t / dur)), (0.5, 0.78))
        chips(img, t, [("Your own GeoTIFF terrain", 0.5, 3.2), ("The map's own hole numbers", 3.2, 5.4),
                       ("Nine A · Nine B · or all 18", 5.4, dur)], (80, 110))
        return img

    # ---- 9. and more ----------------------------------------------------------------------------------------------------
    # (Pebble Beach only here, for the coast, while "cliffs and breaking waves on coastal courses" is said)
    coast = Seq(os.environ.get("COAST", "c_coast_b"))
    COAST_S = 3.4

    def s_more(t, dur):
        if t < COAST_S + 0.4:
            img = coast.frame(min(t, coast.seconds - 0.05)).copy()
            chip(img, t, "Coastal courses: cliffs and breaking waves", xy=(80, 900), start=0.3, dur=COAST_S)
            shadow_text(img, (W - 80, 110), "Pebble Beach  ·  the 8th", F_SEMI(40), anchor="ra", alpha=ease((t - 0.4) / 0.5) * (1 - ease((t - COAST_S + 0.4) / 0.4)))
            if t < COAST_S:
                return img
            a = img
        tt = t - COAST_S
        img = vignette_dim(forests.frame(min(tt + 2.0, forests.seconds - 0.05)).copy(), 0.35)
        shadow_text(img, (W / 2, 260), "And more", F_BLACK(84), anchor="mm", alpha=ease((tt - 0.1) / 0.3))
        items = ["Tall grass without the glare", "Tee boxes where the map forgot them", "Sensible roofs on big buildings"]
        for i, it in enumerate(items):
            badge(img, tt, it, (W / 2 - 380, 430 + i * 120), start=0.2 + i * 0.6, f=F_BOLD(44), fill=GREEN if i % 2 else GOLD)
        if tt < 0.4:
            img = Image.blend(a, img, ease(tt / 0.4))
        return img

    # ---- 10. update, call to action ---------------------------------------------------------------------------------------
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
        ("03_comm", 0, s_comm),
        ("05_moods", 0, s_moods),
        ("06_crowd", CHIP_DUR, s_crowd, CHIP_SOUNDS),
        ("07_caddie", 0, s_caddie),
        ("08_putt", 0, s_putt),
        ("09_lm", 0, s_lm),
        ("10_scenery", 0, s_scenery),
        ("11_land", 0, s_land),
        ("12_builder", 0, s_builder),
        ("13_more", 0, s_more),
        ("14_update", 5.5, s_update),
        ("15_cta", 9.5, s_cta),
    ]
