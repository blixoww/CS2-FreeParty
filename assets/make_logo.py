"""Generates the CS2 Free Party emblem (original artwork, Cold Steel *mood* only:
crimson, gold, steel). Outputs assets/logo.png (1024 px) and assets/logo.ico (16-256 px).

    python assets/make_logo.py        (needs Pillow)
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
N = 1024  # working size, downscaled for the icon
CRIMSON_DARK = (92, 8, 20)
CRIMSON = (178, 24, 44)
GOLD = (214, 176, 92)
GOLD_DARK = (140, 104, 40)
STEEL_DARK = (24, 27, 34)
STEEL = (58, 64, 78)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def vertical_gradient(size, top, bottom):
    w, h = size
    g = Image.new("RGBA", size)
    px = g.load()
    for y in range(h):
        c = lerp(top, bottom, y / (h - 1)) + (255,)
        for x in range(w):
            px[x, y] = c
    return g


def star(cx, cy, r_out, r_in, points=7, rot=-math.pi / 2):
    pts = []
    for i in range(points * 2):
        r = r_out if i % 2 == 0 else r_in
        a = rot + i * math.pi / points
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def shield_path(cx, top, w, h):
    """Heater shield: straight top, curved sides meeting in a point."""
    pts = []
    left, right = cx - w / 2, cx + w / 2
    pts += [(left, top), (right, top)]
    steps = 40
    for i in range(1, steps + 1):  # right side down to the tip
        t = i / steps
        x = right - (w / 2) * (t ** 2.2)
        y = top + h * 0.38 + (h * 0.62) * math.sin(t * math.pi / 2)
        pts.append((x, y))
    for i in range(steps, -1, -1):  # left side back up
        t = i / steps
        x = left + (w / 2) * (t ** 2.2)
        y = top + h * 0.38 + (h * 0.62) * math.sin(t * math.pi / 2)
        pts.append((x, y))
    return pts


def mask_from(poly, size=(N, N)):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).polygon(poly, fill=255)
    return m


def main():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))

    # Steel disc with a gold rim.
    disc = vertical_gradient((N, N), STEEL, STEEL_DARK)
    dmask = Image.new("L", (N, N), 0)
    ImageDraw.Draw(dmask).ellipse((24, 24, N - 24, N - 24), fill=255)
    img.paste(disc, (0, 0), dmask)
    d = ImageDraw.Draw(img)
    d.ellipse((24, 24, N - 24, N - 24), outline=GOLD, width=22)
    d.ellipse((62, 62, N - 62, N - 62), outline=GOLD_DARK, width=6)

    # Seven-pointed star behind the shield (a nod to "seven", drawn from scratch).
    d.polygon(star(N / 2, N / 2 + 10, 420, 250), fill=(40, 44, 54, 255))
    d.polygon(star(N / 2, N / 2 + 10, 400, 236), fill=(96, 80, 44, 255))

    # Crimson shield with gold border.
    sh = shield_path(N / 2, 250, 470, 560)
    border = shield_path(N / 2, 232, 510, 600)
    img.paste(Image.new("RGBA", (N, N), GOLD + (255,)), (0, 0), mask_from(border))
    img.paste(vertical_gradient((N, N), CRIMSON, CRIMSON_DARK), (0, 0), mask_from(sh))
    # Soft highlight on the upper left of the shield.
    hl = Image.new("L", (N, N), 0)
    ImageDraw.Draw(hl).ellipse((300, 170, 640, 520), fill=70)
    hl = hl.filter(ImageFilter.GaussianBlur(60))
    hl = Image.composite(hl, Image.new("L", (N, N), 0), mask_from(sh))
    img.paste(Image.new("RGBA", (N, N), (255, 255, 255, 255)), (0, 0), hl)

    # Steel sword, point down, through the shield.
    d = ImageDraw.Draw(img)
    cx = N / 2
    blade = [(cx - 34, 300), (cx + 34, 300), (cx + 34, 760), (cx, 860), (cx - 34, 760)]
    d.polygon(blade, fill=(210, 216, 226))
    d.polygon([(cx, 300), (cx + 34, 300), (cx + 34, 760), (cx, 860)], fill=(150, 158, 172))
    d.line([(cx, 310), (cx, 840)], fill=(240, 244, 250), width=6)
    # Cross-guard, grip and pommel in gold.
    d.rounded_rectangle((cx - 170, 262, cx + 170, 306), radius=20, fill=GOLD, outline=GOLD_DARK, width=6)
    d.rectangle((cx - 22, 150, cx + 22, 262), fill=(70, 30, 30))
    for y in range(160, 260, 22):
        d.line([(cx - 22, y), (cx + 22, y + 12)], fill=GOLD_DARK, width=6)
    d.ellipse((cx - 46, 96, cx + 46, 172), fill=GOLD, outline=GOLD_DARK, width=6)

    # Drop shadow under everything, then save.
    shadow = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    shadow.paste((0, 0, 0, 150), (0, 0), img.split()[3].filter(ImageFilter.GaussianBlur(18)))
    out = Image.alpha_composite(shadow, img)

    out.save(os.path.join(HERE, "logo.png"))
    sizes = [(s, s) for s in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)]
    out.resize((256, 256), Image.LANCZOS).save(os.path.join(HERE, "logo.ico"), sizes=sizes)
    print("assets/logo.png, assets/logo.ico")


if __name__ == "__main__":
    main()
