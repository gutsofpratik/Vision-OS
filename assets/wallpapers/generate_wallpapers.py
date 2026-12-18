#!/usr/bin/env python3
"""
Glass OS original wallpaper generator.
Art direction: soft architectural folds + glass light. No copied artwork.
Each fold is a curved ridge field: a broad luminous shoulder, a narrow
specular crest, and a soft shadow trough beside it -- the way light rolls
over bent glass / silk, never flat stripes or circles.
Deterministic: same output every run. 2560x1440 masters.
"""
import json, math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H = 2560, 1440
OUT = os.path.dirname(os.path.abspath(__file__))
SHEET = os.path.join(OUT, "..", "..", "screenshots", "wallpaper-contact-sheet.png")

def hexc(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i+2], 16) / 255.0 for i in (0, 2, 4)], dtype=np.float32)

# concept: geometry shared by dark/light pair; palettes differ.
# folds: (base_y, slope, amp, freq, phase, width, strength, tint_dark, tint_light)
CONCEPTS = [
 dict(name="first-light", title="First Light", default=True,
      dark=dict(top="#0d1430", bottom="#1d1230", glow="#f2a65a", glow2="#5a6fd6"),
      light=dict(top="#e8ecf7", bottom="#f7e3d3", glow="#ffb877", glow2="#93a7e8"),
      glow_xy=(0.72, 0.30), glow2_xy=(0.18, 0.78),
      folds=[
        (0.86, -0.34, 0.055, 1.15, 0.4, 0.16, 0.85, "#e8955a", "#f0a868"),
        (0.66, -0.30, 0.070, 0.95, 2.1, 0.20, 0.65, "#7d84d8", "#8b96dd"),
        (0.44, -0.26, 0.060, 1.30, 4.0, 0.15, 0.50, "#d98a7a", "#e59a86"),
        (1.06, -0.38, 0.045, 0.80, 1.2, 0.13, 0.70, "#4a5aa8", "#6d7fc4"),
        (0.22, -0.20, 0.050, 1.05, 5.3, 0.17, 0.38, "#5a6fc0", "#a9b6e6"),
      ]),
 dict(name="abyss", title="Abyss",
      dark=dict(top="#04121f", bottom="#062a33", glow="#2ec4b6", glow2="#1d5fd1"),
      light=dict(top="#dceef2", bottom="#c3e2e4", glow="#57d6c8", glow2="#6fa8e8"),
      glow_xy=(0.24, 0.26), glow2_xy=(0.82, 0.74),
      folds=[
        (0.78, 0.30, 0.065, 1.05, 1.0, 0.18, 0.80, "#25b3a4", "#3fc2b2"),
        (0.54, 0.26, 0.075, 0.85, 3.2, 0.21, 0.60, "#2a6fd0", "#5b8fdd"),
        (0.30, 0.22, 0.055, 1.25, 5.0, 0.15, 0.48, "#37c8d8", "#6fd2de"),
        (1.00, 0.34, 0.050, 0.75, 2.4, 0.14, 0.68, "#144a8a", "#4d7cb8"),
        (0.10, 0.18, 0.045, 0.95, 0.2, 0.16, 0.34, "#1d7a96", "#8fc3d2"),
      ]),
 dict(name="graphite", title="Graphite",
      dark=dict(top="#0c0d10", bottom="#1c1e24", glow="#c9d2e0", glow2="#5a6474"),
      light=dict(top="#eceef1", bottom="#d6dae1", glow="#ffffff", glow2="#aab4c4"),
      glow_xy=(0.68, 0.22), glow2_xy=(0.16, 0.84),
      folds=[
        (0.84, -0.28, 0.050, 1.00, 0.8, 0.17, 0.72, "#aeb9ca", "#c3ccd9"),
        (0.60, -0.24, 0.068, 0.88, 2.8, 0.20, 0.55, "#6d7889", "#98a3b4"),
        (0.36, -0.20, 0.058, 1.22, 4.6, 0.15, 0.44, "#d4dae4", "#e2e7ee"),
        (1.04, -0.32, 0.044, 0.78, 1.6, 0.13, 0.62, "#454e5e", "#7e8898"),
        (0.16, -0.16, 0.048, 1.02, 5.8, 0.16, 0.32, "#828e9f", "#b6bfcc"),
      ]),
 dict(name="aurora-glass", title="Aurora Glass",
      dark=dict(top="#0a1026", bottom="#160f30", glow="#7a5fd0", glow2="#2fd6a0"),
      light=dict(top="#e6e4f5", bottom="#d9f0e6", glow="#a58ae0", glow2="#6fe0ba"),
      glow_xy=(0.30, 0.20), glow2_xy=(0.78, 0.80),
      folds=[
        (0.80, 0.26, 0.072, 0.92, 2.2, 0.19, 0.80, "#7a5fd0", "#9a82dd"),
        (0.56, 0.22, 0.080, 0.80, 4.4, 0.22, 0.58, "#2fd6a0", "#5cddb4"),
        (0.33, 0.18, 0.060, 1.18, 0.6, 0.15, 0.48, "#4a7fe0", "#7ba3e8"),
        (1.02, 0.30, 0.052, 0.72, 3.4, 0.14, 0.66, "#4a3496", "#7d68bc"),
        (0.13, 0.15, 0.050, 0.98, 5.6, 0.17, 0.34, "#2a9a8a", "#7fc9bc"),
      ]),
 dict(name="ember", title="Ember",
      dark=dict(top="#1c0f14", bottom="#2e1410", glow="#ff8a5c", glow2="#c94a6a"),
      light=dict(top="#f7e8e2", bottom="#f3d9cf", glow="#ffa07a", glow2="#e08aa4"),
      glow_xy=(0.76, 0.68), glow2_xy=(0.20, 0.24),
      folds=[
        (0.72, -0.32, 0.060, 1.08, 1.4, 0.17, 0.85, "#f0784a", "#f4926a"),
        (0.50, -0.28, 0.072, 0.90, 3.6, 0.20, 0.62, "#c94a6a", "#d97590"),
        (0.28, -0.23, 0.056, 1.28, 5.4, 0.15, 0.48, "#e8a05c", "#eeb27e"),
        (0.94, -0.36, 0.048, 0.76, 2.6, 0.13, 0.68, "#8a3049", "#b4657f"),
        (0.09, -0.18, 0.046, 1.00, 0.4, 0.16, 0.34, "#a85a6a", "#c992a0"),
      ]),
 dict(name="glacier", title="Glacier",
      dark=dict(top="#0a1622", bottom="#12293a", glow="#8fd0e8", glow2="#4a7fc9"),
      light=dict(top="#eef5f9", bottom="#d8e9f2", glow="#bfe6f5", glow2="#93bde4"),
      glow_xy=(0.22, 0.70), glow2_xy=(0.80, 0.24),
      folds=[
        (0.82, 0.24, 0.058, 1.02, 3.0, 0.18, 0.78, "#6fb8d8", "#8fc9e2"),
        (0.58, 0.20, 0.070, 0.86, 5.2, 0.21, 0.58, "#4a7fc9", "#759fd6"),
        (0.35, 0.17, 0.054, 1.24, 1.0, 0.15, 0.46, "#a8dcec", "#c2e8f4"),
        (1.03, 0.28, 0.046, 0.74, 4.2, 0.14, 0.64, "#2c5484", "#5d84ac"),
        (0.15, 0.14, 0.048, 0.96, 2.0, 0.16, 0.32, "#5a96b8", "#9dc2d4"),
      ]),
]

def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)

def render(concept, mode):
    # strip-rendered (180-row bands) to keep peak memory low on capped VMs
    out = np.empty((H, W, 3), dtype=np.uint8)
    for y0 in range(0, H, 180):
        out[y0:y0+180] = _render_band(concept, mode, y0, min(y0+180, H))
    return Image.fromarray(out, "RGB")

def _render_band(concept, mode, y0, y1):
    pal = concept[mode]
    yy, xx = np.mgrid[y0:y1, 0:W].astype(np.float32)
    u, v = xx / W, yy / H
    # base vertical gradient with a gentle diagonal drift
    t = np.clip(v * 0.92 + u * 0.08, 0, 1)[..., None]
    img = hexc(pal["top"]) * (1 - t) + hexc(pal["bottom"]) * t
    # large soft glows (light source feel)
    for key, xy, rad, amt in (("glow", concept["glow_xy"], 0.50, 0.26),
                              ("glow2", concept["glow2_xy"], 0.60, 0.20)):
        d2 = ((u - xy[0]) * 1.6) ** 2 + (v - xy[1]) ** 2
        g = np.exp(-d2 / (2 * rad * rad))[..., None]
        img = img * (1 - amt * g) + hexc(pal[key]) * (amt * g)
    # folds
    for (base_y, slope, amp, freq, phase, width, strength, td, tl) in concept["folds"]:
        curve = base_y + slope * (u - 0.5) + amp * np.sin(2 * math.pi * freq * u + phase) \
                + amp * 0.35 * np.sin(2 * math.pi * freq * 2.3 * u + phase * 1.7)
        d = v - curve                      # signed distance-ish to crest
        tint = hexc(td if mode == "dark" else tl)
        # broad luminous shoulder above crest
        shoulder = np.exp(-((d + width * 0.55) ** 2) / (2 * (width * 0.85) ** 2))
        # narrow specular crest
        crest = np.exp(-(d ** 2) / (2 * (width * 0.30) ** 2))
        # soft shadow trough below crest
        trough = np.exp(-((d - width * 0.62) ** 2) / (2 * (width * 0.70) ** 2))
        # fold fades toward side edges so centre stays calm for windows/clock
        side = 0.55 + 0.45 * np.abs(u - 0.5) * 2
        a = (shoulder * 0.52 + crest * 0.20) * strength * side
        img = img * (1 - a[..., None]) + tint * a[..., None]
        # crest lifts toward white (specular), stronger in dark mode
        spec = crest * strength * side * (0.13 if mode == "dark" else 0.07)
        img = img * (1 - spec[..., None]) + spec[..., None]
        # trough darkens (in light mode it becomes a gentle grey-blue shade)
        sh = trough * strength * (0.42 if mode == "dark" else 0.20)
        img = img * (1 - sh[..., None])
    # edge luminance: top (menu bar) and bottom (Dock) zones carry a slow
    # luminance wave along x so glass rims bend visibly there; subtle only.
    wave = 0.5 + 0.5 * np.sin(2 * math.pi * (u * 1.35) + 0.7)
    top_band = (1 - smoothstep(0.0, 0.10, v)) * (wave - 0.5) * 0.10
    bot_band = smoothstep(0.90, 1.0, v) * (wave - 0.5) * 0.12
    img = np.clip(img + (top_band + bot_band)[..., None], 0, 1)
    # vignette + calm centre-top for lock clock readability
    vig = 1 - 0.16 * (((u - 0.5) * 1.25) ** 2 + ((v - 0.46) * 1.35) ** 2)
    img = img * np.clip(vig, 0.78, 1)[..., None]
    # fine grain dither (kills banding on gradients)
    rng = np.random.default_rng(1907 + y0)
    img = np.clip(img + (rng.random((y1-y0, W, 1), dtype=np.float32) - 0.5) / 255.0 * 1.6, 0, 1)
    return (img * 255 + 0.5).astype(np.uint8)

def main():
    manifest = []
    thumbs = []
    for c in CONCEPTS:
        for mode in ("dark", "light"):
            im = render(c, mode)
            stem = f"glass-{c['name']}-{mode}"
            png = os.path.join(OUT, stem + ".png")
            jpg = os.path.join(OUT, stem + ".jpg")
            im.save(png, compress_level=6)
            im.save(jpg, quality=92, subsampling=1)
            manifest.append(dict(file=stem + ".jpg", master=stem + ".png",
                                 name=c["title"], appearance=mode,
                                 default=bool(c.get("default")) and mode == "dark",
                                 width=W, height=H, licence="Original Glass OS artwork"))
            thumbs.append((im.resize((640, 360), Image.LANCZOS),
                           f"{c['title']} · {mode}"))
            print(stem, os.path.getsize(png), os.path.getsize(jpg))
    with open(os.path.join(OUT, "wallpapers.json"), "w") as f:
        json.dump(manifest, f, indent=2)
    # contact sheet 3x4 with labels
    cols, rows, tw, th, lab = 3, 4, 640, 360, 34
    sheet = Image.new("RGB", (cols * tw + (cols + 1) * 16,
                              rows * (th + lab) + (rows + 1) * 16), (16, 17, 20))
    dr = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.truetype("/usr/share/fonts/opentype/inter/Inter-Medium.otf", 21)
    except Exception:
        font = ImageFont.load_default()
    for i, (thumb, label) in enumerate(thumbs):
        x = 16 + (i % cols) * (tw + 16); y = 16 + (i // cols) * (th + lab + 16)
        sheet.paste(thumb, (x, y))
        dr.text((x + 4, y + th + 6), label, fill=(232, 234, 238), font=font)
    os.makedirs(os.path.dirname(SHEET), exist_ok=True)
    sheet.save(SHEET, optimize=True)
    print("sheet", SHEET, sheet.size)

if __name__ == "__main__":
    main()
