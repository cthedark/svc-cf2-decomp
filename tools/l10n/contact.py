#!/usr/bin/env python3
"""Put frames from several runs side by side (one row per frame, one column per run).

  tools/l10n/contact.py OUT.png --frames 440,500 DIR_A DIR_B ... [--scale 2]
"""
import argparse
from pathlib import Path

from PIL import Image


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("dirs", nargs="+")
    ap.add_argument("--frames", required=True)
    ap.add_argument("--scale", type=int, default=2)
    a = ap.parse_args()
    frames = [int(x) for x in a.frames.split(",")]
    w, h, gap = 160 * a.scale, 152 * a.scale, 4
    sheet = Image.new("RGB", (len(a.dirs) * (w + gap) - gap, len(frames) * (h + gap) - gap), (40, 40, 40))
    for r, f in enumerate(frames):
        for c, d in enumerate(a.dirs):
            p = Path(d) / ("f%06d.png" % f)
            if p.exists():
                img = Image.open(p).convert("RGB").resize((w, h), Image.NEAREST)
                sheet.paste(img, (c * (w + gap), r * (h + gap)))
    sheet.save(a.out)
    print(a.out, sheet.size)


if __name__ == "__main__":
    main()
