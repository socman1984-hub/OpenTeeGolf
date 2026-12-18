"""The YouTube thumbnail (1280x720): Majestic Springs' 6th, a big gold 0.44 and what's in it."""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance, ImageFont

V = r"C:\Users\rartz\Desktop\Claude Projects\GolfSim\unreal\OpenTeeGolf\Saved\Screenshots"
F = lambda n, s: ImageFont.truetype(os.path.join(r"C:\Windows\Fonts", n), s)
W, H = 1280, 720
GREEN, GOLD, WHITE = (122, 196, 120), (240, 200, 90), (255, 255, 255)
FRAME = os.environ.get("THUMB_FRAME", "f00060")

bg = Image.open(os.path.join(V, "vid", "c_hero", FRAME + ".png")).convert("RGB").resize((W, H), Image.LANCZOS)
bg = ImageEnhance.Color(bg).enhance(1.2)
bg = ImageEnhance.Contrast(bg).enhance(1.06)
shade = Image.new("L", (W, H))
sd = ImageDraw.Draw(shade)
for x in range(W):
    sd.line((x, 0, x, H), fill=int(max(0, 200 * (1 - x / 760))))
bg.paste(Image.new("RGB", (W, H), (6, 14, 9)), (0, 0), shade)

img = bg.convert("RGBA")
# a commentator's line, as the video shows them, top right
box = Image.new("RGBA", (W, H), (0, 0, 0, 0))
bd = ImageDraw.Draw(box)
bd.rounded_rectangle((W - 560, 40, W - 34, 196), radius=20, fill=(10, 20, 14, 225))
bd.rounded_rectangle((W - 560, 40, W - 550, 196), radius=5, fill=GOLD + (255,))
bd.text((W - 528, 58), "COMMENTARY", font=F("segoeuib.ttf", 26), fill=GOLD + (255,))
bd.text((W - 528, 96), "\u201c261 yards, and in", font=F("seguisb.ttf", 40), fill=WHITE + (255,))
bd.text((W - 528, 142), "the fairway!\u201d", font=F("seguisb.ttf", 40), fill=WHITE + (255,))
img.alpha_composite(box)


def text(xy, s, f, fill, stroke=6, anchor="la"):
    lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    d.text((xy[0] + 4, xy[1] + 6), s, font=f, fill=(0, 0, 0, 190), anchor=anchor, stroke_width=stroke, stroke_fill=(0, 0, 0, 190))
    lay = lay.filter(ImageFilter.GaussianBlur(5))
    d = ImageDraw.Draw(lay)
    d.text(xy, s, font=f, fill=fill, anchor=anchor, stroke_width=stroke, stroke_fill=(8, 18, 10))
    img.alpha_composite(lay)


text((48, 36), "OpenTee", F("seguibl.ttf", 64), WHITE, stroke=3)
w = ImageDraw.Draw(img).textlength("OpenTee", font=F("seguibl.ttf", 64))
text((48 + w, 36), "Golf", F("seguibl.ttf", 64), GREEN, stroke=3)
text((40, 110), "0.44", F("seguibl.ttf", 230), GOLD, stroke=8)
text((48, 380), "WHAT'S NEW", F("seguibl.ttf", 96), WHITE)

d = ImageDraw.Draw(img)
x = 48
for label, col in (("COMMENTATORS", GOLD), ("A CROWD", GREEN), ("NEW SCENERY", GOLD)):
    f = F("seguibl.ttf", 38)
    tw = d.textlength(label, font=f)
    d.rounded_rectangle((x, 540, x + tw + 44, 600), radius=30, fill=col)
    d.text((x + 22, 570), label, font=f, fill=(10, 24, 14), anchor="lm")
    x += tw + 60

img.convert("RGB").save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "thumbnail.png"), optimize=True)
print("thumbnail.png")
