# Renders the FM-1 Native app icon (Source/Resources/icon.png, 1024 px): an orange FM-1-style panel with
# its screen showing an FM waveform, two black knobs, and a row of the FM-1's keys along the bottom.
import math
from PIL import Image, ImageDraw, ImageFilter

S = 4096                       # drawn at 4x, scaled down
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
u = S / 1024

def R(x0, y0, x1, y1): return [x0 * u, y0 * u, x1 * u, y1 * u]

# body: orange, a soft top highlight
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle(R(0, 0, 1024, 1024), radius=224 * u, fill=255)
body = Image.new("RGBA", (S, S))
bd = ImageDraw.Draw(body)
for y in range(S):
    t = y / S
    c = (int(246 - 18 * t), int(122 - 22 * t), int(48 - 10 * t), 255)
    bd.line([(0, y), (S, y)], fill=c)
img.paste(body, (0, 0), mask)

# the keybed along the bottom: a slightly darker orange tray (the keys are drawn last, over it)
d.rectangle(R(0, 690, 1024, 1024), fill=(214, 92, 34, 255))
d.rectangle(R(0, 690, 1024, 702), fill=(176, 70, 24, 255))
strip = Image.new("L", (S, S), 0)
ImageDraw.Draw(strip).rounded_rectangle(R(0, 0, 1024, 1024), radius=224 * u, fill=255)
cut = Image.new("RGBA", (S, S), (0, 0, 0, 0))
img = Image.composite(img, cut, strip)
d = ImageDraw.Draw(img)

# the screen: a dark bezel, a deep blue-black glass, an orange FM waveform
d.rounded_rectangle(R(96, 108, 588, 600), radius=64 * u, fill=(34, 30, 28, 255))
d.rounded_rectangle(R(128, 140, 556, 568), radius=40 * u, fill=(18, 22, 30, 255))
pts = []
for i in range(0, 401):
    x = 148 + i * (388 / 400)
    t = i / 400
    env = math.sin(math.pi * t) ** 0.8
    y = 354 - 150 * env * math.sin(2 * math.pi * 2.5 * t + 1.3 * math.sin(2 * math.pi * 2.5 * t))
    pts.append((x * u, y * u))
glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(glow).line(pts, fill=(255, 140, 60, 160), width=int(40 * u), joint="curve")
glow = glow.filter(ImageFilter.GaussianBlur(18 * u))
img.alpha_composite(glow)
d = ImageDraw.Draw(img)
d.line(pts, fill=(255, 178, 110, 255), width=int(18 * u), joint="curve")
# glass sheen
sheen = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(sheen).polygon([(128 * u, 140 * u), (556 * u, 140 * u), (556 * u, 220 * u), (128 * u, 330 * u)], fill=(255, 255, 255, 18))
img.alpha_composite(sheen)
d = ImageDraw.Draw(img)

# two knobs: a shadow, a black skirt, a cap, a peach pointer
def knob(cx, cy, r, ang):
    sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse(R(cx - r, cy - r + 14, cx + r, cy + r + 14), fill=(60, 20, 0, 120))
    sh = sh.filter(ImageFilter.GaussianBlur(14 * u))
    img.alpha_composite(sh)
    dd = ImageDraw.Draw(img)
    dd.ellipse(R(cx - r, cy - r, cx + r, cy + r), fill=(22, 22, 22, 255))
    for k in range(48):           # knurling
        a = 2 * math.pi * k / 48
        dd.line([((cx + (r - 2) * math.cos(a)) * u, (cy + (r - 2) * math.sin(a)) * u),
                 ((cx + (r - 18) * math.cos(a)) * u, (cy + (r - 18) * math.sin(a)) * u)], fill=(48, 48, 48, 255), width=int(4 * u))
    rc = r * 0.72
    dd.ellipse(R(cx - rc, cy - rc, cx + rc, cy + rc), fill=(36, 36, 36, 255))
    dd.ellipse(R(cx - rc, cy - rc, cx + rc, cy - rc + rc * 0.9), fill=(46, 46, 46, 255))
    a = math.radians(ang)
    dd.line([((cx + rc * 0.15 * math.cos(a)) * u, (cy + rc * 0.15 * math.sin(a)) * u),
             ((cx + rc * 0.95 * math.cos(a)) * u, (cy + rc * 0.95 * math.sin(a)) * u)], fill=(242, 165, 140, 255), width=int(20 * u))
knob(790, 232, 118, -130)
knob(790, 500, 118, -40)

# the FM-1's keys: tall rounded keys with a slit down the middle, the slit glowing on the held ones;
# they run off the bottom edge like the keybed does
keys = Image.new("RGBA", (S, S), (0, 0, 0, 0))
kd = ImageDraw.Draw(keys)
kw, gap = 168, 30
x0 = (1024 - (5 * kw + 4 * gap)) / 2
for i in range(5):
    x = x0 + i * (kw + gap)
    lit = i in (1, 3)
    kd.rounded_rectangle(R(x, 744, x + kw, 1120), radius=70 * u, fill=(120, 44, 12, 150))           # shadow
    top = (250, 120, 64) if lit else (240, 104, 46)
    side = (226, 88, 30)
    kd.rounded_rectangle(R(x, 730, x + kw, 1100), radius=70 * u, fill=side + (255,))
    kd.rounded_rectangle(R(x + 14, 736, x + kw - 14, 1090), radius=60 * u, fill=top + (255,))
    sx = x + kw / 2
    if lit:
        glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
        ImageDraw.Draw(glow).rounded_rectangle(R(sx - 22, 772, sx + 22, 946), radius=22 * u, fill=(255, 236, 200, 200))
        keys.alpha_composite(glow.filter(ImageFilter.GaussianBlur(16 * u)))
        kd = ImageDraw.Draw(keys)
        kd.rounded_rectangle(R(sx - 9, 786, sx + 9, 932), radius=9 * u, fill=(255, 246, 228, 255))
    else:
        kd.rounded_rectangle(R(sx - 9, 786, sx + 9, 932), radius=9 * u, fill=(150, 56, 16, 255))
keys = keys.filter(ImageFilter.GaussianBlur(0.6 * u))
img.alpha_composite(Image.composite(keys, Image.new("RGBA", (S, S), (0, 0, 0, 0)), strip))

# macOS's icon grid: the tile is 824 px inside a 1024 canvas, with a soft shadow under it
tile = img.resize((824, 824), Image.LANCZOS)
out = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
shadow = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
ImageDraw.Draw(shadow).rounded_rectangle([100, 112, 924, 936], radius=180, fill=(0, 0, 0, 110))
out.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(14)))
out.alpha_composite(tile, (100, 100))
out.save("Source/Resources/icon.png")
img.resize((1024, 1024), Image.LANCZOS).save("Source/Resources/icon-square.png")   # full-bleed, for Android and Windows
