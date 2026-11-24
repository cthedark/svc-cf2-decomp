#!/usr/bin/env python3
"""Contact sheet of PNG frames (e.g. cf2-hires-check --shots output), in a grid.

  tools/render/sheet.py OUT.png IMG.png [...] [--cols 4] [--width 320] [--crop X,Y,W,H]

Every image is scaled (nearest) to --width pixels wide, or cropped first with --crop
(in the image's own pixels) to compare a detail across filters.
"""
import argparse

from PIL import Image, ImageDraw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("images", nargs="+")
    ap.add_argument("--cols", type=int, default=4)
    ap.add_argument("--width", type=int, default=320)
    ap.add_argument("--crop", default="")
    a = ap.parse_args()
    ims = []
    for p in a.images:
        im = Image.open(p).convert("RGB")
        if a.crop:
            x, y, w, h = (int(v) for v in a.crop.split(","))
            # crop coordinates are native pixels; scale them to this image
            k = im.width // 160
            im = im.crop((x * k, y * k, (x + w) * k, (y + h) * k))
        h = im.height * a.width // im.width
        ims.append((p, im.resize((a.width, h), Image.NEAREST)))
    cols = min(a.cols, len(ims))
    rows = (len(ims) + cols - 1) // cols
    cell_h = max(im.height for _, im in ims) + 14
    sheet = Image.new("RGB", (cols * (a.width + 4), rows * cell_h), (40, 40, 40))
    d = ImageDraw.Draw(sheet)
    for i, (p, im) in enumerate(ims):
        x, y = (i % cols) * (a.width + 4), (i // cols) * cell_h
        sheet.paste(im, (x, y + 14))
        d.text((x + 2, y + 1), p.split("/")[-1], fill=(255, 255, 255))
    sheet.save(a.out)


if __name__ == "__main__":
    main()
