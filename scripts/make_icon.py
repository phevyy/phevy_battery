"""Draws the logo: a "P" whose bowl is a ring battery gauge, three quarters charged.

Writes res/app.ico (16-256 px) and docs/logo.png. Needs Pillow (pip install pillow);
the generated files are committed, so building the app does not.

    python scripts/make_icon.py
"""
import math
import os

from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(__file__), "..")
TILE = (30, 31, 35)
TRACK = (66, 69, 78)
GREEN = (61, 214, 140)
WHITE = (244, 246, 248)


def render(size):
    n = 1024
    small = size <= 24  # thicker strokes, or the ring disappears
    w = 150 if small else 112  # stroke width
    r = 205                    # ring radius (to the middle of the stroke)
    x, cy = 512 - r // 2 - 66, 400
    cx = x + r
    top, bottom = cy - r - w / 2, 896

    im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, n - 1, n - 1), 230, fill=TILE)

    box = (cx - r - w / 2, cy - r - w / 2, cx + r + w / 2, cy + r + w / 2)
    d.ellipse(box, outline=TRACK, width=w)
    d.arc(box, 180, 90, fill=GREEN, width=w)  # clockwise from the stem
    # round cap where the charge ends (bottom of the ring)
    d.ellipse((cx - w / 2, cy + r - w / 2, cx + w / 2, cy + r + w / 2), fill=GREEN)
    d.rounded_rectangle((x - w / 2, top, x + w / 2, bottom), w / 2, fill=WHITE)

    return im.resize((size, size), Image.LANCZOS)


def main():
    sizes = [16, 20, 24, 32, 48, 64, 256]
    images = [render(s) for s in sizes]
    ico = os.path.join(ROOT, "res", "app.ico")
    images[-1].save(ico, sizes=[(s, s) for s in sizes], append_images=images[:-1])
    logo = os.path.join(ROOT, "docs", "logo.png")
    render(512).save(logo)
    print("wrote", os.path.normpath(ico), "and", os.path.normpath(logo))


if __name__ == "__main__":
    main()
