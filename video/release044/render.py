"""Put the OpenTeeGolf 0.44 "what's new" video together: footage, stills, captions, voice-over and music.

    python render.py [--preview]     -> video_only.mp4 (or a quick half-size preview)

Each scene is a function of its own time t (seconds) returning a 1920x1080 RGB PIL image; scenes
crossfade into each other. The voice-over line for a scene starts LEAD seconds into it, and the
scene lasts as long as its line plus TAIL (or its own minimum).
"""
import glob
import json
import math
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
SHOTS = os.path.join(os.path.dirname(os.path.dirname(HERE)), "unreal", "OpenTeeGolf", "Saved", "Screenshots")
W, H, FPS = 1920, 1080, 30
LEAD, TAIL, XFADE = 0.45, 0.75, 0.5
PREVIEW = "--preview" in sys.argv

FONT_DIR = r"C:\Windows\Fonts"


def font(name, size):
    return ImageFont.truetype(os.path.join(FONT_DIR, name), size)


F_BLACK = lambda s: font("seguibl.ttf", s)
F_BOLD = lambda s: font("segoeuib.ttf", s)
F_SEMI = lambda s: font("seguisb.ttf", s)
F_REG = lambda s: font("segoeui.ttf", s)

GREEN = (122, 196, 120)
GOLD = (240, 200, 90)
WHITE = (255, 255, 255)
DARK = (14, 26, 18)


def ease(u):
    u = max(0.0, min(1.0, u))
    return u * u * (3 - 2 * u)


def ease_out(u):
    u = max(0.0, min(1.0, u))
    return 1 - (1 - u) ** 3


def lerp(a, b, u):
    return a + (b - a) * u


# ---- sources ------------------------------------------------------------------------------------

_cache = {}


def load(path):
    if path not in _cache:
        im = Image.open(path).convert("RGB")
        if im.size != (W, H):
            im = im.resize((W, H), Image.LANCZOS)
        _cache[path] = im
        if len(_cache) > 40:
            _cache.pop(next(iter(_cache)))
    return _cache[path]


def still(path, t, dur, z0=1.0, z1=1.08, c0=(0.5, 0.5), c1=(0.5, 0.5)):
    """A still with a slow zoom/pan (Ken Burns): zoom z and centre c (fractions) eased over dur."""
    im = load(path)
    u = ease(t / dur) if dur > 0 else 0
    z = lerp(z0, z1, u)
    cx, cy = lerp(c0[0], c1[0], u) * W, lerp(c0[1], c1[1], u) * H
    w, h = W / z, H / z
    x0 = min(max(cx - w / 2, 0), W - w)
    y0 = min(max(cy - h / 2, 0), H - h)
    return im.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)


class Seq:
    """An image sequence recorded at 30 fps (vid/<name>/f00000.png...)."""

    def __init__(self, name, start=0.0, speed=1.0):
        self.files = sorted(glob.glob(os.path.join(SHOTS, "vid", name, "*.png")))
        if not self.files:
            raise SystemExit(f"no frames for {name}")
        self.start, self.speed = start, speed

    def __len__(self):
        return len(self.files)

    @property
    def seconds(self):
        return len(self.files) / FPS

    def frame(self, t):
        i = int((self.start + t * self.speed) * FPS)
        return load(self.files[max(0, min(len(self.files) - 1, i))])

    def zoomed(self, t, dur, z0=1.0, z1=1.0, c0=(0.5, 0.5), c1=(0.5, 0.5)):
        im = self.frame(t)
        if z0 == 1.0 and z1 == 1.0:
            return im
        u = ease(t / dur)
        z = lerp(z0, z1, u)
        cx, cy = lerp(c0[0], c1[0], u) * W, lerp(c0[1], c1[1], u) * H
        w, h = W / z, H / z
        x0 = min(max(cx - w / 2, 0), W - w)
        y0 = min(max(cy - h / 2, 0), H - h)
        return im.transform((W, H), Image.EXTENT, (x0, y0, x0 + w, y0 + h), Image.BICUBIC)


# ---- overlays -----------------------------------------------------------------------------------

def shadow_text(img, xy, text, f, fill=WHITE, anchor="la", shadow=6, alpha=1.0):
    """Text with a soft drop shadow, faded by alpha."""
    if alpha <= 0:
        return
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.text((xy[0] + 2, xy[1] + 3), text, font=f, fill=(0, 0, 0, int(200 * alpha)), anchor=anchor)
    layer = layer.filter(ImageFilter.GaussianBlur(shadow))
    d = ImageDraw.Draw(layer)
    d.text(xy, text, font=f, fill=fill + (int(255 * alpha),), anchor=anchor)
    img.paste(layer, (0, 0), layer)


def panel(img, box, radius=18, fill=(10, 20, 14), alpha=0.72):
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.rounded_rectangle(box, radius=radius, fill=fill + (int(255 * alpha),))
    img.paste(layer, (0, 0), layer)


def caption(img, t, dur, title, sub=None, x=80, y=870):
    """A lower-third: a title and a line under it, sliding in and fading out."""
    a = ease((t - 0.25) / 0.45) * (1 - ease((t - (dur - 0.6)) / 0.45))
    if a <= 0:
        return
    dx = (1 - ease_out((t - 0.25) / 0.6)) * -40
    ft, fs = F_BOLD(54), F_SEMI(32)
    d = ImageDraw.Draw(img)
    tw = d.textlength(title, font=ft)
    sw = d.textlength(sub, font=fs) if sub else 0
    bw = max(tw, sw) + 70
    bh = 150 if sub else 100
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    ld.rounded_rectangle((x + dx, y, x + dx + bw, y + bh), radius=16, fill=(10, 22, 15, int(190 * a)))
    ld.rounded_rectangle((x + dx, y, x + dx + 8, y + bh), radius=4, fill=GREEN + (int(255 * a),))
    ld.text((x + dx + 36, y + 18), title, font=ft, fill=WHITE + (int(255 * a),))
    if sub:
        ld.text((x + dx + 36, y + 90), sub, font=fs, fill=(205, 230, 205, int(255 * a)))
    img.paste(layer, (0, 0), layer)


def badge(img, t, text, xy, start=0.4, f=None, fill=GOLD, dur=None):
    a = ease((t - start) / 0.35)
    if dur is not None:
        a *= 1 - ease((t - (dur - 0.5)) / 0.4)
    if a <= 0:
        return
    f = f or F_BOLD(40)
    d = ImageDraw.Draw(img)
    tw = d.textlength(text, font=f)
    s = 0.85 + 0.15 * ease_out((t - start) / 0.35)
    x, y = xy
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    pad = 26
    h = f.size + 30
    ld.rounded_rectangle((x - pad, y - h / 2, x + tw + pad, y + h / 2), radius=h / 2, fill=fill + (int(240 * a),))
    ld.text((x, y), text, font=f, fill=DARK + (int(255 * a),), anchor="lm")
    if s != 1.0:
        layer = layer.resize((int(W * s), int(H * s)), Image.BILINEAR)
        ox, oy = int(x * (1 - s)), int(y * (1 - s))
        canvas = Image.new("RGBA", img.size, (0, 0, 0, 0))
        canvas.paste(layer, (ox, oy))
        layer = canvas
    img.paste(layer, (0, 0), layer)


def highlight(img, t, box, start=0.6, dur=None, color=GOLD):
    """A rounded outline that draws attention to a part of the screen (box in 1920x1080 pixels)."""
    a = ease((t - start) / 0.3)
    if dur is not None:
        a *= 1 - ease((t - (dur - 0.5)) / 0.4)
    if a <= 0:
        return
    pulse = 1 + 0.25 * math.sin((t - start) * 5) * math.exp(-(t - start) * 1.2)
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    g = 8 * pulse
    ld.rounded_rectangle((box[0] - g, box[1] - g, box[2] + g, box[3] + g), radius=14, outline=color + (int(255 * a),), width=5)
    img.paste(layer, (0, 0), layer)


def vignette_dim(img, amount):
    if amount <= 0:
        return img
    return Image.blend(img, Image.new("RGB", img.size, (0, 0, 0)), amount)


def timer_chip(img, t, text, xy=(1660, 970)):
    a = ease((t - 0.2) / 0.3)
    panel(img, (xy[0] - 20, xy[1] - 40, xy[0] + 210, xy[1] + 40), radius=40, alpha=0.75 * a)
    d = ImageDraw.Draw(img)
    d.text((xy[0] + 5, xy[1]), "⏱", font=font("seguiemj.ttf", 38), embedded_color=True, anchor="lm")
    d.text((xy[0] + 62, xy[1] - 2), text, font=F_BOLD(44), fill=WHITE, anchor="lm")


# ---- the scenes ---------------------------------------------------------------------------------

def scenes():
    """Returns [(vo key or None, minimum seconds, render(t, dur) -> Image)]."""
    import scenes_def
    return scenes_def.build(globals())


def main():
    vo = {}
    for p in glob.glob(os.path.join(HERE, "vo", "*.mp3")):
        k = os.path.splitext(os.path.basename(p))[0]
        out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", p],
                             capture_output=True, text=True).stdout
        vo[k] = float(out)
    plan = scenes()
    # timings: each scene overlaps the next by XFADE
    t = 0.0
    timeline = []
    sounds = []
    for key, minimum, fn, *snd in plan:
        dur = max(minimum, (LEAD + vo[key] + TAIL) if key else 0)
        timeline.append((t, dur, key, fn))
        # (a scene's own sounds - the commentators, the crowd: placed in the whole video's time)
        for at, wav, vol, _ in (snd[0](dur) if snd and callable(snd[0]) else (snd[0] if snd else [])):
            sounds.append((round(t + at, 3), wav, vol))
        t += dur - XFADE
    total = t + XFADE
    print(f"total {total:.1f}s")
    json.dump([(s, d, k) for s, d, k, _ in timeline], open(os.path.join(HERE, "timeline.json"), "w"), indent=1)
    json.dump(sounds, open(os.path.join(HERE, "sounds.json"), "w"), indent=1)
    if "--plan" in sys.argv:
        for s_, d_, k_, _ in timeline:
            print(f"{s_:7.2f} {d_:6.2f} {k_}")
        return

    ow, oh = (W // 2, H // 2) if PREVIEW else (W, H)
    out = os.path.join(HERE, "preview_video.mp4" if PREVIEW else "video_only.mp4")
    ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
                           "-s", f"{ow}x{oh}", "-r", str(FPS), "-i", "-", "-c:v", "libx264",
                           "-preset", "veryfast" if PREVIEW else "slow", "-crf", "26" if PREVIEW else "16",
                           "-pix_fmt", "yuv420p", out], stdin=subprocess.PIPE)
    n = int(total * FPS)
    only = None
    if "--only" in sys.argv:
        only = int(sys.argv[sys.argv.index("--only") + 1])
    for i in range(n):
        tt = i / FPS
        active = [(s, d, k, fn) for (s, d, k, fn) in timeline if s <= tt < s + d]
        if only is not None and not any(timeline.index(a) == only for a in active):
            continue
        frame = None
        for s, d, k, fn in active:
            im = fn(tt - s, d)
            # (fade in over the overlap with the scene before)
            a = ease((tt - s) / XFADE) if s > 0 else 1.0
            frame = im if frame is None or a >= 1 else Image.blend(frame, im, a)
        # (fade from and to black at the very ends)
        if tt < 0.6:
            frame = Image.blend(Image.new("RGB", (W, H)), frame, ease(tt / 0.6))
        if tt > total - 1.2:
            frame = Image.blend(frame, Image.new("RGB", (W, H)), ease((tt - (total - 1.2)) / 1.2))
        if PREVIEW:
            frame = frame.resize((ow, oh), Image.BILINEAR)
        ff.stdin.write(frame.tobytes())
        if i % 150 == 0:
            print(f"{tt:6.1f}s / {total:.1f}s", flush=True)
    ff.stdin.close()
    ff.wait()
    print("wrote", out)


if __name__ == "__main__":
    main()
