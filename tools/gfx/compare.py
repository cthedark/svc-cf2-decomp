#!/usr/bin/env python3
"""Side-by-side sheet of cf2-gfx-scan/-shot frames from two or more runs (e.g. without and
with an override pack), 2x, one row per frame.

  tools/gfx/compare.py OUT.png DIR_A DIR_B [...] --frames F,F,...
"""
import argparse
from pathlib import Path

from PIL import Image, ImageDraw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("dirs", nargs="+")
    ap.add_argument("--frames", required=True)
    ap.add_argument("--scale", type=int, default=2)
    a = ap.parse_args()
    frames = [int(f) for f in a.frames.split(",") if f]
    s = a.scale
    w, h = 160 * s, 152 * s
    sheet = Image.new("RGB", (len(a.dirs) * (w + 8) + 8, len(frames) * (h + 20) + 8), (40, 40, 40))
    d = ImageDraw.Draw(sheet)
    for r, f in enumerate(frames):
        for c, dd in enumerate(a.dirs):
            p = Path(dd) / ("f_%06d.png" % f)
            x, y = 8 + c * (w + 8), 8 + r * (h + 20)
            d.text((x, y), "%s frame %d" % (Path(dd).name, f), fill=(255, 255, 0))
            if p.exists():
                sheet.paste(Image.open(p).convert("RGB").resize((w, h), Image.NEAREST), (x, y + 14))
    sheet.save(a.out)


if __name__ == "__main__":
    main()
