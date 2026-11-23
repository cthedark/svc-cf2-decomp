#!/usr/bin/env python3
"""Convert a pixel font into the .hex8 format language packs use (docs/l10n.md, Fonts).

  tools/l10n/font.py BDF OUT.hex8 --name NAME [--baseline 6] [--ranges RANGES] [--mono]
  tools/l10n/font.py --ttf FONT.ttf --size PX OUT.hex8 --name NAME [--baseline 6] [--ranges RANGES]
  tools/l10n/font.py --sheet FONT.hex8 OUT.png        (every glyph on a sheet, for viewing)

Each glyph keeps its own advance (DWIDTH, 0-16 pixels) and left bearing, with its baseline on
row `baseline` (0 = top) of the 8 rows the game's tiles have, so text can be proportional.
A glyph whose ink does not fit 8 rows or 16 columns is left out and reported.

--mono makes the CF2 Mono 8 kind of font instead: advance 4 (half width, two per tile) for
glyphs at most 4 pixels wide, 8 otherwise, ink inside the advance. The committed
third_party/cf2mono8/cf2mono8.hex8 was made with
  tools/l10n/font.py GalmuriMono7.bdf third_party/cf2mono8/cf2mono8.hex8 --name "CF2 Mono 8" --mono
from Galmuri v2.40.4 (SIL OFL 1.1, third_party/cf2mono8/README.md).

--ttf rasterises an outline or bitmap TrueType/OpenType font with Pillow (FreeType), at
`--size` pixels, ink where coverage is at least half. It works best on pixel fonts drawn
for that size; a hinted outline font at 8 px is usually hard to read.

RANGES: "default" (Latin, Latin-1, punctuation, arrows, CJK punctuation, Hangul, fullwidth
forms), or a comma list of hex ranges like "0020-007E,0400-04FF".
"""
import argparse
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


def parse_ranges(s):
    if s == "default":
        return DEFAULT_RANGES
    out = []
    for part in s.split(","):
        lo, _, hi = part.partition("-")
        out.append((int(lo, 16), int(hi or lo, 16)))
    return out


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
            bitmap.append(line.strip())
    return glyphs


def ink_of(g):
    """BDF glyph -> set of (x, y) ink pixels, x from the pen, y up from the baseline (0 = baseline row)."""
    w, h, xo, yo = g["bbx"]
    ink = set()
    for i, hexrow in enumerate(g["rows"]):
        if not hexrow:
            continue
        bits = int(hexrow, 16)
        nbits = len(hexrow) * 4
        y = yo + h - 1 - i
        for x in range(w):
            if bits >> (nbits - 1 - x) & 1:
                ink.add((xo + x, y))
    return ink


def cell_mono(g, baseline):
    """The CF2 Mono 8 rule: -> (advance 4|8, 8 row bytes) or None if it does not fit."""
    w, h, xo, yo = g["bbx"]
    adv = 4 if g["adv"] <= 4 else 8
    if xo < 0 or xo + w > adv or w > 8:
        return None
    rows = [0] * 8
    for x, y in ink_of(g):
        r = baseline - y
        if not 0 <= r < 8:
            return None
        rows[r] |= 0x80 >> x
    return adv, bytes(rows)


def glyph_line(cp, adv, ink, baseline):
    """A proportional glyph -> its .hex8 line, or None if it does not fit (8 rows, 16 columns,
    left -8..8, advance 0-16)."""
    if not 0 <= adv <= 16:
        return None
    left = min([x for x, _ in ink] + [0])
    if left < -8:
        return None
    rows = [0] * 8
    for x, y in ink:
        r = baseline - y
        c = x - left
        if not 0 <= r < 8 or c >= 16:
            return None
        rows[r] |= 0x8000 >> c
    if left == 0 and not any(r & 0xFF for r in rows):
        return "%04X:%d:%s" % (cp, adv, "".join("%02X" % (r >> 8) for r in rows))
    return "%04X:%d:%d:%s" % (cp, adv, left, "".join("%04X" % r for r in rows))


def header(name, src, baseline, licence):
    return ["# name: %s" % name,
            "# Converted by tools/l10n/font.py from %s (baseline row %d)." % (Path(src).name, baseline),
            "# Licence: %s" % licence,
            "# CODEPOINT:ADVANCE:ROWS (8 px rows, bit 7 leftmost) or CODEPOINT:ADVANCE:LEFT:ROWS (16 px rows)"]


def write(out, lines, kept, bad, missing):
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    Path(out).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("%s: %d glyphs, %d do not fit 8 rows x 16 columns (%s), %d not in the font" %
          (out, kept, len(bad), " ".join("U+%04X" % c for c in bad[:12]) + (" ..." if len(bad) > 12 else ""), missing))


def convert_bdf(bdf, out, name, baseline, ranges, mono, licence):
    glyphs = read_bdf(bdf)
    lines = header(name, bdf, baseline, licence)
    if mono:
        lines[3] = "# CODEPOINT:ADVANCE:ROWS (8 rows, bit 7 = leftmost pixel; advance 4 = half width)"
    kept, bad, missing = 0, [], 0
    for lo, hi in ranges:
        for cp in range(lo, hi + 1):
            g = glyphs.get(cp)
            if g is None:
                missing += 1
                continue
            if mono:
                c = cell_mono(g, baseline)
                line = None if c is None else "%04X:%d:%s" % (cp, c[0], c[1].hex().upper())
            else:
                line = glyph_line(cp, g["adv"], ink_of(g), baseline)
            if line is None:
                bad.append(cp)
                continue
            lines.append(line)
            kept += 1
    write(out, lines, kept, bad, missing)


def convert_ttf(ttf, size, out, name, baseline, ranges, licence):
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        sys.exit("--ttf needs Pillow (pip install pillow); or convert the font to BDF with another tool")
    font = ImageFont.truetype(str(ttf), size)

    def render(ch):
        img = Image.new("L", (48, 32), 0)
        ImageDraw.Draw(img).text((16, 20), ch, font=font, fill=255, anchor="ls")
        ink = set()
        px = img.load()
        for yy in range(32):
            for xx in range(48):
                if px[xx, yy] >= 128:
                    ink.add((xx - 16, 19 - yy))  # y up from the baseline row
        return ink

    notdef = render("\U0010FFFD")
    lines = header(name, ttf, baseline, licence)
    kept, bad, missing = 0, [], 0
    for lo, hi in ranges:
        for cp in range(lo, hi + 1):
            ch = chr(cp)
            ink = render(ch)
            adv = int(round(font.getlength(ch)))
            if (ink == notdef and ink) or (not ink and cp != 0x20 and adv == 0):
                missing += 1
                continue
            line = glyph_line(cp, adv, ink, baseline)
            if line is None:
                bad.append(cp)
                continue
            lines.append(line)
            kept += 1
    write(out, lines, kept, bad, missing)


def sheet(font_path, out_png, cols=64, scale=2):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from cf2text import Font
    from PIL import Image
    f = Font(font_path)
    items = sorted(f.glyphs.items())
    rows = (len(items) + cols - 1) // cols
    cw = 17
    img = Image.new("L", (cols * cw, rows * 9), 255)
    px = img.load()
    for i, (ch, g) in enumerate(items):
        ox, oy = (i % cols) * cw + 8, (i // cols) * 9
        for y in range(8):
            for x in range(-8, 8):
                if 0 <= x < g.advance:
                    px[ox + x, oy + y] = 235
        for y in range(8):
            for c in range(16):
                if g.rows[y] >> (15 - c) & 1 and -8 <= g.left + c < 9:
                    px[ox + g.left + c, oy + y] = 0
    img.resize((img.width * scale, img.height * scale), Image.NEAREST).save(out_png)
    print("%s: %d glyphs" % (out_png, len(items)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src", nargs="?")
    ap.add_argument("out")
    ap.add_argument("--name", default="converted font")
    ap.add_argument("--baseline", type=int, default=6)
    ap.add_argument("--ranges", default="default")
    ap.add_argument("--mono", action="store_true", help="CF2 Mono 8 rule: advances 4 or 8 only")
    ap.add_argument("--ttf", help="a TrueType/OpenType font to rasterise (needs Pillow)")
    ap.add_argument("--size", type=int, default=8, help="--ttf: pixel size")
    ap.add_argument("--licence", default="see the font's own licence", help="the licence line written into the file")
    ap.add_argument("--sheet", action="store_true", help="src is a .hex8 font: draw it into out (PNG)")
    a = ap.parse_args()
    if a.sheet:
        sheet(a.src, a.out)
    elif a.ttf:
        convert_ttf(a.ttf, a.size, a.out, a.name, a.baseline, parse_ranges(a.ranges), a.licence)
    else:
        if not a.src:
            ap.error("a BDF font (or --ttf) is needed")
        lic = a.licence
        if a.mono and lic == "see the font's own licence":
            lic = "SIL Open Font License 1.1, see LICENSE in this directory."
        convert_bdf(a.src, a.out, a.name, a.baseline, parse_ranges(a.ranges), a.mono, lic)


if __name__ == "__main__":
    main()
