#!/usr/bin/env python3
"""Make the test override pack: obviously synthetic lettering (our own 3x5 pixel font on
a striped plate) over a few inventory items, built with tools/gfx/pack.py. It checks the
whole path (export, edit, pack, load, show); it is not a translation.

  tools/gfx/make_test_pack.py [--export DIR] [--out DIR]

Needs the items exported first (tools/gfx/export_text_graphics.py). Writes the edited
PNGs to work/gfx/testpack-src/<id>/ and the pack to work/gfx/testpack/ (both git-ignored:
the plates keep the original art around the lettering).
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image

from gfxlib import WORK, rgb12

HERE = Path(__file__).resolve().parent
KEY = (255, 0, 255)

# Our own 3x5 font: 5 rows of 3 bits per character.
FONT = {
    "A": "010101111101101", "B": "110101110101110", "C": "011100100100011", "D": "110101101101110",
    "E": "111100110100111", "F": "111100110100100", "G": "011100101101011", "H": "101101111101101",
    "I": "111010010010111", "K": "101101110101101", "L": "100100100100111", "M": "101111111101101",
    "N": "110101101101101", "O": "010101101101010", "P": "110101110100100", "R": "110101110101101",
    "S": "011100010001110", "T": "111010010010010", "U": "101101101101111", "W": "101101111111101",
    "X": "101101010101101", "Y": "101101010010010", "1": "010110010010111", "2": "110001010100111",
    "!": "010010010000010", "-": "000000111000000", "[": "110100100100110", "]": "011001001001011",
    " ": "000000000000000", "?": "110001010000010",
}

# item id -> text (fits the editable cells; 4 px per character)
TEXTS = {
    "title.press_a": "[TEST PACK!]",
    "head.card_battle": "[XX-BATL]",
    "head.main_menu": "[TOP MENU!]",
    "btn.story": "[STORY TEST]",
    "btn.story_lit": "[STORY TEST]",
    "duel.loser": "LOST",
    "bg.1": "[TEST ROOM]",
}


def plate(img, tpl, layer, text):
    """Stripes in colour 1/2 over the editable cells, text in colour 3 (cell palettes)."""
    px = img.load()
    # Only cells whose tile is the item's own: shown once in the item and nowhere else.
    count = {}
    for c in tpl["cells"]:
        count[c["key"]] = count.get(c["key"], 0) + 1
    cells = [c for c in tpl["cells"] if c["layer"] == layer and c["editable"] and not c["shared"]
             and count[c["key"]] == 1]
    if not cells:
        return 0
    def lum(rgb):
        return 0.3 * rgb[0] + 0.59 * rgb[1] + 0.11 * rgb[2]

    def roles(c):
        """(ink, stripe a, stripe b): the colour index farthest in brightness from the
        other two is the ink."""
        pal = [rgb12(v) for v in c["palette"]]
        best = max((1, 2, 3), key=lambda i: abs(lum(pal[i]) - sum(lum(pal[j]) for j in (1, 2, 3) if j != i) / 2))
        a, b = [j for j in (1, 2, 3) if j != best]
        return pal[best], pal[a], pal[b]
    for c in cells:
        ink, sa, sb = roles(c)
        for y in range(8):
            for x in range(8):
                X, Y = c["x"] + x, c["y"] + y
                if X < img.width and Y < img.height:
                    px[X, Y] = sa if (X + Y) % 4 < 2 else sb
    by_pos = {(c["x"] // 8, c["y"] // 8): c for c in cells}
    x0 = min(c["x"] for c in cells)
    y0 = min(c["y"] for c in cells)
    x1 = max(c["x"] for c in cells) + 8
    y1 = max(c["y"] for c in cells) + 8
    vertical = (y1 - y0) > 2 * (x1 - x0)
    drawn = 0
    for i, ch in enumerate(text.upper()):
        bits = FONT.get(ch, FONT["?"])
        if vertical:   # one character per 8 px going down, 2x scale, centred
            ox, oy, s = x0 + (x1 - x0 - 6) // 2, y0 + 2 + 10 * i, 2
        else:
            ox, oy, s = x0 + 2 + 4 * i, y0 + (y1 - y0 - 5) // 2, 1
        for r in range(5):
            for col in range(3):
                if bits[r * 3 + col] != "1":
                    continue
                for dy in range(s):
                    for dx in range(s):
                        X, Y = ox + s * col + dx, oy + s * r + dy
                        c = by_pos.get((X // 8, Y // 8))
                        if c and 0 <= X < img.width and 0 <= Y < img.height:
                            px[X, Y] = roles(c)[0]
                            drawn += 1
    return drawn


def main():
    import json
    ap = argparse.ArgumentParser()
    ap.add_argument("--export", default=str(WORK / "gfx" / "export"))
    ap.add_argument("--out", default=str(WORK / "gfx" / "testpack"))
    a = ap.parse_args()
    src = WORK / "gfx" / "testpack-src"
    dirs = []
    for iid, text in TEXTS.items():
        e = Path(a.export) / iid
        if not (e / "template.json").exists():
            sys.exit("%s not exported: run tools/gfx/export_text_graphics.py --only %s" % (iid, iid))
        d = src / iid
        if d.exists():
            shutil.rmtree(d)
        shutil.copytree(e, d)
        tpl = json.loads((d / "template.json").read_text())
        for layer in tpl["layers"]:
            img = Image.open(d / ("%s.png" % layer)).convert("RGB")
            if plate(img, tpl, layer, text):
                img.save(d / ("%s.png" % layer))
        dirs.append(str(d))
    return subprocess.call([sys.executable, str(HERE / "pack.py"), "--out", a.out, "--name", "test pack (synthetic)"]
                           + dirs)


if __name__ == "__main__":
    sys.exit(main())
