"""The video's scenes, in order: (voice-over key, minimum seconds, render(t, dur) -> image)."""
import glob
import math
import os
import re

from PIL import Image, ImageDraw, ImageFilter

SITE = "socman1984-hub.github.io/OpenTeeGolf"
GITHUB = "github.com/socman1984-hub/OpenTeeGolf"
DISCORD = "discord.gg/YNsyWkCayd"
REPLAY_AT = 4.0   # (seconds into the replay recording where the scene starts)
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "unreal", "OpenTeeGolf", "Plugins", "OTGBallPhysics",
                   "Source", "OTGBallPhysics", "Private", "Physics", "OTGBallPhysics.cpp")


def build(g):
    W, H = g["W"], g["H"]
    SHOTS = g["SHOTS"]
    Seq, still, caption, badge, highlight, shadow_text, panel = (g[k] for k in (
        "Seq", "still", "caption", "badge", "highlight", "shadow_text", "panel"))
    ease, ease_out, lerp = g["ease"], g["ease_out"], g["lerp"]
    F_BLACK, F_BOLD, F_SEMI, F_REG = g["F_BLACK"], g["F_BOLD"], g["F_SEMI"], g["F_REG"]
    GREEN, GOLD, WHITE, DARK = g["GREEN"], g["GOLD"], g["WHITE"], g["DARK"]
    timer_chip, vignette_dim, font = g["timer_chip"], g["vignette_dim"], g["font"]
    vid = lambda *p: os.path.join(SHOTS, "vid", *p)

    fly_open = Seq("fly_open")
    fly_ready = Seq("fly_ready")
    fly_end = Seq("fly_end")
    tee_shot = Seq("tee_shot")
    designer = Seq("designer")
    wx = {k: Seq(f"wx_{k}") for k in ("calm", "windy", "fog", "rain", "storm")}
    wx_panel = Seq("wx_panel")
    tod = Seq("tod")
    builds = sorted(glob.glob(vid("bld_*.png")))
    replay = Seq("replay")
    replays_list = Seq("replays_list")

    def chip(img, t, text, xy=(80, 80), start=0.2, dur=None):
        a = ease((t - start) / 0.3)
        if dur is not None:
            a *= 1 - ease((t - (dur - 0.35)) / 0.3)
        if a <= 0:
            return
        f = F_BOLD(40)
        d = ImageDraw.Draw(img)
        tw = d.textlength(text, font=f)
        panel(img, (xy[0], xy[1], xy[0] + tw + 56, xy[1] + 72), radius=36, alpha=0.7 * a)
        layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
        ImageDraw.Draw(layer).text((xy[0] + 28, xy[1] + 36), text, font=f, fill=WHITE + (int(255 * a),), anchor="lm")
        img.paste(layer, (0, 0), layer)

    # 1. cold open: the island green from the air
    def s_open(t, dur):
        return fly_open.frame(t)

    # 2. the title over the same flight
    def s_title(t, dur):
        img = fly_open.frame(t + 5.4).copy()
        img = vignette_dim(img, 0.32 * ease(t / 0.8))
        a = ease((t - 0.3) / 0.6)
        y = 430 - 20 * (1 - ease_out((t - 0.3) / 0.8))
        shadow_text(img, (W / 2 - 4, y), "OpenTee", F_BLACK(150), anchor="rm", alpha=a)
        shadow_text(img, (W / 2 - 4, y), "Golf", F_BLACK(150), fill=GREEN, anchor="lm", alpha=a)
        shadow_text(img, (W / 2, y + 120), "The golf simulator for real courses", F_SEMI(46), anchor="mm", alpha=ease((t - 0.9) / 0.5))
        badge(img, t, "FREE", (W / 2 - 330, y + 230), start=2.3, f=F_BLACK(46))
        badge(img, t, "OPEN SOURCE", (W / 2 - 120, y + 230), start=2.8, f=F_BLACK(46), fill=GREEN)
        return img

    # 3. the world map
    def s_map(t, dur):
        img = still(vid("builder_world.png"), t, dur, 1.0, 1.35, (0.36, 0.5), (0.25, 0.47))
        caption(img, t, dur, "Course builder", "Every course mapped in OpenStreetMap")
        badge(img, t, "≈ 40,000 courses", (1380, 180), start=3.6, dur=dur)
        return img

    # 4. search and see what's mapped
    def s_search(t, dur):
        img = still(vid("builder_picked.png"), t, dur, 1.0, 1.45, (0.5, 0.5), (0.80, 0.42))
        # (the highlight follows the zoom: drawn on the unzoomed still, zoomed with it)
        if t < 1.2:
            pass
        caption(img, t, dur, "Search, pick, check", "Holes, greens, fairways, bunkers, water")
        return img

    def s_search_hl(t, dur):
        base = g["load"](vid("builder_picked.png")).copy()
        highlight(base, t, (1442, 230, 1870, 262), start=0.5, dur=3.0)          # (the search box)
        highlight(base, t, (1442, 420, 1872, 500), start=3.2, dur=dur + 1)       # (what's mapped)
        u = ease(t / dur)
        z = lerp(1.2, 1.45, u)   # (from 1.2: past the old screenshot's menu bar)
        cx, cy = lerp(0.55, 0.80, u) * W, lerp(0.55, 0.42, u) * H
        w, h = W / z, H / z
        x0 = min(max(cx - w / 2, 0), W - w)
        y0 = min(max(cy - h / 2, 0), H - h)
        img = base.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)
        caption(img, t, dur, "Search, pick, check", "Holes, greens, fairways, bunkers, water")
        return img

    # 5. build: a time-lapse of the real build, with its real clock
    def s_build(t, dur):
        per = (dur - 1.2) / len(builds)
        i = min(len(builds) - 1, int(max(0, t - 0.6) / per))
        img = still(builds[i], t, dur, 1.12, 1.22, (0.72, 0.62), (0.74, 0.66)).copy()
        secs = int(re.search(r"bld_(\d+)", builds[i]).group(1))
        timer_chip(img, t, f"{secs // 60}:{secs % 60:02d}", xy=(1640, 110))
        caption(img, t, dur, "Press Build", "Real terrain and aerial photos, ready in minutes")
        return img

    # 6. ready: done, then the new course from the air
    def s_ready(t, dur):
        if t < 1.8:
            img = still(vid("builder_done.png"), t, 1.8, 1.25, 1.3, (0.75, 0.72), (0.75, 0.72)).copy()
            badge(img, t, "Ready to play", (1380, 140), start=0.2, dur=1.8)
            return img
        img = fly_ready.frame(t - 1.8).copy()
        if t < 2.3:
            prev = still(vid("builder_done.png"), 1.8, 1.8, 1.25, 1.3, (0.75, 0.72), (0.75, 0.72))
            img = Image.blend(prev, img, ease((t - 1.8) / 0.5))
        caption(img, t - 1.8, dur - 1.8, "TPC Sawgrass", "Built in the game, minutes ago")
        return img

    # 7. the course editor
    def s_editor(t, dur):
        half = dur * 0.5
        a = still(vid("editor_hole.png"), t, half + 0.5, 1.0, 1.15, (0.5, 0.5), (0.62, 0.45))
        if t < half:
            img = a.copy()
        else:
            b = still(vid("editor_shapes.png"), t - half, dur - half, 1.1, 1.6, (0.45, 0.5), (0.39, 0.49))
            img = Image.blend(a, b, ease((t - half) / 0.5)).copy()
        caption(img, t, dur, "Course editor", "Tees, pins, greens, bunkers, water")
        return img

    # 8. the designer in a round
    def s_designer(t, dur):
        img = designer.frame(t).copy()
        caption(img, t, dur, "Change it mid-round", "Press R: trees, grass, rocks, bushes")
        return img

    # 9. setting up a round
    def s_setup(t, dur):
        base = g["load"](vid("menu_play.png")).copy()
        highlight(base, t, (680, 667, 1268, 832), start=1.6, dur=dur - 1.2)  # (conditions)
        highlight(base, t, (1598, 965, 1856, 1020), start=dur - 1.8, dur=dur + 2, color=GREEN)  # (start)
        u = ease(t / dur)
        z = lerp(1.0, 1.08, u)
        w, h = W / z, H / z
        x0, y0 = (W - w) * 0.6, (H - h) * 0.7
        return base.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)

    # 10. playing
    def s_play(t, dur):
        img = tee_shot.frame(t).copy()
        caption(img, t, dur, "Your launch monitor", "FlightScope Mevo+, Rapsodo MLM2PRO and more", y=760)
        return img

    # 11. weather presets
    order = [("calm", "Calm and sunny"), ("windy", "Windy"), ("fog", "Fog"), ("rain", "Rain"), ("storm", "Storm")]

    def s_weather(t, dur):
        seg = (dur - 0.3) / len(order)
        i = min(len(order) - 1, int(t / seg))
        k, label = order[i]
        img = wx[k].frame(t - i * seg + 0.3).copy()
        if i > 0 and t - i * seg < 0.25:
            pk = order[i - 1][0]
            img = Image.blend(wx[pk].frame(t - (i - 1) * seg + 0.3), img, ease((t - i * seg) / 0.25)).copy()
        chip(img, t - i * seg, label, xy=(80, 300), start=0.1, dur=seg + 0.2)
        return img

    # 12. the weather panel
    def s_panel(t, dur):
        img = wx_panel.frame(t).copy()
        caption(img, t, dur, "Press L: the weather panel", "Wind, clouds, rain, fog and more", x=1060, y=880)
        return img

    # 13. time of day
    def s_time(t, dur):
        img = tod.frame(t * tod.seconds / dur).copy()
        highlight(img, t, (776, 632, 1124, 660), start=0.8, dur=dur)   # (the Time of day slider)
        caption(img, t, dur, "Time of day", "The sun where it really is, at that hour", x=1060, y=880)
        return img

    # 10b. replays
    def s_replay(t, dur):
        tail = 2.4   # (the replays list for the last seconds)
        if t < dur - tail:
            img = replay.frame(REPLAY_AT + t).copy()
        else:
            img = replays_list.frame(t - (dur - tail) + 0.4).copy()
            if t < dur - tail + 0.3:
                img = Image.blend(replay.frame(REPLAY_AT + t), img, ease((t - (dur - tail)) / 0.3)).copy()
        chip(img, t, "Instant replay  ·  V", xy=(80, 300), start=0.2, dur=dur - tail + 0.1)
        chip(img, t - (dur - tail), "Saved shots  ·  H", xy=(80, 300), start=0.2)
        caption(img, t, dur, "Replays", "Any shot again, in slow motion, saved to watch later", y=520)
        return img

    # 13b. round history: four views of the History page
    hist = [("history_round_stats.png", 1.45, 1.6, (0.66, 0.78), (0.66, 0.80)),   # (shot by shot, launch monitor numbers)
            ("history_round_stats.png", 1.4, 1.5, (0.66, 0.36), (0.66, 0.40)),    # (scores, strokes gained)
            ("history_trends3.png", 1.3, 1.42, (0.64, 0.52), (0.64, 0.55)),       # (club averages)
            ("history_trends.png", 1.25, 1.35, (0.64, 0.62), (0.64, 0.64))]       # (trends)

    def hist_view(k, t, seg):
        f, z0, z1, c0, c1 = hist[k]
        return still(vid(f), t, seg + 0.4, z0, z1, c0, c1)

    def s_history(t, dur):
        seg = dur / len(hist)
        k = min(len(hist) - 1, int(t / seg))
        img = hist_view(k, t - k * seg, seg)
        if k > 0 and t - k * seg < 0.4:
            img = Image.blend(hist_view(k - 1, t - (k - 1) * seg, seg), img, ease((t - k * seg) / 0.4))
        img = img.copy()
        caption(img, t, dur, "Round history", "Every shot, scores, strokes gained, club averages, trends")
        return img

    # 13c. it's all on your own PC
    def s_local(t, dur):
        base = g["load"](vid("history_round_stats.png")).copy()
        highlight(base, t, (34, 136, 920, 166), start=0.5, dur=3.4)                 # (rounds kept, KB on disk)
        highlight(base, t, (1736, 118, 1882, 150), start=1.6, dur=3.4, color=GREEN)  # (Open the folder)
        u = ease(t / 3.4)
        z = lerp(1.0, 1.03, u)   # (barely: the rounds line on the left and the folder button on the right both stay in)
        w, h = W / z, H / z
        x0, y0 = (W - w) * 0.5, 0
        img = base.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)
        k = ease((t - 3.2) / 0.7)
        if k > 0:
            img = vignette_dim(img.filter(ImageFilter.GaussianBlur(6 * k)), 0.62 * k)
        items = ["Saved on your own PC", "No account, no sign-up", "Yours to keep, forever"]
        fb, fc = F_BOLD(62), font("seguisym.ttf", 62)
        for i, it in enumerate(items):
            a2 = ease((t - (3.6 + i * 1.6)) / 0.4)
            y = 380 + i * 130
            shadow_text(img, (640, y), "✔", fc, fill=GREEN, anchor="rm", alpha=a2)
            shadow_text(img, (670, y), it, fb, anchor="lm", alpha=a2)
        return img

    # 14. free
    def s_free(t, dur):
        img = fly_end.frame(t).filter(ImageFilter.GaussianBlur(4 * ease(t / 0.8)))
        img = vignette_dim(img, 0.45 * ease(t / 0.8))
        a = ease((t - 0.3) / 0.5)
        s = 1 + 0.06 * (1 - ease_out((t - 0.3) / 0.7))
        shadow_text(img, (W / 2, 400), "FREE", F_BLACK(int(230 * s)), fill=GOLD, anchor="mm", alpha=a, shadow=10)
        items = ["No subscription", "No course fees", "No catch"]
        fb, fc = F_BOLD(52), font("seguisym.ttf", 52)
        d0 = ImageDraw.Draw(img)
        widths = [d0.textlength(it, font=fb) + 60 for it in items]
        x = W / 2 - (sum(widths) + 110 * (len(items) - 1)) / 2
        for k, it in enumerate(items):
            a2 = ease((t - (2.0 + k * 1.1)) / 0.4)
            shadow_text(img, (x + 44, 640), "✔", fc, fill=GREEN, anchor="rm", alpha=a2)
            shadow_text(img, (x + 60, 640), it, fb, anchor="lm", alpha=a2)
            x += widths[k] + 110
        return img

    # 15. open source: the real code scrolling behind
    code = open(SRC, encoding="utf8", errors="replace").read().splitlines()

    def s_open_src(t, dur):
        img = fly_end.frame(t + 7.5).filter(ImageFilter.GaussianBlur(6))
        img = vignette_dim(img, 0.72)
        d = ImageDraw.Draw(img)
        f = font("consola.ttf", 26)
        off = t * 46
        first = int(off // 34)
        for k in range(36):
            ln = code[(first + k) % len(code)].replace("\t", "    ")
            y = 20 + k * 34 - (off % 34)
            d.text((120, y), ln[:110], font=f, fill=(70, 120, 80))
        img = vignette_dim(img, 0.35)
        shadow_text(img, (W / 2, 300), "Open source", F_BLACK(130), anchor="mm", alpha=ease((t - 0.2) / 0.5))
        shadow_text(img, (W / 2, 420), "GPL-3.0  ·  " + GITHUB, F_SEMI(44), fill=(200, 235, 200), anchor="mm", alpha=ease((t - 0.8) / 0.5))
        for k, it in enumerate(["Share ideas", "Fix bugs", "Add features"]):
            badge(img, t, it, (W / 2 - 560 + k * 400, 640), start=3.2 + k * 0.6, f=F_BOLD(44), fill=GREEN if k != 1 else GOLD)
        shadow_text(img, (W / 2, 840), "Built by golfers, for golfers", F_SEMI(52), anchor="mm", alpha=ease((t - 6.6) / 0.6))
        return img

    # 16. call to action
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
        ("02_title", 6.6, s_title),
        ("03_map", 0, s_map),
        ("04_search", 0, s_search_hl),
        ("05_build", 0, s_build),
        ("06_ready", 0, s_ready),
        ("07_editor", 0, s_editor),
        ("08_designer", 0, s_designer),
        ("09_setup", 0, s_setup),
        ("10_play", 0, s_play),
        ("10b_replay", 0, s_replay),
        ("11_weather", 0, s_weather),
        ("12_panel", 0, s_panel),
        ("13_time", 0, s_time),
        ("13b_history", 0, s_history),
        ("13c_local", 0, s_local),
        ("14_free", 0, s_free),
        ("15_open", 0, s_open_src),
        ("16_cta", 10.0, s_cta),
    ]
