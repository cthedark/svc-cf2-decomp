#!/usr/bin/env python3
"""Export the game's non-card pictures in colour, and trace where a running screen's graphics
come from. Formats: docs/formats.md ("Graphics directories", "Palettes").

Usage:
  tools/extract/screens.py --backgrounds     story backgrounds, work/gfx/screens/bg_NN.png
  tools/extract/screens.py --pictures        two-layer pictures in the 0x090000 directory
                                             (portraits 48-70, faces 71-92, entry 30),
                                             work/gfx/screens/obj_NN.png + a contact sheet
  tools/extract/screens.py --objects         list the 0x090000 directory (kind, palettes)
  tools/extract/screens.py --provenance RAM.bin [RAM.bin ...]
      For an ngpc-run --dump-ram frame: the palette numbers in use (0x6452 list) with the
      table they come from, and the ROM ranges the loaded VRAM tiles were copied from.
  tools/extract/screens.py --all             backgrounds + pictures

Palettes: palette number p is 4 colours (u16 each, colour 0 unused) at ROM 0x070000 + 8p.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from romlib import WORK, decode_tile_2bpp, load_rom, u16, u32, write_png  # noqa: E402

PAL_BANK = 0x070000
GFX_DIR = 0x07F000          # 7 pointers to palette / index tables
CARD_PAL = 0x07F02C         # 425 u16: card n -> first palette (0x640 + 12n)
OBJ_PAL = 0x07F37E          # 93 u16: 0x090000 entry i -> first palette
BG_PAL = 0x07F438           # 17 u16: 0x104000 background i -> first palette
OBJ_DIR = 0x090000          # 93 u32 pointers
OBJ_BANK = 0x090000         # 16-bit record offsets in object entries are relative to this
BG_DIR = 0x104000           # 17 u32 pointers to 16-byte background records
BLACK = (0, 0, 0)
OUT = WORK / "gfx" / "screens"


def rgb12(c):
    return tuple(((c >> s) & 15) * 17 for s in (0, 4, 8))


class Pal:
    def __init__(self, rom):
        self.rom, self.cache = rom, {}

    def __call__(self, p):
        if p not in self.cache:
            self.cache[p] = [rgb12(u16(self.rom, PAL_BANK + 8 * p + 2 * i)) for i in range(4)]
        return self.cache[p]


def ptr24(rom, o):
    return (rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16) - 0x200000


def blit(img, rom, tile_off, e, x, y, pal_rgb, transparent0=True):
    tile = decode_tile_2bpp(rom, tile_off)
    if e & 0x8000:
        tile = [r[::-1] for r in tile]
    if e & 0x4000:
        tile = tile[::-1]
    for yy in range(8):
        for xx in range(8):
            v = tile[yy][xx]
            if v or not transparent0:
                img[y + yy][x + xx] = pal_rgb[v]


def save(path, img, scale=1):
    rows = [bytearray(b"".join(bytes(c) * scale for c in line)) for line in img for _ in range(scale)]
    write_png(path, len(img[0]) * scale, len(img) * scale, rows)


# ---------- story backgrounds (0x104000) ----------

def background(rom, i, pal):
    """Record: u32 map ptr, u32 tile ptr, u16 width, u16 height (tiles), u16 tile count,
    u16 background colour.
    Map entry e: tile = e & 0x1FF (0-based into the tile data), palette bits 9-12
    added to BG_PAL[i], bit 14 V flip, bit 15 H flip. Drawn on scroll plane 2."""
    rec = u32(rom, BG_DIR + 4 * i) - 0x200000
    m, t = u32(rom, rec) - 0x200000, u32(rom, rec + 4) - 0x200000
    w, h, count = u16(rom, rec + 8), u16(rom, rec + 10), u16(rom, rec + 12)
    p0 = u16(rom, BG_PAL + 2 * i)
    # +14: bits 0-11 = the K2GE background colour (0x83E0) shown through colour 0;
    # bits 12-15 unknown (3 or 4 seen).
    bgc = rgb12(u16(rom, rec + 14) & 0x0FFF)
    img = [[bgc] * (8 * w) for _ in range(8 * h)]
    # Maps wider than one screen (bg 16, 40x32) are stored as 20-column strips, one after
    # another, each strip row-major (likely: the only layout that gives a clean picture).
    order = [(x, y) for x0 in range(0, w, 20) for y in range(h) for x in range(x0, min(x0 + 20, w))]
    for k_ent, (x, y) in enumerate(order):
        e = u16(rom, m + 2 * k_ent)
        k = e & 0x1FF
        if k >= count:      # bg 16 uses tile numbers past its own set (overlays loaded elsewhere)
            continue
        blit(img, rom, t + 16 * k, e, 8 * x, 8 * y, pal(p0 + ((e >> 9) & 15)))
    return img, dict(rec=rec, map=m, tiles=t, w=w, h=h, count=count, pal=p0)


def export_backgrounds(rom):
    pal = Pal(rom)
    OUT.mkdir(parents=True, exist_ok=True)
    for i in range(17):
        img, info = background(rom, i, pal)
        out = OUT / f"bg_{i:02d}.png"
        save(out, img)
        print(f"{out.relative_to(WORK.parent)}: {info['w']}x{info['h']} tiles, map 0x{info['map']:06X}, "
              f"tiles 0x{info['tiles']:06X} ({info['count']}), palettes 0x{info['pal']:03X}+")


# ---------- two-layer pictures (card pictures, portraits, faces) ----------

def layer_columns(w):
    """Entry order of one row of a two-layer map (confirmed by routine 0x2021B9): for each
    column pair, 2 front-layer entries then 2 back-layer entries; an odd last column gives one
    front then one back entry. Returns (front entry indices, back entry indices)."""
    front, back, k = [], [], 0
    for _ in range(w // 2):
        front += [k, k + 1]
        back += [k + 2, k + 3]
        k += 4
    if w & 1:
        front.append(k)
        back.append(k + 1)
    return front, back


def two_layer(rom, tmap, p0, per_layer, pal):
    """Header {u8, u8, width, height}, 2*w*h u16 entries, trailer {u16 words, ptr24 tiles, u8}.
    Tile number t is 1-based into the tile data (0 = empty). Front layer palettes p0 + bits,
    back layer p0 + per_layer + bits. Colour 0 is transparent; BLACK shows through."""
    w, h = rom[tmap + 2], rom[tmap + 3]
    ent = tmap + 4
    trailer = ent + 4 * w * h
    tiles = ptr24(rom, trailer + 2)
    count = u16(rom, trailer) // 8
    front, back = layer_columns(w)
    img = [[BLACK] * (8 * w) for _ in range(8 * h)]
    for layer, cols, base in (("back", back, p0 + per_layer), ("front", front, p0)):
        for y in range(h):
            for x, c in enumerate(cols):
                e = u16(rom, ent + 2 * (2 * w * y + c))
                t = e & 0x1FF
                if t == 0 or t > count:
                    continue
                blit(img, rom, tiles + 16 * (t - 1), e, 8 * x, 8 * y, pal(base + ((e >> 9) & 15)))
    return img, dict(w=w, h=h, tiles=tiles, count=count, hdr=rom[tmap:tmap + 2].hex())


def obj_entry(rom, i):
    e = u32(rom, OBJ_DIR + 4 * i) - 0x200000
    return e, u16(rom, e)


def obj_picture(rom, i):
    """Kind-8 entries: {u16 8, u16 record offset}; record at OBJ_BANK + offset is
    {u16 0x0400, ptr24 tilemap, u8 1, u16 1} (same shape as the card picture records)."""
    e, kind = obj_entry(rom, i)
    if kind != 8:
        return None
    rec = OBJ_BANK + u16(rom, e + 2)
    return ptr24(rom, rec + 2)


def export_pictures(rom):
    pal = Pal(rom)
    OUT.mkdir(parents=True, exist_ok=True)
    firsts = struct.unpack_from("<94H", rom, OBJ_PAL)   # entry 93 = next table, used as an end marker
    pics = []
    for i in range(93):
        tmap = obj_picture(rom, i)
        if tmap is None:
            continue
        per_layer = (firsts[i + 1] - firsts[i]) // 2 if i + 1 < 93 else 6
        if i in (70, 92):           # last of each run; the next entry starts a different block
            per_layer = (firsts[i] - firsts[i - 1]) // 2
        img, info = two_layer(rom, tmap, firsts[i], per_layer, pal)
        out = OUT / f"obj_{i:02d}.png"
        save(out, img)
        pics.append(img)
        print(f"{out.relative_to(WORK.parent)}: {info['w']}x{info['h']} tiles, map 0x{tmap:06X} "
              f"(hdr {info['hdr']}), tiles 0x{info['tiles']:06X} ({info['count']}), "
              f"palettes 0x{firsts[i]:03X} + {per_layer} + {per_layer}")
    # contact sheet
    W = max(len(p[0]) for p in pics) + 4
    H = max(len(p) for p in pics) + 4
    per_row = 12
    rows = (len(pics) + per_row - 1) // per_row
    sheet = [[(64, 64, 64)] * (W * per_row) for _ in range(H * rows)]
    for k, p in enumerate(pics):
        ox, oy = (k % per_row) * W, (k // per_row) * H
        for y, line in enumerate(p):
            sheet[oy + y][ox:ox + len(line)] = line
    save(OUT / "pictures_sheet.png", sheet)
    print(f"{(OUT / 'pictures_sheet.png').relative_to(WORK.parent)}: {len(pics)} pictures")


def list_objects(rom):
    firsts = struct.unpack_from("<93H", rom, OBJ_PAL)
    for i in range(93):
        e, kind = obj_entry(rom, i)
        extra = ""
        if kind == 8:
            tmap = obj_picture(rom, i)
            extra = f"picture map 0x{tmap:06X} {rom[tmap + 2]}x{rom[tmap + 3]} tiles"
        print(f"{i:2} entry 0x{e:06X} kind {kind:2} first palette 0x{firsts[i]:03X} {extra}")


# ---------- provenance of a running screen ----------

def provenance(rom, path):
    ram = Path(path).read_bytes()

    def r(a, n):
        return ram[a - 0x4000:a - 0x4000 + n]
    card = {0x640 + 12 * n: f"card {n}" for n in range(425)}
    obj = {v: f"obj {i}" for i, v in enumerate(struct.unpack_from("<93H", rom, OBJ_PAL))}
    bg = {v: f"bg {i}" for i, v in enumerate(struct.unpack_from("<17H", rom, BG_PAL))}
    print(f"== {Path(path).name}")
    for name, a in (("sprite", 0x6452), ("plane1", 0x6472), ("plane2", 0x6492)):
        nums = struct.unpack_from("<16H", r(a, 32))
        tags = []
        for p in nums:
            src = card.get(p) or obj.get(p) or bg.get(p)
            tags.append(f"{p:03X}" + (f"({src})" if src else ""))
        print(f"  palettes {name}: " + " ".join(tags))
    # VRAM tiles -> ROM (exact 16-byte matches; blank tiles skipped)
    vram = r(0xA000, 0x2000)
    # Tiles were copied as runs of consecutive ROM tiles. A tile that matches the byte after
    # the previous run extends it; otherwise take the start that gives the longest run.
    tiles = [vram[16 * t:16 * t + 16] for t in range(512)]
    blank = [b.count(b[0]) == 16 for b in tiles]

    def run_len(t, o):
        n = 0
        while t + n < 512 and not blank[t + n] and rom[o + 16 * n:o + 16 * n + 16] == tiles[t + n]:
            n += 1
        return n
    runs, t = [], 0
    while t < 512:
        if blank[t]:
            t += 1
            continue
        best, o = (0, -1), rom.find(tiles[t])
        tries = 0
        while o >= 0 and tries < 64:
            n = run_len(t, o)
            if n > best[0]:
                best = (n, o)
            o, tries = rom.find(tiles[t], o + 1), tries + 1
        n, o = best
        if n == 0:
            runs.append((t, t, -1))
            t += 1
        else:
            runs.append((t, t + n - 1, o))
            t += n
    for t0, t1, o0 in runs:
        if o0 < 0:
            where = "not in ROM (drawn at run time, e.g. text)"
        else:
            where = f"ROM 0x{o0:06X}-0x{o0 + 16 * (t1 - t0 + 1) - 1:06X}"
            if t1 == t0:
                where += " (single tile; match may be a coincidence)"
        print(f"  VRAM tiles {t0:03X}-{t1:03X}: {where}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--backgrounds", action="store_true")
    ap.add_argument("--pictures", action="store_true")
    ap.add_argument("--objects", action="store_true")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--provenance", nargs="+", metavar="RAM")
    a = ap.parse_args()
    rom = load_rom()
    if a.backgrounds or a.all:
        export_backgrounds(rom)
    if a.pictures or a.all:
        export_pictures(rom)
    if a.objects:
        list_objects(rom)
    for p in a.provenance or []:
        provenance(rom, p)
    if not (a.backgrounds or a.pictures or a.objects or a.all or a.provenance):
        ap.print_help()


if __name__ == "__main__":
    main()
