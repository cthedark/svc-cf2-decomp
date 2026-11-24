#!/usr/bin/env python3
"""Side-by-side sheets of cf2-hires-text-shot output (docs/upscale.md, "Hi-res text"):
for each frame, the frame scaled by nearest-neighbour next to the frame with the hi-res text
layer, at scale N, one frame per row.

  tools/l10n/hires_text_sheet.py DIR --scale N [--out DIR/sheet_xN.png] [--crop X,Y,W,H]

DIR holds fNNNNNN_nearestN.png / fNNNNNN_hiresN.png. --crop takes a native-pixel box
(scaled by N), e.g. 0,104,160,48 for the dialogue box. Needs Pillow."""
import argparse
import re
from pathlib import Path

from PIL import Image, ImageDraw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--scale", type=int, default=2)
    ap.add_argument("--out")
    ap.add_argument("--crop")
    a = ap.parse_args()
    d = Path(a.dir)
    n = a.scale
    frames = sorted({m.group(1) for p in d.glob("f*_hires%d.png" % n) if (m := re.match(r"f(\d+)_", p.name))})
    pairs = []
    for f in frames:
        near = Image.open(d / ("f%s_nearest%d.png" % (f, n))).convert("RGB")
        hi = Image.open(d / ("f%s_hires%d.png" % (f, n))).convert("RGB")
        if a.crop:
            x, y, w, h = (int(v) * n for v in a.crop.split(","))
            near, hi = near.crop((x, y, x + w, y + h)), hi.crop((x, y, x + w, y + h))
        pairs.append((f, near, hi))
    if not pairs:
        raise SystemExit("no frames at scale %d in %s" % (n, d))
    w, h = pairs[0][1].size
    gap, label = 4, 12
    sheet = Image.new("RGB", (2 * w + gap, len(pairs) * (h + label + gap)), (40, 40, 40))
    draw = ImageDraw.Draw(sheet)
    for i, (f, near, hi) in enumerate(pairs):
        y = i * (h + label + gap)
        draw.text((2, y), "frame %d  x%d: nearest | hi-res text" % (int(f), n), fill=(255, 255, 255))
        sheet.paste(near, (0, y + label))
        sheet.paste(hi, (w + gap, y + label))
    out = Path(a.out) if a.out else d / ("sheet_x%d.png" % n)
    sheet.save(out)
    print("%s: %d frames" % (out, len(pairs)))


if __name__ == "__main__":
    main()
