#!/usr/bin/env python3
"""Honest striped bend proof: diff effect-on vs effect-off screenshots.

Usage: pixel-diff.py ON.png OFF.png [--dock-y0 680] [--menubar-y1 28]
Reports total diff, diff bbox, and diff inside dock/menubar bands.
Clock pixels change every minute, so a diff confined to the clock
area (top-right) is NOT a bend proof. Bend proof requires diff
pixels along the dock/menubar rim over the stripes, ideally with
DebugSolid magenta first proving the quad lands at all.
"""
import argparse, sys
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("on"); ap.add_argument("off")
ap.add_argument("--dock-y0", type=int, default=680)
ap.add_argument("--menubar-y1", type=int, default=28)
a = ap.parse_args()
A = Image.open(a.on).convert("RGB"); B = Image.open(a.off).convert("RGB")
assert A.size == B.size, f"size mismatch {A.size} vs {B.size}"
diff = [(x, y) for y in range(A.height) for x in range(A.width)
        if A.getpixel((x, y)) != B.getpixel((x, y))]
print(f"size={A.size} diff_pixels={len(diff)}")
if diff:
    print("bbox=", (min(x for x, y in diff), min(y for x, y in diff),
                     max(x for x, y in diff), max(y for x, y in diff)))
print("menubar_band_diff=", sum(1 for x, y in diff if y < a.menubar_y1))
print("dock_band_diff=", sum(1 for x, y in diff if y >= a.dock_y0))
print("clock_area_diff(x>900,y<28)=", sum(1 for x, y in diff if x > 900 and y < 28))
# Magenta DebugSolid check on the ON shot
mag = sum(1 for y in range(A.height) for x in range(A.width)
          if A.getpixel((x, y))[0] > 200 and A.getpixel((x, y))[1] < 80
          and A.getpixel((x, y))[2] > 200)
print("magenta_pixels_on=", mag)
