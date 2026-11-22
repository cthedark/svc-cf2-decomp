#!/usr/bin/env python3
"""Convert a BDF pixel font into the .hex8 format the translation loader reads (docs/l10n.md).

  tools/l10n/font.py BDF OUT.hex8 --name "CF2 Mono 8" [--baseline 6] [--ranges default]
  tools/l10n/font.py --sheet FONT.hex8 OUT.png        (every glyph on a sheet, for viewing)

Each glyph goes into an 8x8 cell with its baseline on row `baseline` (0 = top). Glyphs
whose advance is at most 4 pixels become half width (two per tile), the rest full width.
A glyph that does not fit its cell is left out and reported.

The committed font third_party/cf2mono8/cf2mono8.hex8 was made with:
  tools/l10n/font.py GalmuriMono7.bdf third_party/cf2mono8/cf2mono8.hex8 --name "CF2 Mono 8"
from Galmuri v2.40.4 (SIL OFL 1.1, third_party/cf2mono8/README.md).
"""
import argparse
import re
import sys
from pathlib import Path

DEFAULT_RANGES = [
    (0x0020, 0x007E),  # ASCII
    (0x00A0, 0x00FF),  # Latin-1 (accented letters for other Latin-script languages)
    (0x2010, 0x2027),  # dashes, quotes, ellipsis
    (0x2190, 0x2193),  # arrows
    (0x2460, 0x2473),  # circled numbers
    (0x25A0, 0x25A1), (0x25B2, 0x25B3), (0x25BC, 0x25BD), (0x25CB, 0x25CB), (0x25CF, 0x25CF),
    (0x2605, 0x2606), (0x2665, 0x2665), (0x266A, 0x266A),
    (0x3000, 0x303F),  # CJK punctuation
    (0x3131, 0x318E),  # Hangul compatibility jamo
    (0xAC00, 0xD7A3),  # Hangul syllables (all 11,172)
    (0xFF01, 0xFF5E),  # fullwidth forms
]


def read_bdf(path):
    glyphs = {}
    cur = None
    bitmap = None
    for line in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("STARTCHAR"):
            cur = {}
        elif cur is None:
            continue
        elif line.startswith("ENCODING"):
            cur["cp"] = int(line.split()[1])
        elif line.startswith("DWIDTH"):
            cur["adv"] = int(line.split()[1])
        elif line.startswith("BBX"):
            cur["bbx"] = tuple(int(x) for x in line.split()[1:5])
        elif line == "BITMAP":
            bitmap = []
        elif line == "ENDCHAR":
            cur["rows"] = bitmap or []
            if cur.get("cp", -1) >= 0:
                glyphs[cur["cp"]] = cur
            cur, bitmap = None, None
        elif bitmap is not None:
            bitmap.append((line,))
    return glyphs


def cell_of(g, baseline):
    """-> (advance 4|8, 8 row bytes) or None if it does not fit."""
    w, h, xo, yo = g["bbx"]
    adv = 4 if g["adv"] <= 4 else 8
    if xo < 0 or xo + w > adv or w > 8:
        return None
    rows = [0] * 8
    top = baseline - (yo + h - 1)
    for i, (hexrow,) in enumerate(g["rows"]):
        bits = int(hexrow, 16)
        nbits = len(hexrow) * 4
        y = top + i
        for x in range(w):
            if bits >> (nbits - 1 - x) & 1:
                if not 0 <= y < 8:
                    return None
                rows[y] |= 0x80 >> (xo + x)
    return adv, bytes(rows)


def convert(bdf, out, name, baseline, ranges):
    glyphs = read_bdf(bdf)
    lines = ["# name: %s" % name,
             "# Converted by tools/l10n/font.py from %s (baseline row %d)." % (Path(bdf).name, baseline),
             "# Licence: SIL Open Font License 1.1, see LICENSE in this directory.",
             "# CODEPOINT:ADVANCE:ROWS (8 rows, bit 7 = leftmost pixel; advance 4 = half width)"]
    kept = skipped = 0
    missing = 0
    bad = []
    for lo, hi in ranges:
        for cp in range(lo, hi + 1):
            g = glyphs.get(cp)
            if g is None:
                missing += 1
                continue
            c = cell_of(g, baseline)
            if c is None:
                skipped += 1
                bad.append(cp)
                continue
            lines.append("%04X:%d:%s" % (cp, c[0], c[1].hex().upper()))
            kept += 1
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("%s: %d glyphs, %d do not fit an 8x8 cell (%s), %d not in the font" %
          (out, kept, skipped, " ".join("U+%04X" % c for c in bad[:12]) + (" ..." if len(bad) > 12 else ""), missing))


def sheet(font_path, out_png, cols=64, scale=2):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from cf2text import Font
    from PIL import Image
    f = Font(font_path)
    items = sorted(f.glyphs.items())
    rows = (len(items) + cols - 1) // cols
    img = Image.new("L", (cols * 9, rows * 9), 255)
    px = img.load()
    for i, (ch, (adv, rb)) in enumerate(items):
        ox, oy = (i % cols) * 9, (i // cols) * 9
        for y in range(8):
            for x in range(8):
                px[ox + x, oy + y] = 0 if rb[y] >> (7 - x) & 1 else (235 if x < adv else 200)
    img.resize((img.width * scale, img.height * scale), Image.NEAREST).save(out_png)
    print("%s: %d glyphs" % (out_png, len(items)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("out")
    ap.add_argument("--name", default="converted font")
    ap.add_argument("--baseline", type=int, default=6)
    ap.add_argument("--sheet", action="store_true", help="src is a .hex8 font: draw it into out (PNG)")
    a = ap.parse_args()
    if a.sheet:
        sheet(a.src, a.out)
    else:
        convert(a.src, a.out, a.name, a.baseline, DEFAULT_RANGES)


if __name__ == "__main__":
    main()
