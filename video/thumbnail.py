"""The YouTube thumbnail for the intro video: python thumbnail.py -> thumbnail.jpg (1280x720)."""
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance
import render as R

FRAME = int(sys.argv[1]) if len(sys.argv) > 1 else 419
img = R.Seq("fly_open").files[FRAME]
img = Image.open(img).convert("RGB")
img = ImageEnhance.Color(img).enhance(1.15)
img = ImageEnhance.Contrast(img).enhance(1.05)
W, H = img.size
# (a dark band on the left for the text)
grad = Image.new("L", (W, H))
gd = ImageDraw.Draw(grad)
for x in range(W):
    gd.line((x, 0, x, H), fill=int(215 * max(0, 1 - x / (W * 0.55)) ** 1.2))
img = Image.composite(Image.new("RGB", (W, H)), img, grad)
R.shadow_text(img, (80, 150), "OpenTee", R.F_BLACK(170), shadow=10)
d = ImageDraw.Draw(img)
gx = 80 + d.textlength("OpenTee", font=R.F_BLACK(170))
R.shadow_text(img, (gx, 150), "Golf", R.F_BLACK(170), fill=R.GREEN, shadow=10)
R.shadow_text(img, (86, 380), "Play any real course", R.F_BOLD(86), shadow=8)
R.shadow_text(img, (86, 490), "Built in minutes", R.F_BOLD(86), fill=(215, 235, 215), shadow=8)
R.badge(img, 5, "FREE", (112, 700), f=R.F_BLACK(78))
R.badge(img, 5, "OPEN SOURCE", (112 + 262, 700), f=R.F_BLACK(78), fill=R.GREEN)
img.resize((1280, 720), Image.LANCZOS).save("thumbnail.jpg", quality=92)
print("wrote thumbnail.jpg")
