#!/usr/bin/env python3
"""Renders the 4-track's cassette shell to Source/Resources/cassette.png (RGBA, 2x).

The shell is smoked translucent plastic with an opaque paper label; the label's window and the hub
holes are left see-through so the app can draw the tape packs and the turning hubs underneath.
Geometry is a compact cassette's, in millimetres (100.4 x 63.8). The app writes the tape's title on
the label itself, in Nothing You Could Do (OFL, Source/Resources/NothingYouCouldDo.ttf).

    python3 tools/render_cassette.py
"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "Source", "Resources", "cassette.png")

W_MM, H_MM = 100.4, 63.8
OUT_W = 660                      # 2x of the 330 px the deck draws it at
SS = 3                           # supersampling
S = OUT_W * SS / W_MM            # pixels per mm while drawing
W, H = int(round(W_MM * S)), int(round(H_MM * S))

HUB_Y = 26.0
HUB_X = (50.2 - 21.25, 50.2 + 21.25)
HUB_HOLE_R = 6.3
PILL = (20.0, 18.0, 80.4, 34.0)  # the label's window


def p(*mm):
    return [v * S for v in mm]


def layer():
    return Image.new("RGBA", (W, H), (0, 0, 0, 0))


def rrect(d, box, r, **kw):
    d.rounded_rectangle(p(*box), radius=r * S, **kw)


def noise(size, amount, seed):
    rng = np.random.default_rng(seed)
    n = rng.normal(0, amount, (size[1], size[0])).astype(np.float32)
    return n


def apply_noise(img, amount, seed):
    a = np.asarray(img).astype(np.float32)
    n = noise(img.size, amount, seed)
    for c in range(3):
        a[..., c] = np.clip(a[..., c] + n, 0, 255)
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def vgrad(img, top, bottom):
    """multiply RGB by a vertical ramp from top to bottom (factors)"""
    a = np.asarray(img).astype(np.float32)
    ramp = np.linspace(top, bottom, img.size[1], dtype=np.float32)[:, None]
    for c in range(3):
        a[..., c] = np.clip(a[..., c] * ramp, 0, 255)
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def screw(img, cx, cy, r=1.35, angle=20):
    d = ImageDraw.Draw(img)
    # recess, then the head with a soft radial shine, then the cross
    d.ellipse(p(cx - r - 0.35, cy - r - 0.35, cx + r + 0.35, cy + r + 0.35), fill=(18, 17, 16, 255))
    head = layer()
    hd = ImageDraw.Draw(head)
    steps = 18
    for i in range(steps):
        t = i / (steps - 1)
        rr = r * (1 - 0.85 * t)
        v = int(120 + 120 * t)
        off = -0.35 * r * t
        hd.ellipse(p(cx - rr + off, cy - rr + off, cx + rr + off, cy + rr + off), fill=(v, v, int(v * 0.97), 255))
    mask = layer()
    ImageDraw.Draw(mask).ellipse(p(cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255, 255))
    img.alpha_composite(Image.composite(head, layer(), mask.split()[3]))
    import math
    for a in (angle, angle + 90):
        dx, dy = math.cos(math.radians(a)) * r * 0.8, math.sin(math.radians(a)) * r * 0.8
        d.line(p(cx - dx, cy - dy, cx + dx, cy + dy), fill=(45, 44, 42, 255), width=max(1, int(0.32 * S)))


def main():
    img = layer()

    # --- the shell: smoked translucent plastic, a little lighter at the top
    shell = layer()
    sd = ImageDraw.Draw(shell)
    rrect(sd, (0, 0, W_MM, H_MM), 3.2, fill=(46, 43, 40, 228))
    shell = vgrad(shell, 1.18, 0.82)
    shell = apply_noise(shell, 3.0, 1)
    img.alpha_composite(shell)

    # moulded rim: a lighter line just inside the edge, a darker one outside it
    rim = layer()
    rd = ImageDraw.Draw(rim)
    rrect(rd, (0.25, 0.25, W_MM - 0.25, H_MM - 0.25), 3.0, outline=(255, 255, 255, 40), width=int(0.35 * S))
    rrect(rd, (1.4, 1.4, W_MM - 1.4, H_MM - 1.4), 2.2, outline=(0, 0, 0, 70), width=int(0.25 * S))
    img.alpha_composite(rim.filter(ImageFilter.GaussianBlur(0.25 * S)))

    # write-protect notches on the top edge
    d = ImageDraw.Draw(img)
    for x in (7.0, W_MM - 11.0):
        d.rectangle(p(x, 0, x + 4.0, 1.7), fill=(12, 11, 10, 255))

    # --- the bottom: the raised trapezoid with the head and capstan openings
    trap = layer()
    td = ImageDraw.Draw(trap)
    poly = [(16.5, 50.2), (83.9, 50.2), (88.6, H_MM), (11.8, H_MM)]
    td.polygon([tuple(p(*pt)) for pt in poly], fill=(58, 55, 51, 255))
    trap = vgrad(trap, 1.12, 0.86)
    trap = apply_noise(trap, 2.5, 2)
    img.alpha_composite(trap)
    edge = layer()
    ImageDraw.Draw(edge).line([tuple(p(*pt)) for pt in poly[:2]], fill=(255, 255, 255, 55), width=int(0.3 * S))
    img.alpha_composite(edge)

    d = ImageDraw.Draw(img)
    hole = (14, 13, 12, 255)
    tape = (74, 44, 28, 255)
    # head opening (centre), with the felt pad behind the tape
    d.rectangle(p(44.0, 59.6, 56.4, H_MM), fill=hole)
    d.rectangle(p(47.8, 60.2, 52.6, 62.0), fill=(196, 190, 176, 255))
    d.rectangle(p(48.6, 60.0, 51.8, 60.4), fill=(150, 150, 150, 255))
    # pinch roller / capstan openings and the outer guide windows
    for x in (50.2 - 15.5, 50.2 + 15.5):
        d.ellipse(p(x - 1.5, 57.2 - 1.5, x + 1.5, 57.2 + 1.5), fill=hole)
        d.rectangle(p(x - 2.6, 60.4, x + 2.6, H_MM), fill=hole)
    for x in (50.2 - 26.0, 50.2 + 26.0):
        d.rectangle(p(x - 2.4, 60.6, x + 2.4, H_MM), fill=hole)
    for x in (50.2 - 8.0, 50.2 + 8.0):
        d.ellipse(p(x - 1.1, 56.0 - 1.1, x + 1.1, 56.0 + 1.1), fill=hole)
    # the tape, running along the bottom through the openings
    for x0, x1 in ((50.2 - 28.4, 50.2 - 23.6), (50.2 - 18.1, 50.2 - 12.9), (44.0, 56.4), (50.2 + 12.9, 50.2 + 18.1), (50.2 + 23.6, 50.2 + 28.4)):
        d.rectangle(p(x0, 62.2, x1, 63.1), fill=tape)

    # --- the label, with its window cut out
    label = layer()
    ld = ImageDraw.Draw(label)
    rrect(ld, (6.0, 3.6, W_MM - 6.0, 46.0), 1.6, fill=(236, 230, 214, 255))
    # orange band across the lower part, a thin dark line above it
    ld.rectangle(p(6.0, 36.5, W_MM - 6.0, 46.0), fill=(255, 92, 34, 255))
    ld.rectangle(p(6.0, 35.6, W_MM - 6.0, 36.0), fill=(40, 36, 32, 255))
    rrect(ld, (6.0, 36.5, W_MM - 6.0, 46.0), 1.6, fill=None)
    # ruled writing lines
    for y in (10.0, 13.6):
        ld.line(p(16.0, y, W_MM - 9.0, y), fill=(160, 152, 136, 255), width=max(1, int(0.18 * S)))
    # the "A" box
    ld.rectangle(p(8.4, 5.6, 14.4, 13.6), outline=(40, 36, 32, 255), width=int(0.3 * S))
    try:
        fbig = ImageFont.truetype(os.path.join("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"), int(6.0 * S))
        fsmall = ImageFont.truetype(os.path.join("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"), int(2.1 * S))
    except OSError:
        fbig = fsmall = ImageFont.load_default()
    ld.text(p(11.4, 9.9), "A", font=fbig, fill=(40, 36, 32, 255), anchor="mm")
    ld.text(p(W_MM - 9.0, 40.5), "C-60", font=fsmall, fill=(255, 255, 255, 255), anchor="rm")
    ld.text(p(9.0, 40.5), "4-TRACK  TYPE I  NORMAL", font=fsmall, fill=(255, 255, 255, 255), anchor="lm")
    # (the title is handwritten on these lines by the app, in ballpoint, so it can be edited)
    label = apply_noise(label, 4.0, 3)
    # window: a pill through the label
    cut = Image.new("L", (W, H), 0)
    rrect(ImageDraw.Draw(cut), PILL, (PILL[3] - PILL[1]) / 2, fill=255)
    la = np.asarray(label).copy()
    la[..., 3] = np.where(np.asarray(cut) > 0, 0, la[..., 3])
    label = Image.fromarray(la, "RGBA")
    # a soft shadow of the label's edge onto the shell, then the label
    sh = Image.fromarray(np.dstack([np.zeros((H, W, 3), np.uint8), (np.asarray(label)[..., 3] * 0.5).astype(np.uint8)]), "RGBA")
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(0.5 * S)), (0, int(0.25 * S)))
    img.alpha_composite(label)

    # --- inside the window: clearer plastic, the hub holes fully open, a centre window frame
    a = np.asarray(img).copy()
    pill = np.asarray(cut) > 0
    a[..., 3] = np.where(pill, 70, a[..., 3])
    yy, xx = np.mgrid[0:H, 0:W]
    for hx in HUB_X:
        r = HUB_HOLE_R * S
        inside = (xx - hx * S) ** 2 + (yy - HUB_Y * S) ** 2 < r * r
        a[..., 3] = np.where(inside, 0, a[..., 3])
    img = Image.fromarray(a, "RGBA")
    d = ImageDraw.Draw(img)
    # moulded rings round the hub holes and the pill's edge
    for hx in HUB_X:
        r = HUB_HOLE_R
        d.ellipse(p(hx - r - 0.5, HUB_Y - r - 0.5, hx + r + 0.5, HUB_Y + r + 0.5), outline=(30, 28, 26, 200), width=int(0.5 * S))
    rrect(d, PILL, 8.0, outline=(30, 28, 26, 220), width=int(0.45 * S))
    # the little centre window with its tape-length marks
    cx0, cx1 = 41.2, 59.2
    rrect(d, (cx0, 21.6, cx1, 30.4), 1.0, outline=(220, 215, 200, 120), width=int(0.25 * S))
    for i in range(7):
        x = cx0 + 2 + i * (cx1 - cx0 - 4) / 6
        d.line(p(x, 21.6, x, 22.8 if i % 3 else 23.6), fill=(220, 215, 200, 140), width=max(1, int(0.15 * S)))

    # --- screws
    for cx, cy in ((4.4, 4.6), (W_MM - 4.4, 4.6), (4.4, 59.2), (W_MM - 4.4, 59.2), (50.2, 54.0)):
        screw(img, cx, cy)

    # --- specular: a broad diagonal sheen and a bright top edge
    spec = layer()
    sp = ImageDraw.Draw(spec)
    sp.polygon([tuple(p(*pt)) for pt in ((10, 0), (34, 0), (12, H_MM), (-12, H_MM))], fill=(255, 255, 255, 22))
    sp.polygon([tuple(p(*pt)) for pt in ((38, 0), (44, 0), (22, H_MM), (16, H_MM))], fill=(255, 255, 255, 12))
    spec = spec.filter(ImageFilter.GaussianBlur(2.5 * S))
    shell_mask = Image.new("L", (W, H), 0)
    rrect(ImageDraw.Draw(shell_mask), (0, 0, W_MM, H_MM), 3.2, fill=255)
    spec.putalpha(Image.fromarray(np.minimum(np.asarray(spec.split()[3]), np.asarray(shell_mask)).astype(np.uint8)))
    img.alpha_composite(spec)
    top = layer()
    rrect(ImageDraw.Draw(top), (0.6, 0.4, W_MM - 0.6, 3.0), 1.5, fill=(255, 255, 255, 26))
    img.alpha_composite(top.filter(ImageFilter.GaussianBlur(0.6 * S)))

    out = img.resize((OUT_W, int(round(OUT_W * H_MM / W_MM))), Image.LANCZOS)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    out.save(OUT)
    print(OUT, out.size)


if __name__ == "__main__":
    main()
