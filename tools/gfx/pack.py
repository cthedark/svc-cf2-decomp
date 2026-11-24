#!/usr/bin/env python3
"""Build an override pack (docs/text-graphics.md, "Override packs") from edited item PNGs.

  tools/gfx/pack.py --out PACKDIR [--name NAME] ITEMDIR [ITEMDIR ...]

Each ITEMDIR is what tools/gfx/export_text_graphics.py wrote for one item
(work/gfx/export/<id>/): template.json plus <layer>.png, edited by the author.
Optional: <layer>@<N>x.png, the same picture N times larger (N >= 2), copied into the
pack as the item's high-resolution art (loaded, not drawn yet).

Checks, per layer PNG: the size equals the template's; every pixel of an editable cell
is one of that cell's 4 palette colours (magenta 255,0,255 = colour 0, transparent);
locked cells (not from the item, or one colour all over) are unchanged; two cells
showing the same original tile were edited the same way. Edits to a shared cell are
allowed with a warning (the change also shows where the tile is used outside the item).

Writes PACKDIR/pack.json ("cf2-gfx/1"): per item the changed tiles {key, data} and the
keys of its unchanged editable tiles as "require", so the item is recognised only when
all of its original tiles are loaded. A changed tile gets "solo": true when its bytes
occur once in the ROM's graphics and it never shows outside the item (replaced as soon
as it is loaded), and "cells" (position-keyed: only in the item's own map cells) when the
item is made at run time or the tile also shows outside the item and its map cells are
known (gfxlib.tile_modes). Exit code 1 on any error (nothing is written).
"""
import argparse
import json
import shutil
import sys
from pathlib import Path

from PIL import Image

from gfxlib import decode_tile, encode_tile, rgb12, tile_modes

KEY = (255, 0, 255)


def tile_pixels(img, c):
    """Cell pixels -> 8x8 colour indices in the tile's own orientation, or an error string."""
    pal = [KEY] + [rgb12(v) for v in c["palette"][1:]]
    orig = decode_tile(bytes.fromhex(c["orig"]))
    if c["vflip"]:
        orig = orig[::-1]
    if c["hflip"]:
        orig = [r[::-1] for r in orig]
    px = img.load()
    out = [[0] * 8 for _ in range(8)]
    for y in range(8):
        for x in range(8):
            X, Y = c["x"] + x, c["y"] + y
            if not (0 <= X < img.width and 0 <= Y < img.height):
                out[y][x] = orig[y][x]
                continue
            rgb = px[X, Y][:3]
            idx = [i for i, p in enumerate(pal) if p == rgb]
            if not idx:
                return None, "pixel (%d, %d) colour %s is not in the cell's palette %s" % (X, Y, rgb, pal)
            out[y][x] = orig[y][x] if orig[y][x] in idx else idx[0]
    if c["hflip"]:
        out = [r[::-1] for r in out]
    if c["vflip"]:
        out = out[::-1]
    return out, None


def build_item(d, errors, warnings):
    tpl = json.loads((d / "template.json").read_text())
    tiles, require = {}, set()
    hires = None
    for layer in tpl["layers"]:
        png = d / ("%s.png" % layer)
        img = Image.open(png).convert("RGB")
        if img.size != (tpl["width"], tpl["height"]):
            errors.append("%s: size %dx%d, the template says %dx%d" % (png, img.width, img.height,
                                                                        tpl["width"], tpl["height"]))
            continue
        for c in tpl["cells"]:
            if c["layer"] != layer:
                continue
            px, err = tile_pixels(img, c)
            if err:
                if c["editable"]:
                    errors.append("%s cell (%d, %d): %s" % (png, c["x"], c["y"], err))
                else:
                    warnings.append("%s cell (%d, %d) is locked and was changed (ignored): %s" % (
                        png, c["x"], c["y"], err))
                continue
            new = encode_tile(px)
            changed = new.hex() != c["orig"]
            if not c["editable"]:
                if changed:
                    warnings.append("%s cell (%d, %d) is locked (%s) and was changed (ignored)" % (
                        png, c["x"], c["y"], "one colour all over" if c["rom"] else "not part of the item"))
                continue
            if changed and c["shared"]:
                warnings.append("%s cell (%d, %d): the tile also shows in %d place(s) outside the item" % (
                    png, c["x"], c["y"], c["shared"]))
            k = c["key"]
            if k in tiles and tiles[k] != new.hex():
                errors.append("%s cell (%d, %d): the same original tile is edited differently in another cell"
                              % (png, c["x"], c["y"]))
            if changed or k in tiles:
                tiles[k] = new.hex()
            else:
                require.add(k)
        for big in sorted(d.glob("%s@*x.png" % layer)):
            n = int(big.stem.split("@")[1][:-1])
            bi = Image.open(big)
            if n < 2 or bi.size != (n * tpl["width"], n * tpl["height"]):
                errors.append("%s: must be %dx%d (%d times %dx%d)" % (big, n * tpl["width"], n * tpl["height"], n,
                                                                       tpl["width"], tpl["height"]))
            else:
                hires = (n, big)
    require -= set(tiles)
    return tpl, tiles, sorted(require), hires


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--name", default="")
    ap.add_argument("items", nargs="+")
    a = ap.parse_args()
    errors, warnings, items = [], [], []
    for p in a.items:
        d = Path(p)
        if not (d / "template.json").exists():
            errors.append("%s: no template.json (run tools/gfx/export_text_graphics.py)" % d)
            continue
        tpl, tiles, require, hires = build_item(d, errors, warnings)
        if not tiles:
            warnings.append("%s: nothing changed; left out" % tpl["id"])
            continue
        modes = tile_modes(tpl)
        tl = []
        for k, v in sorted(tiles.items()):
            t = dict(key=k, data=v)
            md = modes.get(k, {})
            if md.get("solo"):
                t["solo"] = True
            if md.get("cells"):
                t["cells"] = [list(c) for c in md["cells"]]
            tl.append(t)
        it = dict(id=tpl["id"], tiles=tl, require=require)
        if hires:
            it["hires"] = dict(scale=hires[0], image="%s@%dx.png" % (tpl["id"], hires[0]))
            it["_src"] = str(hires[1])
        items.append(it)
    for w in warnings:
        print("warning:", w)
    for e in errors:
        print("error:", e)
    if errors:
        return 1
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for it in items:
        if "_src" in it:
            shutil.copyfile(it.pop("_src"), out / it["hires"]["image"])
    doc = {"format": "cf2-gfx/1", "name": a.name, "items": items}
    (out / "pack.json").write_text(json.dumps(doc, indent=1) + "\n")
    print("%s: %d items, %d tiles replaced" % (out / "pack.json", len(items), sum(len(i["tiles"]) for i in items)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
