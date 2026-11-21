#!/usr/bin/env python3
"""make_vr_art.py - turn the user's own photos of the cabinet's artwork into
textures for the VR cabinet (port/fm_vr.c).

The pictures are Konami's artwork: they stay on the user's PC (work\\cabinet art
in, data573 out) and are never committed. Without these files the cabinet is
drawn in plain colours as before.

  python tools/make_vr_art.py --src "F:\\FightingMania\\work\\cabinet art" --out data573

Inputs (names as the user saved them):
  mqrquee.jpg             the POP topper sign, a straight-on picture
  cabinetinstruction.png  the "how to play" card, photographed at a slant: the
                          four corners below are where the card's edges meet in
                          that photo (fitted to its outline, 2026-11-21), and it
                          is straightened to 1.6 : 1
Outputs:
  vr_art_topper.fmt, vr_art_card.fmt: "FMT1", uint32 width, uint32 height,
  then width x height RGBA bytes, bottom row first (OpenGL's order). Alpha is
  0 outside the card's rounded corners.

Needs Pillow (pip install pillow).
"""
import argparse
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

# Card corners in cabinetinstruction.png (1000 x 563): top-left, top-right,
# bottom-right, bottom-left, in pixels.
CARD_CORNERS = [(107.4, 23.6), (898.0, 13.8), (952.7, 550.3), (53.6, 553.2)]
CARD_SIZE = (1024, 640)
CARD_RADIUS = 0.030      # rounded corners, as a share of the width
TOPPER_WIDTH = 1024


def solve(a, b):
    """Gaussian elimination, n x n."""
    n = len(b)
    m = [row[:] + [b[i]] for i, row in enumerate(a)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(m[r][c]))
        m[c], m[p] = m[p], m[c]
        for r in range(n):
            if r != c:
                f = m[r][c] / m[c][c]
                for k in range(c, n + 1):
                    m[r][k] -= f * m[c][k]
    return [m[i][n] / m[i][i] for i in range(n)]


def perspective_coeffs(dst, src):
    """Pillow's PERSPECTIVE maps output (x, y) to input; find the 8 numbers."""
    a, b = [], []
    for (x, y), (u, v) in zip(dst, src):
        a.append([x, y, 1, 0, 0, 0, -u * x, -u * y]); b.append(u)
        a.append([0, 0, 0, x, y, 1, -v * x, -v * y]); b.append(v)
    return solve(a, b)


def write_fmt(img, path):
    img = img.convert("RGBA").transpose(Image.FLIP_TOP_BOTTOM)
    with open(path, "wb") as f:
        f.write(b"FMT1" + struct.pack("<II", img.width, img.height))
        f.write(img.tobytes())
    print(f"wrote {path} ({img.width} x {img.height})")


def make_card(src, out):
    im = Image.open(src).convert("RGB")
    w, h = CARD_SIZE
    coeffs = perspective_coeffs([(0, 0), (w, 0), (w, h), (0, h)], CARD_CORNERS)
    card = im.transform((w, h), Image.PERSPECTIVE, coeffs, Image.BICUBIC)
    # Rounded corners (the card's own), soft edged.
    r = int(CARD_RADIUS * w)
    mask = Image.new("L", (w * 4, h * 4), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w * 4 - 1, h * 4 - 1), r * 4, fill=255)
    card.putalpha(mask.resize((w, h), Image.LANCZOS))
    write_fmt(card, out)


def make_topper(src, out):
    im = Image.open(src).convert("RGB")
    h = round(im.height * TOPPER_WIDTH / im.width)
    write_fmt(im.resize((TOPPER_WIDTH, h), Image.LANCZOS).filter(ImageFilter.SMOOTH), out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", required=True, help="folder with mqrquee.jpg and cabinetinstruction.png")
    ap.add_argument("--out", required=True, help="data573 folder")
    a = ap.parse_args()
    done = 0
    for name, fn, outname in (("mqrquee.jpg", make_topper, "vr_art_topper.fmt"),
                              ("cabinetinstruction.png", make_card, "vr_art_card.fmt")):
        p = os.path.join(a.src, name)
        if os.path.exists(p):
            fn(p, os.path.join(a.out, outname)); done += 1
        else:
            print(f"not found, skipped: {p}")
    return 0 if done else 1


if __name__ == "__main__":
    sys.exit(main())
