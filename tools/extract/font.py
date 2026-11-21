#!/usr/bin/env python3
"""Render the game's 8x8 text font to labeled PNG sheets in work/font/.

Font (see docs/formats.md): descriptor at ROM 0x08D000, glyph data at ROM 0x08D00C
(CPU 0x28D00C), 0x2F0 glyphs of 16 bytes (NGPC 2bpp, background colour 1, ink colour 3).
Glyph N is drawn for text code N (one byte, 0x00-0xFF) or 0x100+xx (escape 0x01 xx, etc.).

Usage: tools/extract/font.py [--scale 4] [--charmap config/charmap.tbl]
Writes work/font/font_all.png (labeled with glyph numbers; when a charmap is given, the
Unicode transcription is printed under each glyph in a second sheet font_check.png).
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from romlib import WORK, decode_tile_2bpp, load_rom, u16, u32  # noqa: E402

FONT_DESC = 0x08D000
PAL = [(190, 210, 255), (255, 255, 255), (128, 128, 128), (0, 0, 0)]


def font_info(rom):
    """Return (data ROM offset, glyph count) from the descriptor at FONT_DESC."""
    data = u32(rom, FONT_DESC + 6) - 0x200000
    count = u16(rom, FONT_DESC + 10)
    return data, count


def glyph(rom, n):
    data, _ = font_info(rom)
    return decode_tile_2bpp(rom, data + 16 * n)


def load_charmap(path):
    """Read a 'HEX=char' table. Returns {code_int: text}. Code is the glyph number."""
    out = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        if k[0] in "/*":
            continue
        g = int(k, 16)   # '0113' -> glyph 0x113, '41' -> glyph 0x41
        if g >= 0x20:    # 00-1F are control codes in text, not glyph names
            out[g] = v
    return out


def sheet(rom, out, scale=4, charmap=None, start=0, count=None):
    from PIL import Image, ImageDraw, ImageFont
    data, total = font_info(rom)
    count = total - start if count is None else count
    cols = 16
    cell_w = 8 * scale + 8
    cell_h = 8 * scale + (22 if charmap is not None else 6)
    rows = (count + cols - 1) // cols
    img = Image.new("RGB", (48 + cols * cell_w, 20 + rows * cell_h), (255, 255, 255))
    d = ImageDraw.Draw(img)
    jfont = None
    if charmap is not None:
        for cand in ("/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc",
                     "/System/Library/Fonts/Hiragino Sans GB.ttc",
                     "/System/Library/Fonts/AppleSDGothicNeo.ttc"):
            if Path(cand).exists():
                jfont = ImageFont.truetype(cand, 14)
                break
    for c in range(cols):
        d.text((48 + c * cell_w + 10, 4), f"{c:X}", fill=(200, 0, 0))
    for i in range(count):
        n = start + i
        t = decode_tile_2bpp(rom, data + 16 * n)
        x0, y0 = 48 + (i % cols) * cell_w, 20 + (i // cols) * cell_h
        if i % cols == 0:
            d.text((2, y0 + 8), f"{n:03X}", fill=(200, 0, 0))
        for y in range(8):
            for x in range(8):
                d.rectangle([x0 + x * scale, y0 + y * scale,
                             x0 + x * scale + scale - 1, y0 + y * scale + scale - 1], fill=PAL[t[y][x]])
        if charmap is not None:
            ch = charmap.get(n)
            d.text((x0 + 4, y0 + 8 * scale + 2), ch if ch else "?", font=jfont,
                   fill=(0, 120, 0) if ch else (255, 0, 0))
    Path(out).parent.mkdir(parents=True, exist_ok=True)
    img.save(out)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scale", type=int, default=4)
    ap.add_argument("--charmap")
    ap.add_argument("--start", type=lambda s: int(s, 0), default=0)
    ap.add_argument("--count", type=lambda s: int(s, 0))
    ap.add_argument("--out")
    a = ap.parse_args()
    rom = load_rom()
    data, total = font_info(rom)
    print(f"font descriptor 0x{FONT_DESC:06X}: data 0x{data:06X} (cpu 0x{data + 0x200000:06X}), {total} glyphs")
    cm = load_charmap(a.charmap) if a.charmap else None
    name = "font_check.png" if cm is not None else "font_all.png"
    out = Path(a.out) if a.out else WORK / "font" / name
    print(sheet(rom, out, a.scale, cm, a.start, a.count))


if __name__ == "__main__":
    main()
