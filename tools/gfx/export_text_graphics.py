#!/usr/bin/env python3
"""Export each item of the text-graphics inventory (tools/gfx/text_graphics.json) as
PNGs a pack author edits, plus a template tools/gfx/pack.py reads back.
Guide: docs/text-graphics.md ("Making an override pack").

  tools/gfx/export_text_graphics.py [--only ID[,ID...]] [--scan DIR] [--out DIR]

Output (work/ by default, git-ignored, because it is the game's own art):
  work/gfx/export/<id>/<layer>.png       the item at native size, one PNG per layer it is
                                         drawn on (p1, p2, spr); magenta = colour 0
                                         (transparent); edit this one
  work/gfx/export/<id>/<layer>.x4.png    the same at 4x with the cell grid, for viewing
                                         (editable cells: green grid, locked: red)
  work/gfx/export/<id>/template.json     cells: position, key, palette, flips, editable
  work/gfx/export/index.png              all items at 2x with their ids

Items with "seen" need the screen sample: work/gfx/scan/<script>/s_<frame>.bin (from
tools/gfx/scan_all.sh) or d_<frame>.bin (cf2-gfx-scan --dump-at <frame>).

A cell is editable when its tile comes from the item's ROM range and is not one colour all
over (a one-colour tile is shared with everything else on screen). A cell whose tile also
shows outside the item on that screen is marked shared: a change there shows there too.
Plane cells of a screen sample or of the town map record their VRAM map cell ("vcell":
[plane 1|2, 32 * row + column]); "solo_ok" marks a tile whose bytes occur once in the
ROM's graphics (gfxlib.tile_modes and pack.py use both; docs/text-graphics.md, "Keying").
Items made at run time ("rect") are keyed by position ("position": true in the template).
"""
import argparse
import json
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

from gfxlib import (BG_DIR, BG_PAL, WORK, RomIndex, Sample, load_rom, provenance, rgb12, rom_palette,
                    text_forms, tile_key, u16, u32, decode_tile)

HERE = Path(__file__).resolve().parent
KEY = (255, 0, 255)                   # colour 0 in the PNGs
GREY = [0x0F0F, 0x0AAA, 0x0555, 0x0000]  # colours for items with no known palette (12-bit; 0 = key)
FONT = 0x08D00C


def hexs(v):
    return int(v, 16) if isinstance(v, str) else int(v)


def is_uniform(b):
    return b.count(b[0]) == len(b)


RIX = []


def rom_unique(rom, b16):
    """True when these 16 bytes occur exactly once in the ROM's graphics regions."""
    if not RIX:
        RIX.append(RomIndex(rom))
    return len(RIX[0].find(bytes(b16))) == 1


def cell(x, y, layer, b16, pal, hflip=False, vflip=False, editable=True, shared=0, src=None, vcell=None, rom=None):
    c = dict(x=x, y=y, layer=layer, key="%016x" % tile_key(b16), orig=bytes(b16).hex(), palette=pal,
             hflip=hflip, vflip=vflip, editable=editable and not is_uniform(bytes(b16)), shared=shared,
             rom=("0x%06X" % src) if src is not None else None)
    if vcell is not None:
        c["vcell"] = list(vcell)
    c["solo_ok"] = bool(c["editable"] and not shared and src is not None and rom is not None
                        and rom_unique(rom, b16))
    return c


def from_sample(item, scan, rom, rix):
    script, frame = item["seen"]
    path = None
    for pre in ("s_", "d_"):
        p = Path(scan) / script / ("%s%06d.bin" % (pre, frame))
        if p.exists():
            path = p
            break
    if not path:
        sys.exit("%s: no sample %s/s_%06d.bin; run tools/gfx/scan_all.sh or cf2-gfx-scan --input "
                 "tests/inputs/%s.txt --dump-at %d" % (item["id"], script, frame, script, frame))
    s = Sample.load(path)
    src, single = provenance(s, rix)
    pals = s.palette_numbers()
    allc = s.cells()
    if "rom" in item:
        lo, hi = hexs(item["rom"][0]), hexs(item["rom"][1])
        mine = [c for c in allc if src[c["slot"]] is not None and lo <= src[c["slot"]] < hi
                and c["layer"] in item.get("layers", ("p1", "p2", "spr"))]
    else:
        # Tiles the game makes at run time (not in the ROM): every cell of the layer in the rect.
        lo, hi = 0, 0
        x0, y0, w, h = item["rect"]
        mine = [c for c in allc if c["layer"] == item["layer"] and x0 <= c["x"] < x0 + w and y0 <= c["y"] < y0 + h]
    if not mine:
        sys.exit("%s: no cell of ROM 0x%06X-0x%06X on %s" % (item["id"], lo, hi, path))
    layers = sorted({c["layer"] for c in mine})
    x0 = min(c["x"] for c in mine)
    y0 = min(c["y"] for c in mine)
    x1 = max(c["x"] for c in mine) + 8
    y1 = max(c["y"] for c in mine) + 8
    if item.get("rect"):
        x0, y0, w, h = item["rect"]
        x1, y1 = x0 + w, y0 + h
    mine_ids = {id(c) for c in mine}
    uses = {}
    for c in allc:
        uses.setdefault(c["slot"], []).append(c)
    out = []
    for c in allc:
        if c["layer"] not in layers or not (x0 <= c["x"] < x1 and y0 <= c["y"] < y1):
            continue
        b = s.char(c["slot"])
        mineflag = id(c) in mine_ids
        outside = sum(1 for o in uses[c["slot"]] if id(o) not in mine_ids)
        same = sum(1 for t in range(512) if t != c["slot"] and s.char(t) == b
                   for o in uses.get(t, []) if id(o) not in mine_ids)
        p = pals[c["layer"]][c["pal"]]
        vc = [1 if c["layer"] == "p1" else 2, c["cell"]] if "cell" in c else None
        out.append(cell(c["x"] - x0, c["y"] - y0, c["layer"], b, rom_palette(rom, p), c["hflip"], c["vflip"],
                        editable=mineflag, shared=outside + same, src=src[c["slot"]], vcell=vc,
                        rom=rom if "rom" in item else None))
    return out, (x1 - x0, y1 - y0), dict(sample="%s/%s" % (script, path.name), box=[x0, y0, x1 - x0, y1 - y0],
                                       palettes=sorted({"%s:%03X" % (c["layer"], pals[c["layer"]][c["pal"]])
                                                        for c in mine}))


def from_bg(item, rom):
    i, (rx, ry, rw, rh) = item["bg"]
    rec = u32(rom, BG_DIR + 4 * i) - 0x200000
    m, t = u32(rom, rec) - 0x200000, u32(rom, rec + 4) - 0x200000
    w, count = u16(rom, rec + 8), u16(rom, rec + 12)
    p0 = u16(rom, BG_PAL + 2 * i)
    seen = {}
    for y in range(13):
        for x in range(min(w, 20)):
            e = u16(rom, m + 2 * (y * w + x)) if w <= 20 else None
            if e is not None:
                seen.setdefault(e & 0x1FF, []).append((x, y))
    out = []
    for y in range(ry, ry + rh):
        for x in range(rx, rx + rw):
            e = u16(rom, m + 2 * (y * w + x))
            k = e & 0x1FF
            if k >= count:
                continue
            b = rom[t + 16 * k:t + 16 * k + 16]
            outside = sum(1 for (ox, oy) in seen.get(k, []) if not (rx <= ox < rx + rw and ry <= oy < ry + rh))
            out.append(cell(8 * (x - rx), 8 * (y - ry), "p2", b, rom_palette(rom, p0 + ((e >> 9) & 15)),
                            bool(e & 0x8000), bool(e & 0x4000), shared=outside, src=t + 16 * k, rom=rom))
    return out, (8 * rw, 8 * rh), dict(background=i, cells=[rx, ry, rw, rh], tiles="0x%06X" % t,
                                       palette="0x%03X" % p0)


# Town map (background 16): tile numbers past its own 281 tiles draw character slots the
# game fills from other blobs (tools/gfx/town_map.py). Tiles 364-410 are the blob at
# 0x0AAA12 (the status bar's), the same on every town map sample; the other extra ranges
# change with what else is on screen and hold no lettering.
TOWN_EXTRA = [(364, 411, 0x0AAA12)]
TOWN_W, TOWN_H = 40, 32


def town_tile(rom, t, count, k):
    if k < count:
        return rom[t + 16 * k:t + 16 * k + 16], t + 16 * k
    for lo, hi, base in TOWN_EXTRA:
        if lo <= k < hi:
            o = base + 16 * (k - lo)
            return rom[o:o + 16], o
    return None, None


def from_town(item, rom):
    rx, ry, rw, rh = item["town"]
    rec = u32(rom, BG_DIR + 4 * 16) - 0x200000
    m, t = u32(rom, rec) - 0x200000, u32(rom, rec + 4) - 0x200000
    count = u16(rom, rec + 12)
    p0 = u16(rom, BG_PAL + 2 * 16)

    def ent(x, y):
        return u16(rom, m + 2 * ((x // 20) * 20 * TOWN_H + y * 20 + x % 20))
    seen = {}
    for y in range(TOWN_H):
        for x in range(TOWN_W):
            seen.setdefault(ent(x, y) & 0x1FF, []).append((x, y))
    out = []
    for y in range(ry, ry + rh):
        for x in range(rx, rx + rw):
            e = ent(x, y)
            k = e & 0x1FF
            b, src = town_tile(rom, t, count, k)
            if b is None:
                continue
            outside = sum(1 for (ox, oy) in seen[k] if not (rx <= ox < rx + rw and ry <= oy < ry + rh))
            # the game writes map column x into VRAM column x mod 32 (town_map.py: offset 0, 0)
            out.append(cell(8 * (x - rx), 8 * (y - ry), "p2", b, rom_palette(rom, p0 + ((e >> 9) & 15)),
                            bool(e & 0x8000), bool(e & 0x4000), shared=outside, src=src,
                            vcell=(2, 32 * y + x % 32), rom=rom))
    return out, (8 * rw, 8 * rh), dict(town=[rx, ry, rw, rh], palette="0x%03X" % p0)


def from_glyphs(item, rom):
    """Font glyphs. With "forms": "text", one row per glyph holding every colour form the
    text renderer draws it in (gfxlib.text_forms): the keys a pack must replace for a glyph
    the game draws itself (the "no BP" dash of the card lists); those cells are solo (a
    glyph form is that glyph wherever it is)."""
    out, y, wmax = [], 0, 0
    for row in item["glyphs"]:
        if item.get("forms") == "text":
            for g in row:
                fs = text_forms(rom[FONT + 16 * g:FONT + 16 * g + 16])
                for k, b in enumerate(fs):
                    c = cell(8 * k, y, "font", b, GREY, src=FONT + 16 * g)
                    c["solo_ok"] = c["editable"]
                    out.append(c)
                wmax = max(wmax, 8 * len(fs))
                y += 8
            continue
        for k, g in enumerate(row):
            out.append(cell(8 * k, y, "font", rom[FONT + 16 * g:FONT + 16 * g + 16], GREY, src=FONT + 16 * g))
        wmax = max(wmax, 8 * len(row))
        y += 8
    return out, (wmax, y), dict(glyphs=["0x%03X" % g for r in item["glyphs"] for g in r])


def from_tiles(item, rom):
    p, n, cols = hexs(item["tiles"][0]), item["tiles"][1], item["tiles"][2]
    pal = rom_palette(rom, hexs(item["palette"])) if "palette" in item else GREY
    layer = item.get("layer", "rom")
    out = [cell(8 * (k % cols), 8 * (k // cols), layer, rom[p + 16 * k:p + 16 * k + 16], pal, src=p + 16 * k,
                rom=rom) for k in range(n)]
    return out, (8 * cols, 8 * math.ceil(n / cols)), dict(tiles="0x%06X" % p, count=n)


def draw(cells, size, layer):
    img = Image.new("RGB", size, KEY)
    px = img.load()
    for c in cells:
        if c["layer"] != layer:
            continue
        t = decode_tile(bytes.fromhex(c["orig"]))
        if c["vflip"]:
            t = t[::-1]
        if c["hflip"]:
            t = [r[::-1] for r in t]
        for yy in range(8):
            for xx in range(8):
                v = t[yy][xx]
                X, Y = c["x"] + xx, c["y"] + yy
                if v and 0 <= X < size[0] and 0 <= Y < size[1]:
                    px[X, Y] = rgb12(c["palette"][v])
    return img


def preview(img, cells, layer):
    big = img.resize((img.width * 4, img.height * 4), Image.NEAREST)
    d = ImageDraw.Draw(big)
    for c in cells:
        if c["layer"] == layer:
            col = (0, 200, 0) if c["editable"] and not c["shared"] else (230, 160, 0) if c["editable"] else (200, 0, 0)
            d.rectangle([4 * c["x"], 4 * c["y"], 4 * c["x"] + 31, 4 * c["y"] + 31], outline=col)
    return big


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only")
    ap.add_argument("--scan", default=str(WORK / "gfx" / "scan"))
    ap.add_argument("--out", default=str(WORK / "gfx" / "export"))
    a = ap.parse_args()
    inv = json.loads((HERE / "text_graphics.json").read_text())
    only = set(a.only.split(",")) if a.only else None
    rom = load_rom()
    rix = None
    out = Path(a.out)
    shots = []
    for item in inv["items"]:
        if only and item["id"] not in only:
            continue
        if "seen" in item:
            rix = rix or RomIndex(rom)
            cells, size, where = from_sample(item, a.scan, rom, rix)
        elif "bg" in item:
            cells, size, where = from_bg(item, rom)
        elif "town" in item:
            cells, size, where = from_town(item, rom)
        elif "glyphs" in item:
            cells, size, where = from_glyphs(item, rom)
        else:
            cells, size, where = from_tiles(item, rom)
        d = out / item["id"]
        d.mkdir(parents=True, exist_ok=True)
        layers = sorted({c["layer"] for c in cells})
        for layer in layers:
            img = draw(cells, size, layer)
            img.save(d / ("%s.png" % layer))
            preview(img, cells, layer).save(d / ("%s.x4.png" % layer))
            shots.append((item["id"] + ":" + layer, img))
        tpl = dict(format="cf2-gfx-template/1", id=item["id"], what=item["what"], lang=item["lang"],
                   width=size[0], height=size[1], layers=layers, where=where, cells=cells)
        if "rect" in item:
            tpl["position"] = True
        (d / "template.json").write_text(json.dumps(tpl, indent=1))
        ed = sum(1 for c in cells if c["editable"])
        sh = sum(1 for c in cells if c["editable"] and c["shared"])
        print("%-26s %3dx%-3d %-9s cells %3d, editable %3d (shared %d)  %s" % (
            item["id"], size[0], size[1], ",".join(layers), len(cells), ed, sh,
            where.get("sample") or where.get("tiles") or where.get("background", "")))
    # index sheet
    if shots:
        colw, sc = 340, 2
        rows, x, y, rowh = [], 0, 0, 0
        place = []
        for name, img in shots:
            w, h = img.width * sc, img.height * sc + 14
            w, h = min(w, colw * 4), min(h, 600)
            if x + w > colw * 4:
                x, y, rowh = 0, y + rowh + 6, 0
            place.append((name, img, x, y))
            x += max(w, 120) + 8
            rowh = max(rowh, h)
        sheet = Image.new("RGB", (colw * 4, y + rowh + 6), (40, 40, 40))
        dr = ImageDraw.Draw(sheet)
        for name, img, x, y in place:
            dr.text((x, y), name, fill=(255, 255, 0))
            sheet.paste(img.resize((img.width * sc, img.height * sc), Image.NEAREST), (x, y + 12))
        sheet.save(out / ("index.png" if not only else "index_only.png"))


if __name__ == "__main__":
    main()
