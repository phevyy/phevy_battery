"""Draws the README header images docs/banner_en.png and docs/banner_tr.png.

Composed from the logo and the real screenshots in docs/. Needs Pillow and Windows' Segoe UI.

    python scripts/make_banner.py
"""
import os

from PIL import Image, ImageDraw, ImageFont

from make_icon import GREEN, ROOT, WHITE, render

DOCS = os.path.join(ROOT, "docs")
BACK = (13, 11, 28)
MUTED = (158, 163, 174)

TEXT = {
    "en": ("panel_en.png", ["Battery level, remaining time", "and health of your wireless",
                            "mouse and headset"], "Right on the Windows taskbar"),
    "tr": ("panel.png", ["Kablosuz mouse ve kulaklığının", "pili, kalan süresi", "ve sağlığı"],
           "Windows görev çubuğunda"),
}


def font(name, size):
    return ImageFont.truetype(os.path.join(os.environ["WINDIR"], "Fonts", name), size)


def rounded(im, radius):
    mask = Image.new("L", (im.width * 4, im.height * 4), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, mask.width - 1, mask.height - 1), radius * 4, fill=255)
    im = im.convert("RGBA")
    im.putalpha(mask.resize(im.size, Image.LANCZOS))
    return im


def banner(lang):
    shot, headline, sub = TEXT[lang]
    im = Image.new("RGBA", (1600, 720), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, 1599, 719), 32, fill=BACK)

    logo = render(112)
    im.alpha_composite(logo, (80, 72))
    d.text((216, 128), "Phevy Battery", font=font("segoeuib.ttf", 58), fill=WHITE, anchor="lm")
    for i, line in enumerate(headline):
        d.text((80, 232 + i * 76), line, font=font("seguisb.ttf", 56), fill=WHITE)
    d.text((80, 482), sub, font=font("segoeui.ttf", 34), fill=(186, 150, 255))

    # the widget exactly as it looks on the taskbar (first row of styles.png)
    strip = Image.open(os.path.join(DOCS, "styles.png")).crop((150, 12, 522, 56))
    strip = strip.resize((strip.width * 2, strip.height * 2), Image.LANCZOS)
    im.alpha_composite(rounded(strip, 16), (80, 560))

    # the panel, cut off by the bottom edge
    panel = Image.open(os.path.join(DOCS, shot))
    panel = panel.crop((1, 1, panel.width - 1, panel.height - 1))
    panel = rounded(panel, 18).crop((0, 0, panel.width, 720 - 56))
    im.alpha_composite(panel, (1600 - panel.width - 80, 56))

    path = os.path.join(DOCS, "banner_%s.png" % lang)
    im.save(path, optimize=True)
    print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    for lang in TEXT:
        banner(lang)
