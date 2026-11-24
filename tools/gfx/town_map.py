#!/usr/bin/env python3
"""Survey the town map (story background 16) for lettering: find where its tiles come
from, render the whole 40 x 32 map, and list what the game changes in it.
Evidence: docs/notes-gfx.md (2026-11-23, town map); format: docs/formats.md.

  tools/gfx/town_map.py [--scan DIR ...] [--every N] [--out DIR]

Background 16 is a 40 x 32 tile map stored as two 20-column strips. Its entries name
tiles 0-459, but its own tile set (record 16 of 0x104000) has 281 tiles. The game
loads that set at character slot 48 and other tile blobs after it, so an entry k >= 281
draws slot 48 + k, whatever another blob put there. This tool reads screen samples
(cf2-gfx-scan --scan / --dump-at) that show the town map (plane 2 holding the set at
slot 48), and for each tile number and each map cell records what the samples show:

  - per tile number k >= 281: the ROM offset of the tile in slot 48 + k
    (gfxlib.provenance), tallied over the samples;
  - per map cell: the plane-2 entries the game wrote there (it changes some cells as
    the story goes on, for example buildings that appear later).

Output (work/, git-ignored: it is the game's own art):
  OUT/town_tiles.json   {"extra": {k: [[rom, samples], ...]}, "cells": {"x,y": [[entry, samples], ...]},
                         "samples": [...]}
  OUT/map.png           the map as the ROM's entries draw it with the extra tiles resolved
                        (1x), OUT/map_x3.png with a cell grid and every 5th row/column
                        numbered
  OUT/map_game.png      the map as the samples show it (the most common entry per cell)
"""
import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

from PIL import Image, ImageDraw

from gfxlib import (BG_DIR, BG_PAL, WORK, RomIndex, Sample, decode_tile, load_rom, provenance,
                    rgb12, rom_palette, u16, u32)

BASE = 48          # character slot of tile 0 on the town map (confirmed from samples)
W, H = 40, 32


def bg16(rom):
    rec = u32(rom, BG_DIR + 4 * 16) - 0x200000
    m, t = u32(rom, rec) - 0x200000, u32(rom, rec + 4) - 0x200000
    count = u16(rom, rec + 12)
    ents = {}
    for x in range(W):
        for y in range(H):
            strip = x // 20
            ents[(x, y)] = u16(rom, m + 2 * (strip * 20 * H + y * 20 + x % 20))
    return m, t, count, ents


def is_town(s, own):
    """True when plane 2 shows the town map: most of its own set at slot BASE."""
    n = sum(1 for k in range(0, 281, 7) if s.char(BASE + k) == own[k])
    return n >= 36


def visible_cells(s):
    """Plane-2 map cells on screen as {(map x, map y): entry}."""
    sx, sy = s.vram[0x34], s.vram[0x35]
    out = {}
    for sy_px in range(0, 152, 8):
        for sx_px in range(0, 160, 8):
            mx, my = (sx_px + sx) // 8, (sy_px + sy) // 8
            if mx >= W or my >= H:
                continue
            tx, ty = mx % 32, my % 32
            a = 0x1800 + 2 * (32 * ty + tx)
            out[(mx, my)] = s.vram[a] | s.vram[a + 1] << 8
    return out


def render(rom, ents, tiles_of, pal0, grid=False, scale=1):
    img = Image.new("RGB", (8 * W, 8 * H), (255, 0, 255))
    px = img.load()
    for (x, y), e in ents.items():
        b = tiles_of(e & 0x1FF)
        if b is None:
            continue
        pal = rom_palette(rom, pal0 + ((e >> 9) & 15))
        t = decode_tile(b)
        if e & 0x4000:
            t = t[::-1]
        if e & 0x8000:
            t = [r[::-1] for r in t]
        for yy in range(8):
            for xx in range(8):
                if t[yy][xx]:
                    px[8 * x + xx, 8 * y + yy] = rgb12(pal[t[yy][xx]])
    if scale > 1:
        img = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
    if grid:
        d = ImageDraw.Draw(img)
        c = 8 * scale
        for x in range(W + 1):
            d.line([(x * c, 0), (x * c, img.height)], fill=(60, 60, 60) if x % 5 else (0, 160, 255))
        for y in range(H + 1):
            d.line([(0, y * c), (img.width, y * c)], fill=(60, 60, 60) if y % 5 else (0, 160, 255))
        for x in range(0, W, 5):
            d.text((x * c + 2, 1), str(x), fill=(255, 255, 0))
        for y in range(5, H, 5):
            d.text((1, y * c + 2), str(y), fill=(255, 255, 0))
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scan", nargs="*", default=[str(WORK / "gfx" / "scan")],
                    help="sample directories (searched for */s_*.bin and */d_*.bin)")
    ap.add_argument("--every", type=int, default=5, help="use every Nth town map sample for provenance")
    ap.add_argument("--out", default=str(WORK / "gfx" / "town"))
    a = ap.parse_args()
    rom = load_rom()
    m, t, count, ents = bg16(rom)
    own = [rom[t + 16 * k:t + 16 * k + 16] for k in range(count)]
    pal0 = u16(rom, BG_PAL + 2 * 16)
    paths = []
    for d in a.scan:
        paths += sorted(Path(d).glob("*/s_*.bin")) + sorted(Path(d).glob("*/d_*.bin")) + \
            sorted(Path(d).glob("s_*.bin"))
    rix = RomIndex(rom)
    extra = defaultdict(Counter)
    cells = defaultdict(Counter)
    shown = defaultdict(Counter)
    tile_bytes = defaultdict(Counter)
    used = []
    n_town = 0
    for p in paths:
        s = Sample.load(p)
        if not is_town(s, own):
            continue
        n_town += 1
        for c, e in visible_cells(s).items():
            cells[c][e] += 1
            shown[c][(bytes(s.char(e & 0x1FF)), tuple(s.hw_palette("p2", (e >> 9) & 15)), e & 0xC000)] += 1
        if (n_town - 1) % a.every:
            continue
        used.append(str(p))
        src, _ = provenance(s, rix)
        for k in range(count, 512 - BASE):
            o = src[BASE + k]
            extra[k][("0x%06X" % o) if o is not None else (
                "blank" if s.char(BASE + k).count(s.char(BASE + k)[0]) == 16 else "none")] += 1
            tile_bytes[k][bytes(s.char(BASE + k))] += 1
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    needed = sorted({e & 0x1FF for e in ents.values() if e & 0x1FF >= count})

    def resolved(k):
        if k < count:
            return own[k]
        if not tile_bytes.get(k):
            return None
        return tile_bytes[k].most_common(1)[0][0]
    render(rom, ents, resolved, pal0).save(out / "map.png")
    render(rom, ents, resolved, pal0, grid=True, scale=3).save(out / "map_x3.png")
    # The map as the samples show it: per cell the most common (tile bytes, colours);
    # map_game_alt_x3.png: the second most common where a cell showed more than one.
    for rank, name in ((0, "map_game_x3.png"), (1, "map_game_alt_x3.png")):
        game_image(shown, rank).save(out / name)
    (out / "town_tiles.json").write_text(json.dumps(doc_of(rom, t, m, count, pal0, n_town, used, extra, needed,
                                                           cells, ents), indent=1))
    print("town map samples %d (provenance from %d); extra tile numbers used by the map %d" % (
        n_town, len(used), len(needed)))
    for k in needed:
        print("  tile %3d -> %s" % (k, ", ".join("%s x%d" % (o, n) for o, n in extra[k].most_common(3)) or "never"))


def doc_of(rom, t, m, count, pal0, n_town, used, extra, needed, cells, ents):
    changed = {"%d,%d" % c: [["0x%04X" % e, n] for e, n in cnt.most_common()]
               for c, cnt in sorted(cells.items())
               if any(e != ents[c] + BASE for e in cnt)}
    return dict(format="cf2-town-survey/1", base_slot=BASE, own_tiles=count, tile_data="0x%06X" % t,
                map="0x%06X" % m, palette="0x%03X" % pal0, town_samples=n_town, provenance_samples=used,
                extra={str(k): [[o, n] for o, n in extra[k].most_common()] for k in needed},
                cells_changed=changed)


def game_image(shown, rank):
    img = Image.new("RGB", (8 * W, 8 * H), (255, 0, 255))
    px = img.load()
    for c, cnt in shown.items():
        mc = cnt.most_common(rank + 1)
        if len(mc) <= rank:
            if rank:
                for yy in range(8):
                    for xx in range(8):
                        px[8 * c[0] + xx, 8 * c[1] + yy] = (40, 40, 40)
            continue
        (b, cols, e), _ = mc[rank]
        tt = decode_tile(b)
        if e & 0x4000:
            tt = tt[::-1]
        if e & 0x8000:
            tt = [r[::-1] for r in tt]
        for yy in range(8):
            for xx in range(8):
                if tt[yy][xx]:
                    px[8 * c[0] + xx, 8 * c[1] + yy] = rgb12(cols[tt[yy][xx]])
    img = img.resize((img.width * 3, img.height * 3), Image.NEAREST)
    d = ImageDraw.Draw(img)
    for x in range(0, W, 5):
        d.text((x * 24 + 2, 1), str(x), fill=(255, 255, 0))
    for y in range(5, H, 5):
        d.text((1, y * 24 + 2), str(y), fill=(255, 255, 0))
    return img

if __name__ == "__main__":
    sys.exit(main())
