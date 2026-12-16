"""Original Breath of Fire Recomp icons, drawn in code (no game art or logos):
a dragon's eye with a slit pupil, wreathed in flame, on a scaled medallion
with a gold rim. The launcher variant adds a small gold play badge.

usage: make_icons.py OUTDIR
Writes bof-game.png/.ico and bof-launcher.png/.ico (16..256 px variants).
"""
import math, os, sys
from PIL import Image, ImageDraw, ImageFilter

S = 2048                      # drawing canvas; downsampled for anti-aliasing
C = S / 2


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def radial(size, inner, outer, center=None, radius=None):
    """RGBA radial gradient image (computed small, scaled up for smoothness)."""
    q = 8
    n = size // q
    im = Image.new("RGBA", (n, n))
    cx, cy = center or (size / 2, size / 2)
    cx, cy, r = cx / q, cy / q, (radius or size / 2) / q
    px = im.load()
    for y in range(n):
        for x in range(n):
            px[x, y] = lerp(inner, outer, min(1.0, math.hypot(x - cx, y - cy) / r))
    return im.resize((size, size), Image.BICUBIC)


def circle_mask(r, cx=C, cy=C):
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
    return m


def flame(d, cx, base_y, w, h, lean, col):
    """One tongue of flame: a teardrop that narrows to a curved tip."""
    pts = []
    for i in range(41):
        t = i / 40                                  # 0 = left base, 1 = right base
        a = math.pi * t
        x = cx - math.cos(a) * w / 2
        y = base_y - math.sin(a) * h * 0.25
        pts.append((x, y))
    tip = (cx + lean, base_y - h)
    left = [(cx - w / 2 + (tip[0] - (cx - w / 2)) * s ** 1.6, base_y + (tip[1] - base_y) * s) for s in (i / 20 for i in range(21))]
    right = [(cx + w / 2 + (tip[0] - (cx + w / 2)) * s ** 1.6, base_y + (tip[1] - base_y) * s) for s in (i / 20 for i in range(21))]
    d.polygon(pts + right + list(reversed(left)), fill=col)


def eye_shape(cx, cy, w, h):
    """Almond outline: two arcs meeting at sharp corners."""
    top, bot = [], []
    for i in range(61):
        t = i / 60
        x = cx - w / 2 + w * t
        s = math.sin(math.pi * t) ** 0.85
        top.append((x, cy - h / 2 * s))
        bot.append((x, cy + h / 2 * s))
    return top + list(reversed(bot))


def medallion(launcher):
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))

    # soft drop shadow
    sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([C - 900, C - 870, C + 900, C + 930], fill=(0, 0, 0, 150))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(40)))

    # gold rim
    rim = radial(S, (255, 226, 140, 255), (150, 92, 24, 255), center=(C - 260, C - 320), radius=1300)
    im.paste(rim, (0, 0), circle_mask(920))
    ImageDraw.Draw(im).ellipse([C - 920, C - 920, C + 920, C + 920], outline=(90, 52, 10, 255), width=22)

    # dark face with dragon scales
    face = radial(S, (120, 28, 22, 255), (24, 6, 10, 255), center=(C, C + 120), radius=900)
    scales = Image.new("RGBA", (S, S), (0, 0, 0, 0))       # own layer, so the lines blend
    fd = ImageDraw.Draw(scales)
    rs = 130
    for row in range(-9, 10):
        for col in range(-9, 10):
            x = C + col * rs * 1.7 + (rs * 0.85 if row % 2 else 0)
            y = C + row * rs * 1.05
            fd.arc([x - rs, y - rs, x + rs, y + rs], 20, 160, fill=(0, 0, 0, 150), width=16)
            fd.arc([x - rs + 14, y - rs + 18, x + rs - 14, y + rs - 10], 40, 140, fill=(255, 120, 80, 40), width=8)
    face.alpha_composite(scales)
    im.paste(face, (0, 0), circle_mask(830))
    ImageDraw.Draw(im).ellipse([C - 830, C - 830, C + 830, C + 830], outline=(255, 214, 120, 255), width=16)

    # flames rising behind the eye, clipped to the face
    fl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(fl)
    for cx, w, h, lean, col in [
        (C - 430, 300, 620, -80, (214, 64, 20, 255)), (C + 430, 300, 620, 80, (214, 64, 20, 255)),
        (C - 230, 360, 860, -60, (238, 110, 26, 255)), (C + 230, 360, 860, 60, (238, 110, 26, 255)),
        (C, 420, 1000, 0, (250, 160, 40, 255)),
        (C - 120, 240, 620, -30, (255, 210, 90, 255)), (C + 120, 240, 620, 30, (255, 210, 90, 255)),
    ]:
        flame(d, cx, C + 230, w, h, lean, col)
    fl = fl.filter(ImageFilter.GaussianBlur(6))
    clip = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    clip.paste(fl, (0, 0), circle_mask(820))
    im.alpha_composite(clip)

    # the eye: dark socket, amber iris, slit pupil, glint
    ey = C + 170
    sock = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(sock).polygon(eye_shape(C, ey, 1180, 600), fill=(20, 4, 6, 255))
    im.alpha_composite(sock.filter(ImageFilter.GaussianBlur(4)))
    iris = radial(S, (255, 240, 150, 255), (200, 70, 10, 255), center=(C, ey), radius=330)
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).polygon(eye_shape(C, ey, 1080, 500), fill=255)
    im.paste(iris, (0, 0), m)
    d = ImageDraw.Draw(im)
    d.polygon(eye_shape(C, ey, 160, 500), fill=(12, 2, 4, 255))           # slit pupil
    d.ellipse([C - 250, ey - 150, C - 150, ey - 50], fill=(255, 255, 240, 230))  # glint
    d.line(eye_shape(C, ey, 1080, 500) + [eye_shape(C, ey, 1080, 500)[0]], fill=(60, 14, 8, 255), width=18)

    if launcher:
        bx, by, br = C + 610, C + 610, 300
        d.ellipse([bx - br - 20, by - br - 20, bx + br + 20, by + br + 20], fill=(30, 10, 10, 255))
        d.ellipse([bx - br, by - br, bx + br, by + br], fill=(242, 190, 70, 255))
        d.polygon([(bx - 95, by - 150), (bx - 95, by + 150), (bx + 155, by)], fill=(40, 12, 10, 255))

    return im


def save(im, out, stem):
    png = im.resize((1024, 1024), Image.LANCZOS)
    png.save(os.path.join(out, stem + ".png"))
    sizes = [16, 24, 32, 48, 64, 128, 256]
    png.save(os.path.join(out, stem + ".ico"), sizes=[(s, s) for s in sizes])


out = sys.argv[1]
os.makedirs(out, exist_ok=True)
save(medallion(False), out, "bof-game")
save(medallion(True), out, "bof-launcher")
