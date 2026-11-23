#!/usr/bin/env python3
"""Picture ranges a new set of screen samples shows that an older survey did not.

  tools/bot/new_pictures.py NEW_RANGES.json OLD_RANGES.json [--sheet OUT.png] [--min-tiles 3]

Both files are tools/gfx/survey.py output (ranges.json). Lists every ui/bg range of the new
survey that overlaps no range of the old one (ROM offset, tiles, first sample, screen box,
layers), and with --sheet draws a contact sheet of each one's largest crop, labelled with
its ROM offset, so the crops can be looked at for lettering. The scan directory is the one
survey.py read (--scan, default: the directory holding NEW_RANGES.json's samples, given
here with --scan).
"""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("new")
    ap.add_argument("old")
    ap.add_argument("--scan", help="scan directory of the new survey (for --sheet)")
    ap.add_argument("--sheet")
    ap.add_argument("--min-tiles", type=int, default=3)
    a = ap.parse_args()
    old = [(r["rom0"], r["rom1"]) for r in json.load(open(a.old))]
    found = []
    for r in json.load(open(a.new)):
        if r["region"] not in ("ui", "bg", "other") or r["tiles"] < a.min_tiles:
            continue
        if any(min(r["rom1"], b) - max(r["rom0"], o) > 0 for o, b in old):
            continue
        best = max(r["uses"], key=lambda u: (u["cells"], -u["frame"]))
        found.append((r, best))
        print("0x%06X %3d tiles  first %s %d  largest %s %d box %s %s  samples %d" % (
            r["rom0"], r["tiles"], r["screens"][0][0], r["screens"][0][1], best["script"], best["frame"],
            best["box"], ",".join(best["layers"]), r["n_samples"]))
    if a.sheet and a.scan and found:
        col_w, row_h, cols = 340, 190, 4
        rows = (len(found) + cols - 1) // cols
        sheet = Image.new("RGB", (col_w * cols, row_h * rows), (40, 40, 40))
        d = ImageDraw.Draw(sheet)
        for j, (r, u) in enumerate(found):
            im = Image.open(Path(a.scan) / u["script"] / ("s_%06d.png" % u["frame"])).convert("RGB")
            x0, y0, x1, y1 = u["box"]
            crop = im.crop((max(0, x0 - 2), max(0, y0 - 2), min(160, x1 + 2), min(152, y1 + 2)))
            sc = max(1, min(2, (col_w - 10) // max(1, crop.width), (row_h - 22) // max(1, crop.height)))
            crop = crop.resize((crop.width * sc, crop.height * sc), Image.NEAREST)
            ox, oy = (j % cols) * col_w, (j // cols) * row_h
            sheet.paste(crop, (ox + 4, oy + 18))
            d.text((ox + 4, oy + 3), "0x%06X %s %d" % (r["rom0"], u["script"], u["frame"]), fill=(255, 255, 0))
        sheet.save(a.sheet)
    print("%d new ranges" % len(found))


if __name__ == "__main__":
    main()
