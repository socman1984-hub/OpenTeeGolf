"""The YouTube thumbnail (1280x720): the picked tree in autumn colours, the course builder title."""
import os
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance, ImageFont

V = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "unreal", "OpenTeeGolf", "Saved", "Screenshots", "vid")
F = lambda n, s: ImageFont.truetype(os.path.join(r"C:\Windows\Fonts", n), s)
W, H = 1280, 720
GREEN, GOLD, WHITE = (122, 196, 120), (240, 200, 90), (255, 255, 255)

bg = Image.open(os.path.join(V, "d_pick", "f00205.png")).convert("RGB").crop((560, 120, 1620, 716)).resize((W, H), Image.LANCZOS).transpose(Image.FLIP_LEFT_RIGHT)
bg = ImageEnhance.Color(bg).enhance(1.25)
bg = ImageEnhance.Contrast(bg).enhance(1.08)
# (darker on the left, under the words)
shade = Image.new("L", (W, H))
ImageDraw.Draw(shade).rectangle((0, 0, W, H), fill=0)
for x in range(W):
    a = int(max(0, 190 * (1 - x / 700)))
    ImageDraw.Draw(shade).line((x, 0, x, H), fill=a)
bg.paste(Image.new("RGB", (W, H), (6, 14, 9)), (0, 0), shade)

# the editor's aerial map, an inset bottom right
ins = Image.open(os.path.join(V, "edit_all", "f00039.png")).convert("RGB").crop((480, 380, 960, 680)).resize((300, 188), Image.LANCZOS)
frame = Image.new("RGB", (310, 198), WHITE)
frame.paste(ins, (6, 6))
sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
ImageDraw.Draw(sh).rounded_rectangle((W - 346, 28, W - 36, 226), radius=12, fill=(0, 0, 0, 170))
bg.paste(sh.filter(ImageFilter.GaussianBlur(10)), (0, 0), sh.filter(ImageFilter.GaussianBlur(10)))
bg.paste(frame, (W - 346, 28))

img = bg.convert("RGBA")


def text(xy, s, f, fill, stroke=6, anchor="la"):
    lay = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    d.text((xy[0] + 4, xy[1] + 6), s, font=f, fill=(0, 0, 0, 190), anchor=anchor, stroke_width=stroke, stroke_fill=(0, 0, 0, 190))
    lay = lay.filter(ImageFilter.GaussianBlur(5))
    d = ImageDraw.Draw(lay)
    d.text(xy, s, font=f, fill=fill, anchor=anchor, stroke_width=stroke, stroke_fill=(8, 18, 10))
    img.alpha_composite(lay)


text((48, 40), "OpenTee", F("seguibl.ttf", 64), WHITE, stroke=3)
w = ImageDraw.Draw(img).textlength("OpenTee", font=F("seguibl.ttf", 64))
text((48 + w, 40), "Golf", F("seguibl.ttf", 64), GREEN, stroke=3)
text((44, 150), "BUILD IT.", F("seguibl.ttf", 128), WHITE)
text((44, 290), "CHANGE IT.", F("seguibl.ttf", 128), GOLD)
text((48, 450), "Any real course, your way", F("segoeuib.ttf", 48), WHITE, stroke=4)

# FREE badge
d = ImageDraw.Draw(img)
f = F("seguibl.ttf", 46)
tw = d.textlength("FREE", font=f)
d.rounded_rectangle((48, 548, 48 + tw + 52, 618), radius=35, fill=GREEN)
d.text((48 + 26, 583), "FREE", font=f, fill=(10, 24, 14), anchor="lm")
f2 = F("seguibl.ttf", 34)
x2 = 48 + tw + 70
tw2 = d.textlength("OPEN SOURCE", font=f2)
d.rounded_rectangle((x2, 556, x2 + tw2 + 44, 610), radius=27, fill=GOLD)
d.text((x2 + 22, 583), "OPEN SOURCE", font=f2, fill=(10, 24, 14), anchor="lm")

img.convert("RGB").save("thumbnail.png", optimize=True)
print(os.path.getsize("thumbnail.png"))
