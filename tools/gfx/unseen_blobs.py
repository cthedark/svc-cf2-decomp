#!/usr/bin/env python3
"""Tile blobs named in the 0x090000 object records that no screen sample showed
(docs/notes-gfx.md): finds {ptr24, u16 count} pairs in 0x090000-0x09FFFF (top pointer
byte 0x2A-0x2D, count 1-0x180), drops those at least half covered by a range of
work/gfx/survey/ranges.json (tools/gfx/survey.py), and draws the rest as 16-column tile
strips in grey into work/gfx/survey/unseen_NN.png.

  tools/gfx/unseen_blobs.py
"""
import json
from gfxlib import WORK, load_rom, decode_tile, u16
from PIL import Image, ImageDraw
rom = load_rom()
ranges = json.load(open(WORK / "gfx" / "survey" / "ranges.json"))
seen = [(r["rom0"], r["rom1"]) for r in ranges]
refs = {}
for o in range(0x090000, 0x0A0000 - 6):
    if 0x2A <= rom[o + 2] <= 0x2D and rom[o + 3] == 0:
        p = (rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16) - 0x200000
        n = u16(rom, o + 4)
        if 0 < n <= 0x180:
            refs.setdefault(p, set()).add(n)
cands = []
for p, ns in sorted(refs.items()):
    n = max(ns)
    end = p + 16 * n
    cov = sum(max(0, min(end, b) - max(p, a)) for a, b in seen)
    if cov < 0.5 * (end - p):
        cands.append((p, n))
# drop blobs inside a bigger candidate
out = []
for p, n in cands:
    if out and p < out[-1][0] + 16 * out[-1][1]:
        continue
    out.append((p, n))
print(len(out), "unseen blobs")
pal = [(255, 255, 255), (170, 170, 170), (85, 85, 85), (0, 0, 0)]
cols = 16
blocks = []
for p, n in out:
    rows = (n + cols - 1) // cols
    im = Image.new("RGB", (cols * 8, rows * 8), (255, 0, 255))
    for k in range(n):
        t = decode_tile(rom[p + 16 * k:p + 16 * k + 16])
        for y in range(8):
            for x in range(8):
                im.putpixel(((k % cols) * 8 + x, (k // cols) * 8 + y), pal[t[y][x]])
    blocks.append((p, n, im.resize((im.width * 2, im.height * 2), Image.NEAREST)))
# pack into sheets of height <= 1400
sheet_no, y, sheet = 0, 0, None
W = 2 * (cols * 16 + 10)
def flush():
    global sheet, sheet_no
    if sheet:
        sheet.save(str(WORK / "gfx" / "survey" / ("unseen_%02d.png" % sheet_no)))
        sheet_no += 1
col = 0
for p, n, im in blocks:
    h = im.height + 14
    if sheet is None or y + h > 1400:
        if col == 0 and sheet is not None:
            col, y = 1, 0
        else:
            flush()
            sheet = Image.new("RGB", (W, 1400), (40, 40, 40))
            col, y = 0, 0
    d = ImageDraw.Draw(sheet)
    ox = col * (W // 2)
    d.text((ox + 2, y), "0x%06X n%d" % (p, n), fill=(255, 255, 0))
    sheet.paste(im, (ox + 2, y + 12))
    y += h
flush()
print(sheet_no, "sheets")
