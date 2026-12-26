# Renders the FM-1 Native app icon (Source/Resources/icon.png, 1024 px): an orange FM-1-style panel with
# its screen showing an FM waveform, two black knobs, and the 4-track's four faders along the bottom.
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

# the console strip along the bottom: warm grey, a groove above it
d.rectangle(R(0, 690, 1024, 1024), fill=(156, 152, 143, 255))
d.rectangle(R(0, 690, 1024, 700), fill=(120, 116, 108, 255))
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

# four faders: black slots, ribbed caps with a peach line, at different levels
for i, lvl in enumerate([0.35, 0.7, 0.5, 0.82]):
    x = 152 + i * 240
    d.rounded_rectangle(R(x - 14, 742, x + 14, 990), radius=14 * u, fill=(14, 14, 14, 255))
    cy = 970 - lvl * 200
    sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle(R(x - 56, cy - 34 + 10, x + 56, cy + 34 + 10), radius=10 * u, fill=(0, 0, 0, 120))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(8 * u)))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle(R(x - 56, cy - 34, x + 56, cy + 34), radius=10 * u, fill=(28, 28, 28, 255))
    for k in range(-3, 4):
        if k == 0: continue
        d.line([((x - 48) * u, (cy + k * 9) * u), ((x + 48) * u, (cy + k * 9) * u)], fill=(52, 52, 52, 255), width=int(3 * u))
    d.line([((x - 52) * u, cy * u), ((x + 52) * u, cy * u)], fill=(242, 165, 140, 255), width=int(7 * u))

# macOS's icon grid: the tile is 824 px inside a 1024 canvas, with a soft shadow under it
tile = img.resize((824, 824), Image.LANCZOS)
out = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
shadow = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
ImageDraw.Draw(shadow).rounded_rectangle([100, 112, 924, 936], radius=180, fill=(0, 0, 0, 110))
out.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(14)))
out.alpha_composite(tile, (100, 100))
out.save("Source/Resources/icon.png")
img.resize((1024, 1024), Image.LANCZOS).save("Source/Resources/icon-square.png")   # full-bleed, for Android and Windows
