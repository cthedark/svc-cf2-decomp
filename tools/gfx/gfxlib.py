"""Shared helpers for tools/gfx/: K2GE screen samples, tile provenance, palettes,
tile keys. Formats: docs/formats.md; inventory and packs: docs/text-graphics.md.

A sample is a 32 KiB dump of CPU 0x4000-0xBFFF (work RAM, then K2GE registers and
VRAM), as written by cf2-gfx-scan --scan / --dump-at and ngpc-run --dump-ram.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "extract"))
from romlib import WORK, load_rom, u16, u32  # noqa: E402,F401

PAL_BANK = 0x070000
OBJ_DIR = 0x090000
OBJ_PAL = 0x07F37E
BG_DIR = 0x104000
BG_PAL = 0x07F438
CARD_DIR = 0x114000

# Graphics regions searched for the source of a VRAM tile (ROM file offsets).
REGIONS = [
    (0x08D00C, 0x08FF0C, "font"),
    (0x090000, 0x0E0000, "ui"),
    (0x104000, 0x114000, "bg"),
    (0x13494A, 0x1F4E21, "card"),
]


def tile_key(b16):
    """FNV-1a 64 of a tile's 16 bytes, the key override packs use (src/gfx/pack.h)."""
    h = 0xCBF29CE484222325
    for x in b16:
        h ^= x
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def rgb12(c):
    return tuple(((c >> s) & 15) * 17 for s in (0, 4, 8))


def decode_tile(b16):
    """8 rows of 8 colour indices; pixel 0 = bits 15-14 of the little-endian row word."""
    out = []
    for r in range(8):
        w = b16[2 * r] | b16[2 * r + 1] << 8
        out.append([(w >> (14 - 2 * c)) & 3 for c in range(8)])
    return out


def encode_tile(px):
    b = bytearray()
    for r in range(8):
        w = 0
        for c in range(8):
            w |= (px[r][c] & 3) << (14 - 2 * c)
        b += bytes((w & 0xFF, w >> 8))
    return bytes(b)


def text_forms(b16):
    """The colour forms the text renderer can give a ROM font glyph: as is, and with
    every pixel's high bit mapped to ink, else paper, for paper/ink 0-3 (src/game/text.cpp
    recolour_row). One-colour forms are left out. Sorted, without repeats."""
    forms = {bytes(b16)}
    for paper in range(4):
        for ink in range(4):
            out = bytearray()
            for r in range(8):
                w = b16[2 * r] | b16[2 * r + 1] << 8
                o = 0
                for px in range(8):
                    sh = 14 - 2 * px
                    o |= ((ink if (w >> sh) & 2 else paper) & 3) << sh
                out += bytes((o & 0xFF, o >> 8))
            forms.add(bytes(out))
    return sorted(f for f in forms if f.count(f[0]) != 16)


def rom_palette(rom, p):
    """Palette number p: 4 colours (colour 0 unused by the game) at 0x070000 + 8p."""
    return [u16(rom, PAL_BANK + 8 * p + 2 * i) & 0x0FFF for i in range(4)]


def region_of(off):
    for lo, hi, name in REGIONS:
        if lo <= off < hi:
            return name
    return "other"


class RomIndex:
    """Exact 16-byte tile lookup over the graphics regions (all byte offsets)."""

    def __init__(self, rom, regions=REGIONS):
        self.rom = rom
        self.index = {}
        for lo, hi, _ in regions:
            for o in range(lo, hi - 15):
                b = rom[o:o + 16]
                if b.count(b[0]) == 16:
                    continue
                self.index.setdefault(b, []).append(o)

    def find(self, b16):
        return self.index.get(bytes(b16), [])


class Sample:
    def __init__(self, data, name="", frame=-1):
        assert len(data) >= 0x8000, "a sample is 32 KiB (CPU 0x4000-0xBFFF)"
        self.ram = data[:0x4000]
        self.vram = data[0x4000:0x8000]
        self.name, self.frame = name, frame

    @classmethod
    def load(cls, path):
        p = Path(path)
        fr = int("".join(ch for ch in p.stem if ch.isdigit()) or -1)
        return cls(p.read_bytes(), name=p.parent.name, frame=fr)

    def r(self, addr, n):
        return self.ram[addr - 0x4000:addr - 0x4000 + n]

    def v(self, off, n=1):
        return self.vram[off:off + n]

    def char(self, slot):
        return self.vram[0x2000 + 16 * slot:0x2000 + 16 * slot + 16]

    def color(self, off):
        return (self.vram[off] | self.vram[off + 1] << 8) & 0x0FFF

    def palette_numbers(self):
        """The game's palette number per hardware palette (RAM 0x6452/0x6472/0x6492)."""
        out = {}
        for name, a in (("spr", 0x6452), ("p1", 0x6472), ("p2", 0x6492)):
            out[name] = list(struct.unpack_from("<16H", self.r(a, 32)))
        return out

    def cells(self):
        """Visible cells: dicts {layer, x, y, slot, pal, hflip, vflip}. x, y = screen
        pixels of the cell's top-left (may be partly off screen). Layers: p1, p2, spr. Plane
        cells also carry `cell`, their VRAM map cell (32 * row + column)."""
        out = []
        for layer, base, sxo in (("p1", 0x1000, 0x32), ("p2", 0x1800, 0x34)):
            sx, sy = self.vram[sxo], self.vram[sxo + 1]
            for ty in range(32):
                for tx in range(32):
                    x = (tx * 8 - sx) % 256
                    y = (ty * 8 - sy) % 256
                    if x > 248:
                        x -= 256
                    if y > 248:
                        y -= 256
                    if x >= 160 or y >= 152 or x <= -8 or y <= -8:
                        continue
                    e = self.vram[base + 2 * (32 * ty + tx)] | self.vram[base + 2 * (32 * ty + tx) + 1] << 8
                    out.append(dict(layer=layer, x=x, y=y, slot=e & 0x1FF, pal=(e >> 9) & 15,
                                    hflip=bool(e & 0x8000), vflip=bool(e & 0x4000), cell=32 * ty + tx))
        cx = cy = 0
        for i in range(64):
            a = 0x800 + 4 * i
            d = self.vram[a] | self.vram[a + 1] << 8
            ox, oy = self.vram[a + 2], self.vram[a + 3]
            cx = (cx + ox) & 0xFF if d & 0x400 else (self.vram[0x20] + ox) & 0xFF
            cy = (cy + oy) & 0xFF if d & 0x200 else (self.vram[0x21] + oy) & 0xFF
            if (d >> 11) & 3 == 0:
                continue
            x, y = cx, cy
            if x > 248:
                x -= 256
            if y > 248:
                y -= 256
            if x >= 160 or y >= 152:
                continue
            out.append(dict(layer="spr", x=x, y=y, slot=d & 0x1FF, pal=self.vram[0xC00 + i] & 15,
                            hflip=bool(d & 0x8000), vflip=bool(d & 0x4000), prio=(d >> 11) & 3, index=i))
        return out

    def hw_palette(self, layer, pal):
        base = {"spr": 0x200, "p1": 0x280, "p2": 0x300}[layer]
        return [self.color(base + 8 * pal + 2 * c) for c in range(4)]


def provenance(sample, rix):
    """Per character slot: the ROM offset its tile was copied from, or None. Slots are
    matched as runs of consecutive ROM tiles (the way the game copies them); a slot that
    only matches on its own takes the first match (may be a coincidence: 'single')."""
    rom = rix.rom
    tiles = [sample.char(t) for t in range(512)]
    blank = [b.count(b[0]) == 16 for b in tiles]
    src = [None] * 512
    single = [False] * 512

    def run_len(t, o):
        n = 0
        while t + n < 512 and not blank[t + n] and rom[o + 16 * n:o + 16 * n + 16] == tiles[t + n]:
            n += 1
        return n
    t = 0
    while t < 512:
        if blank[t]:
            t += 1
            continue
        cands = rix.find(tiles[t])
        best = (0, None)
        for o in cands[:256]:
            n = run_len(t, o)
            if n > best[0]:
                best = (n, o)
        n, o = best
        if not n:
            t += 1
            continue
        for k in range(n):
            src[t + k] = o + 16 * k
            single[t + k] = n == 1
        t += n
    return src, single


def known_blobs(rom):
    """Tile blobs the ROM's own tables name: (start, tiles, what). Two-layer maps
    (cards 0x114000, kind-8 objects) give 1-based tile data; backgrounds give 0-based
    data; other object records give {ptr24, u16 count} pairs (likely; see
    docs/notes-gfx.md)."""
    out = []
    for i in range(17):
        rec = u32(rom, BG_DIR + 4 * i) - 0x200000
        out.append((u32(rom, rec + 4) - 0x200000, u16(rom, rec + 12), f"bg {i}"))
    for i in range(93):
        e = u32(rom, OBJ_DIR + 4 * i) - 0x200000
        if u16(rom, e) == 8:
            rec = OBJ_DIR + u16(rom, e + 2)
            tmap = (rom[rec + 2] | rom[rec + 3] << 8 | rom[rec + 4] << 16) - 0x200000
            w, h = rom[tmap + 2], rom[tmap + 3]
            tr = tmap + 4 + 4 * w * h
            out.append(((rom[tr + 2] | rom[tr + 3] << 8 | rom[tr + 4] << 16) - 0x200000, u16(rom, tr) // 8,
                        f"obj {i}"))
    return out


def tile_modes(tpl):
    """How an override pack keys each editable tile of an exported item (template.json):
    {key: {"cells": [[plane, cell], ...] or None, "solo": bool}}.
    cells (position-keyed): replaced only in the item's own plane map cells; for a tile
    the item makes at run time (no ROM proof of what it is) or one that also shows outside
    the item, when every cell of it has a known map cell. solo: replaced whenever loaded,
    active item or not (no loading lag); for a tile whose 16 bytes occur once in the ROM's
    graphics, from the item's own range and never shown outside it on the sample
    (docs/text-graphics.md, "Keying")."""
    cells = {}
    for c in tpl["cells"]:
        if c["editable"]:
            cells.setdefault(c["key"], []).append(c)
    out = {}
    for k, cs in cells.items():
        where = [c.get("vcell") for c in cs]
        pos = all(where) and (tpl.get("position") or any(c["shared"] for c in cs))
        out[k] = dict(cells=sorted({tuple(w) for w in where}) if pos else None,
                      solo=all(c.get("solo_ok") for c in cs))
    return out
