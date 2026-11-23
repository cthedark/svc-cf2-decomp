#!/usr/bin/env python3
"""Make the synthetic picture pack for the phase 6a done test (docs/done-test.md): a
native-size override pack that covers EVERY Japanese or mixed item of the inventory
(tools/gfx/text_graphics.json) with obviously synthetic lettering, built and checked by
tools/gfx/pack.py. It is not a translation.

  tools/gfx/pseudo_pack.py [--export DIR] [--src DIR] [--out DIR] [--lang ja,mixed]
                           [--report FILE.json]

Needs the items exported (tools/gfx/export_text_graphics.py --out DIR). Writes the edited
PNGs to --src (default work/done/pseudo-pack-src/<id>/), the pack to --out (default
work/done/pseudo-pack/) and a coverage report (default work/done/pseudo-pack-report.json).
All of it stays in work/ (the PNGs keep the item's palettes and layout).

What each editable cell gets (the cell's own 4 colours, so pack.py's rules hold):
  - every pixel repainted: diagonal stripes in the two colours closest in brightness,
    and the item id ("BTN.STORY") in our own 3x5 pixel font, in the third colour,
    repeated along each 8-pixel row band; nothing of the original tile is kept, so no
    original lettering can stay visible in a covered cell;
  - a tile used by several cells of the item (same key) is painted once (from its first
    cell, in the tile's own orientation) and copied to the others, as pack.py requires;
  - cells that are not the item's own or are one colour all over are locked and left
    alone (pack.py would ignore an edit there anyway).

Coverage report per item: cells, editable cells painted, shared cells painted (the tile
also shows outside the item on its sample screen), one-colour cells of the item (cannot
carry ink), cells whose palette cannot show a change, and whether the layout is known
(ROM-only items: the tiles are replaced by key, but their order on screen is unknown, so
the lettering is a marker pattern, not readable text).
"""
import argparse
import json
import math
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image

from gfxlib import WORK, decode_tile, encode_tile, rgb12

HERE = Path(__file__).resolve().parent
KEY = (255, 0, 255)

# Our own 3x5 font (5 rows of 3 bits). Made for this tool; any letter not listed draws "?".
FONT = {
    "A": "010101111101101", "B": "110101110101110", "C": "011100100100011", "D": "110101101101110",
    "E": "111100110100111", "F": "111100110100100", "G": "011100101101011", "H": "101101111101101",
    "I": "111010010010111", "J": "001001001101010", "K": "101101110101101", "L": "100100100100111",
    "M": "101111111101101", "N": "110101101101101", "O": "010101101101010", "P": "110101110100100",
    "Q": "010101101110011", "R": "110101110101101", "S": "011100010001110", "T": "111010010010010",
    "U": "101101101101111", "V": "101101101101010", "W": "101101111111101", "X": "101101010101101",
    "Y": "101101010010010", "Z": "111001010100111", "0": "111101101101111", "1": "010110010010111",
    "2": "110001010100111", "3": "110001010001110", "4": "101101111001001", "5": "111100110001110",
    "6": "011100111101111", "7": "111001010010010", "8": "111101111101111", "9": "111101111001110",
    ".": "000000000000010", "_": "000000000000111", "-": "000000111000000", " ": "000000000000000",
    "?": "110001010000010", "#": "101111101111101",
}


def lum(rgb):
    return 0.3 * rgb[0] + 0.59 * rgb[1] + 0.11 * rgb[2]


def roles(palette):
    """(ink, stripe a, stripe b) as colour indices: the colour farthest in brightness from
    the other two is the ink."""
    pal = [rgb12(v) for v in palette]
    ink = max((1, 2, 3), key=lambda i: abs(lum(pal[i]) - sum(lum(pal[j]) for j in (1, 2, 3) if j != i) / 2))
    a, b = [j for j in (1, 2, 3) if j != ink]
    return ink, a, b


def text_bits(text):
    """Column bit masks (5 rows) of `text` in the 3x5 font, 1 px apart: one int per column."""
    cols = []
    for ch in text.upper():
        bits = FONT.get(ch, FONT["?"])
        for c in range(3):
            cols.append(sum(1 << r for r in range(5) if bits[3 * r + c] == "1"))
        cols.append(0)
    return cols


def paint_cell(c, label_cols, width):
    """The new tile (8x8 colour indices, in screen orientation) for cell c of an item
    `width` px wide: stripes + the label repeated along the row band."""
    ink, sa, sb = roles(c["palette"])
    px = [[sa if (c["x"] + x + c["y"] + y) % 4 < 2 else sb for x in range(8)] for y in range(8)]
    n = len(label_cols)
    band = c["y"] // 8
    for x in range(8):
        X = c["x"] + x
        col = label_cols[(X + 5 * band) % n]
        for r in range(5):
            if col >> r & 1:
                px[1 + r][x] = ink
    return px


def orient(px, hflip, vflip):
    """Screen orientation <-> tile orientation (its own inverse)."""
    if vflip:
        px = px[::-1]
    if hflip:
        px = [row[::-1] for row in px]
    return px


def draw(cells, tiles, size, layer):
    """The layer PNG: every cell drawn from `tiles` (key -> tile-oriented indices) or its
    original tile, colour 0 as magenta."""
    img = Image.new("RGB", size, KEY)
    p = img.load()
    for c in cells:
        if c["layer"] != layer:
            continue
        t = tiles.get(c["key"]) if c["editable"] else None
        if t is None:
            t = decode_tile(bytes.fromhex(c["orig"]))
        t = orient(t, c["hflip"], c["vflip"])
        for y in range(8):
            for x in range(8):
                X, Y = c["x"] + x, c["y"] + y
                if 0 <= X < size[0] and 0 <= Y < size[1]:
                    p[X, Y] = rgb12(c["palette"][t[y][x]]) if t[y][x] else KEY
    return img


def visible(c, t):
    """True when the new tile looks different from the original in the cell's colours."""
    pal = [None] + [rgb12(v) for v in c["palette"][1:]]
    o = decode_tile(bytes.fromhex(c["orig"]))
    return any(pal[t[y][x]] != pal[o[y][x]] for y in range(8) for x in range(8))


def make_item(tpl, src_dir):
    cells = tpl["cells"]
    label = text_bits(tpl["id"] + " ")
    tiles, rep = {}, dict(id=tpl["id"], lang=tpl["lang"], cells=len(cells), painted=0, shared_painted=0,
                          one_colour=0, not_own=0, palette_cannot_show=0, repeated_keys=0,
                          layout="known" if "rom" not in tpl["layers"] else "unknown (ROM-only tiles)")
    uses = {}
    for c in cells:
        uses[c["key"]] = uses.get(c["key"], 0) + 1
    for c in cells:
        b = bytes.fromhex(c["orig"])
        if not c["editable"]:
            if b.count(b[0]) == len(b) and c["rom"]:
                rep["one_colour"] += 1
            else:
                rep["not_own"] += 1
            continue
        if c["key"] in tiles:
            continue
        t = orient(paint_cell(c, label, tpl["width"]), c["hflip"], c["vflip"])
        if not visible(c, t):
            # guarantee a visible change: invert ink and stripe on every pixel
            ink, sa, sb = roles(c["palette"])
            t = [[ink if v != ink else sa for v in row] for row in t]
        if not visible(c, t):
            rep["palette_cannot_show"] += 1
            continue
        tiles[c["key"]] = t
        if uses[c["key"]] > 1:
            rep["repeated_keys"] += 1
    for c in cells:
        if c["editable"] and c["key"] in tiles:
            rep["painted"] += 1
            rep["shared_painted"] += 1 if c["shared"] else 0
    for layer in tpl["layers"]:
        draw(cells, tiles, (tpl["width"], tpl["height"]), layer).save(src_dir / ("%s.png" % layer))
    rep["keys_replaced"] = len(tiles)
    return rep


def main():
    ap = argparse.ArgumentParser(description="synthetic picture pack for the done test")
    ap.add_argument("--export", default=str(WORK / "done" / "export"))
    ap.add_argument("--src", default=str(WORK / "done" / "pseudo-pack-src"))
    ap.add_argument("--out", default=str(WORK / "done" / "pseudo-pack"))
    ap.add_argument("--lang", default="ja,mixed", help="inventory languages to cover")
    ap.add_argument("--report", default=str(WORK / "done" / "pseudo-pack-report.json"))
    ap.add_argument("--min-frac", type=float, default=1.0,
                    help="min_tiles as a fraction of each item's keys (default 1: all, pack.py's default)")
    a = ap.parse_args()
    inv = json.loads((HERE / "text_graphics.json").read_text())
    langs = set(a.lang.split(","))
    src = Path(a.src)
    reports, dirs, missing = [], [], []
    for item in inv["items"]:
        if item["lang"] not in langs:
            continue
        e = Path(a.export) / item["id"]
        if not (e / "template.json").exists():
            missing.append(item["id"])
            continue
        d = src / item["id"]
        if d.exists():
            shutil.rmtree(d)
        d.mkdir(parents=True)
        shutil.copyfile(e / "template.json", d / "template.json")
        tpl = json.loads((d / "template.json").read_text())
        rep = make_item(tpl, d)
        rep["kind"] = item["kind"]
        rep["source"] = ("sample" if "seen" in item else "background" if "bg" in item else
                         "font" if "glyphs" in item else "made at run time" if "rom" not in item and "rect" in item
                         else "rom only")
        reports.append(rep)
        if rep["keys_replaced"]:
            dirs.append(str(d))
    if missing:
        sys.exit("not exported: %s (run tools/gfx/export_text_graphics.py --out %s)" % (", ".join(missing), a.export))
    rc = subprocess.call([sys.executable, str(HERE / "pack.py"), "--out", a.out,
                          "--name", "done-test pseudo pack (synthetic lettering)"] + dirs)
    if rc == 0 and a.min_frac < 1:
        # An item is active only while min_tiles of its keys are in character RAM (default:
        # all). Screens that load an item over several frames, or animate part of it (the
        # highlighted buttons), show the original until the last key arrives; a lower
        # min_tiles replaces what is there sooner (docs/done-test.md).
        pj = Path(a.out) / "pack.json"
        doc = json.loads(pj.read_text())
        for it in doc["items"]:
            n = len(it["tiles"]) + len(it["require"])
            it["min_tiles"] = max(1, min(n, math.ceil(a.min_frac * n)))
        pj.write_text(json.dumps(doc, indent=1) + "\n")
        print("min_tiles: %.0f%% of each item's keys" % (100 * a.min_frac))
    Path(a.report).write_text(json.dumps(dict(items=reports), indent=1) + "\n")
    tot = lambda k: sum(r[k] for r in reports)  # noqa: E731
    print("%d items (%s): %d cells, %d painted (%d shared), %d one-colour, %d not the item's own, "
          "%d palette cannot show; %d items with unknown layout" % (
              len(reports), a.lang, tot("cells"), tot("painted"), tot("shared_painted"), tot("one_colour"),
              tot("not_own"), tot("palette_cannot_show"), sum(1 for r in reports if r["layout"] != "known")))
    for r in reports:
        if not r["keys_replaced"]:
            print("  not covered: %s (%s)" % (r["id"], r))
    return rc


if __name__ == "__main__":
    sys.exit(main())
