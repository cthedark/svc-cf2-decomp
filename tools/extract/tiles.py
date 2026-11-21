#!/usr/bin/env python3
"""Render ROM regions as NGPC 2bpp tiles (or 1bpp glyphs) to grayscale PNG sheets.

Usage:
  tools/extract/tiles.py START LEN [--cols N] [--scale S] [--bpp 2|1] [--out PATH]
      Render one region. Default output work/gfx/<START>_<LEN>.png.
  tools/extract/tiles.py --survey [--chunk 0x8000]
      Render every region listed in SURVEY below, split into chunk-sized sheets.
  tools/extract/tiles.py --cards
      Assemble both pictures of every card (work/gfx/cards_a.png, cards_b.png).
  tools/extract/tiles.py --palettes
      Colour swatches for the palette area 0x070A00-0x07D150.

Tile format (2bpp): 16 bytes, 8 rows of one little-endian 16-bit word, the leftmost
pixel in bits 15-14. Grayscale palette: 0 = white (transparent), 3 = black.
The ROM is read from rom/*.ngc; output goes to work/gfx/ (git-ignored).
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from romlib import GRAY, WORK, decode_tile_1bpp, decode_tile_2bpp, load_rom, render_tiles  # noqa: E402

# Regions of raw 16-byte-aligned 2bpp tiles (UI, logos, frames; see docs/formats.md).
# Card picture tiles (0x13494A-0x1F4E20) are packed at odd offsets; use --cards for them.
SURVEY = [
    (0x0A0000, 0x040000, "gfx_a"),
    (0x108000, 0x00C000, "gfx_108"),
]


def render(rom, start, length, out, cols=32, scale=2, bpp=2):
    step = 16 if bpp == 2 else 8
    dec = decode_tile_2bpp if bpp == 2 else decode_tile_1bpp
    tiles = [dec(rom, o) for o in range(start, min(start + length, len(rom)) - step + 1, step)]
    pal = GRAY if bpp == 2 else [GRAY[0], GRAY[3]]
    render_tiles(out, tiles, cols=cols, scale=scale, pal=pal)
    return len(tiles)


# ---- card pictures (docs/formats.md "Card pictures") ----
CARD_ART_DIR = 0x114000      # 425 u32 pointers, one per card number
CARD_ART_BANK = 0x110000     # base for the 16-bit offsets in the directory entries
CARD_MAP_SIZE = 298          # bytes per card tilemap record
# Each record row has 18 entries: 9 column pairs alternating picture A, B, A, B, ... A.
PIC_A_COLS = [0, 1, 4, 5, 8, 9, 12, 13, 16, 17]   # 10 tiles wide
PIC_B_COLS = [2, 3, 6, 7, 10, 11, 14, 15]         # 8 tiles wide


def card_art(rom, n):
    """Return (entries[8][18], tile data ROM offset, tile count) for card n."""
    from romlib import u16, u32
    e = u32(rom, CARD_ART_DIR + 4 * n) - 0x200000          # -> (u16 len=8, u16 off)
    rec = CARD_ART_BANK + u16(rom, e + 2)                   # 8-byte record
    tmap = (u32(rom, rec + 2) & 0xFFFFFF) - 0x200000         # 24-bit CPU pointer
    assert rom[tmap:tmap + 4] == b"\xdc\xc0\x09\x08", hex(tmap)
    ents = [[u16(rom, tmap + 4 + 2 * (18 * y + x)) for x in range(18)] for y in range(8)]
    words = u16(rom, tmap + 292)
    tiles = rom[tmap + 294] | rom[tmap + 295] << 8 | rom[tmap + 296] << 16
    return ents, tiles - 0x200000, words // 8


def render_card(rom, n, cols, scale=1):
    """Grayscale picture for one card using the given entry columns. Tile number t (1-based)
    is the 16-byte tile at data + 16*(t-1); t = 0 is left empty (colour 0)."""
    ents, data, count = card_art(rom, n)
    w = len(cols) * 8
    px = [[0] * w for _ in range(64)]
    for y in range(8):
        for i, c in enumerate(cols):
            t = ents[y][c]
            idx = (t & 0x1FF) - 1
            if idx < 0 or idx >= count:
                continue
            tile = decode_tile_2bpp(rom, data + 16 * idx)
            if t & 0x8000:
                tile = [r[::-1] for r in tile]
            if t & 0x4000:
                tile = tile[::-1]
            for yy in range(8):
                px[y * 8 + yy][i * 8:i * 8 + 8] = tile[yy]
    return px


def card_sheets(rom, out_dir, per_row=20):
    from romlib import write_png
    for name, cols in (("a", PIC_A_COLS), ("b", PIC_B_COLS)):
        pics = [render_card(rom, n, cols) for n in range(1, 425)]
        w, h = len(cols) * 8 + 2, 64 + 2
        rows = (len(pics) + per_row - 1) // per_row
        img = [bytearray([255, 0, 255]) * (w * per_row) for _ in range(h * rows)]
        for k, p in enumerate(pics):
            ox, oy = (k % per_row) * w, (k // per_row) * h
            for y, line in enumerate(p):
                row = img[oy + y]
                for x, v in enumerate(line):
                    row[(ox + x) * 3:(ox + x) * 3 + 3] = bytes(GRAY[v])
        out = out_dir / f"cards_{name}.png"
        write_png(out, w * per_row, h * rows, img)
        print(f"{out}: cards 1-424, {per_row} per row, picture {name}")


def palette_sheet(rom, start, end, out):
    """12-bit colours, 4 per palette (R bits 0-3, G 4-7, B 8-11), one palette per row segment."""
    from romlib import u16, write_png
    pals = [[u16(rom, o + 2 * i) for i in range(4)] for o in range(start, end, 8)]
    per_row, cw = 16, 6
    rows = (len(pals) + per_row - 1) // per_row
    W, H = per_row * (4 * cw + 2), rows * (cw + 2)
    img = [bytearray([255, 255, 255]) * W for _ in range(H)]
    for k, p in enumerate(pals):
        ox, oy = (k % per_row) * (4 * cw + 2), (k // per_row) * (cw + 2)
        for i, c in enumerate(p):
            rgb = bytes(((c >> s) & 15) * 17 for s in (0, 4, 8))
            for y in range(cw):
                for x in range(cw):
                    img[oy + y][(ox + i * cw + x) * 3:(ox + i * cw + x) * 3 + 3] = rgb
    write_png(out, W, H, img)
    print(f"{out}: {len(pals)} palettes from 0x{start:06X}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cards", action="store_true", help="render card pictures to work/gfx/cards_*.png")
    ap.add_argument("--palettes", action="store_true", help="render 0x070A00-0x07D150 as colour swatches")
    ap.add_argument("start", nargs="?")
    ap.add_argument("length", nargs="?")
    ap.add_argument("--cols", type=int, default=32)
    ap.add_argument("--scale", type=int, default=2)
    ap.add_argument("--bpp", type=int, default=2, choices=(1, 2))
    ap.add_argument("--out")
    ap.add_argument("--survey", action="store_true")
    ap.add_argument("--chunk", default="0x8000")
    a = ap.parse_args()
    rom = load_rom()
    if a.cards:
        card_sheets(rom, WORK / "gfx")
        return
    if a.palettes:
        palette_sheet(rom, 0x070A00, 0x07D150, WORK / "gfx" / "palettes_070A00.png")
        return
    if a.survey:
        chunk = int(a.chunk, 0)
        for start, length, name in SURVEY:
            for o in range(start, start + length, chunk):
                out = WORK / "gfx" / f"{name}_{o:06X}.png"
                n = render(rom, o, min(chunk, start + length - o), out, a.cols, a.scale)
                print(f"{out.relative_to(WORK.parent)}: {n} tiles")
        return
    if a.start is None or a.length is None:
        ap.error("give START and LENGTH, or one of --cards, --palettes, --survey")
    start, length = int(a.start, 0), int(a.length, 0)
    out = Path(a.out) if a.out else WORK / "gfx" / f"{start:06X}_{length:X}_{a.bpp}bpp.png"
    n = render(rom, start, length, out, a.cols, a.scale, a.bpp)
    print(f"{out}: {n} tiles")


if __name__ == "__main__":
    main()
