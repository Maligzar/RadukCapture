"""Build assets/RadukCapture.ico from Raduk's own Jupiter capture.

    python tools/make_icon.py

Source: assets/RadukCapture-icon-source.png (Dec 12 2026 Jupiter with the
Great Red Spot, the owner's own image). The crop is centred on the planet's
centroid (centre of the disc's pixel area, not brightness-weighted, so the
bright limb does not pull it off centre) and cut tight to the disc. The
corners outside the disc are made transparent and the edge sits just inside
the limb, so no black background or dark rim is left. Small sizes get a little unsharp masking so the belts and the red spot
still read at 16 and 32 px.

Writes assets/RadukCapture.ico (16, 24, 32, 48, 64, 128, 256) and
assets/RadukCapture-icon-256.png. Needs Pillow and numpy.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "assets", "RadukCapture-icon-source.png")
ICO = os.path.join(ROOT, "assets", "RadukCapture.ico")
PNG256 = os.path.join(ROOT, "assets", "RadukCapture-icon-256.png")

SIZES = [16, 24, 32, 48, 64, 128, 256]
DISC_THRESHOLD = 25      # 8-bit luminance; background median is 0
EDGE_FRACTION = 0.5      # limb = first ring darker than this share of the disc
EDGE_INSET = 1.0         # px trimmed inside the limb so no dark rim is left
# Unsharp mask per size: (radius, percent, threshold). None = no sharpening.
SHARPEN = {16: (0.6, 120, 0), 24: (0.7, 100, 0), 32: (0.8, 80, 0),
           48: (0.8, 60, 0), 64: (1.0, 40, 0)}


def disc_geometry(rgb):
    lum = np.asarray(rgb, dtype=np.float64).mean(axis=2)
    ys, xs = np.nonzero(lum > DISC_THRESHOLD)
    if xs.size == 0:
        sys.exit("no planet found in source image")
    cx, cy = xs.mean(), ys.mean()
    # Walk out in 1 px rings until the light falls below half the disc's
    # interior level: that is the limb. The faint glow and the dark limb
    # outside it are cut, so the icon edge is planet, not black.
    yy, xx = np.indices(lum.shape)
    dist = np.hypot(xx - cx, yy - cy)
    r_max = np.hypot(xs - cx, ys - cy).max()
    interior = np.median(lum[dist < 0.7 * r_max])
    radius = r_max
    for r in np.arange(0.7 * r_max, r_max, 1.0):
        ring = (dist >= r) & (dist < r + 1.0)
        if np.median(lum[ring]) < EDGE_FRACTION * interior:
            radius = r
            break
    return cx, cy, radius - EDGE_INSET


def disc_mask(size, scale=8):
    """Anti-aliased circular alpha, drawn large and shrunk."""
    big = Image.new("L", (size * scale, size * scale), 0)
    ImageDraw.Draw(big).ellipse((0, 0, size * scale - 1, size * scale - 1), fill=255)
    return big.resize((size, size), Image.LANCZOS)


def main():
    rgb = Image.open(SRC).convert("RGB")
    cx, cy, r = disc_geometry(rgb)
    box = (cx - r, cy - r, cx + r, cy + r)
    print(f"centroid ({cx:.1f}, {cy:.1f}) radius {r:.1f} px")

    frames = []
    for s in SIZES:
        img = rgb.resize((s, s), Image.LANCZOS, box=box)
        if s in SHARPEN:
            rad, pct, thr = SHARPEN[s]
            img = img.filter(ImageFilter.UnsharpMask(radius=rad, percent=pct, threshold=thr))
        img = img.convert("RGBA")
        img.putalpha(disc_mask(s))
        frames.append(img)

    big = frames[-1]
    big.save(PNG256)
    # Pillow writes each size from the matching frame in append_images.
    big.save(ICO, format="ICO", sizes=[(s, s) for s in SIZES], append_images=frames[:-1])
    print("wrote", ICO, "and", PNG256)


if __name__ == "__main__":
    main()
