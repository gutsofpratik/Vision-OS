#!/usr/bin/env python3
"""Contact sheet: every system glyph at 48px (enlarged) + 16px (optical),
dark and light, plus a menu-bar strip mock. Uses ImageMagick convert."""
import os, subprocess, tempfile
from PIL import Image, ImageDraw, ImageFont
from generate_system_icons import ICONS, SVG

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "screenshots", "system-icons.png")
NAMES = list(ICONS)  # definition order = grouped order
COLS, CELL, BIG, SMALL, LABEL = 8, 150, 52, 16, 22

def render(inner, color, px, tmp):
    src = os.path.join(tmp, "i.svg"); dst = os.path.join(tmp, "i.png")
    with open(src, "w") as f:
        f.write(SVG.format(inner).replace("currentColor", color))
    subprocess.run(["convert", "-background", "none", "-density", "288",
                    src, "-resize", "%dx%d" % (px, px), dst], check=True)
    return Image.open(dst).convert("RGBA")

def font(sz):
    for p in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",):
        if os.path.exists(p): return ImageFont.truetype(p, sz)
    return ImageFont.load_default()

def panel(names, bg, fg, tmp):
    rows = (len(names) + COLS - 1) // COLS
    img = Image.new("RGB", (COLS * CELL, rows * (CELL - 18)), bg)
    d = ImageDraw.Draw(img)
    for i, name in enumerate(names):
        x, y = (i % COLS) * CELL, (i // COLS) * (CELL - 18)
        big = render(ICONS[name][1], fg, BIG, tmp)
        small = render(ICONS[name][1], fg, SMALL, tmp)
        img.paste(big, (x + (CELL - BIG) // 2 - 14, y + 12), big)
        img.paste(small, (x + (CELL - BIG) // 2 + BIG - 6, y + 12 + BIG - SMALL), small)
        d.text((x + CELL // 2, y + 12 + BIG + 8), name, fill=fg,
               font=font(13), anchor="ma")
    return img

def main():
    with tempfile.TemporaryDirectory() as tmp:
        dark = panel(NAMES, (24, 24, 28), "#f5f5f7", tmp)
        light = panel(NAMES, (242, 242, 246), "#1d1d1f", tmp)
        # menu-bar strip mock (dark): wifi bt sound battery search cc widgets
        strip = Image.new("RGB", (dark.width, 64), (16, 16, 20))
        d = ImageDraw.Draw(strip)
        d.text((24, 32), "Glass OS   File  Edit  View  Window  Help", fill="#f5f5f7",
               font=font(17), anchor="lm")
        x = dark.width - 24
        d.text((x, 32), "Fri 18 Dec  11:30 AM", fill="#f5f5f7", font=font(17), anchor="rm")
        x -= 210
        for name in ("widgets", "control-centre", "search", "battery", "sound", "bluetooth", "wifi"):
            ic = render(ICONS[name][1], "#f5f5f7", 20, tmp)
            x -= 34
            strip.paste(ic, (x, 22), ic)
        sheet = Image.new("RGB", (dark.width, dark.height + light.height + strip.height + 8), (128, 128, 128))
        sheet.paste(strip, (0, 0)); sheet.paste(dark, (0, strip.height + 4))
        sheet.paste(light, (0, strip.height + 4 + dark.height + 4))
        os.makedirs(os.path.dirname(OUT), exist_ok=True)
        sheet.save(OUT)
        print(OUT, sheet.size, len(NAMES), "glyphs")

if __name__ == "__main__":
    main()
