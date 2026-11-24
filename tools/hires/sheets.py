#!/usr/bin/env python3
"""Before/after sheets of pictures drawn from a cf2-gfx/2 pack, without the game
(docs/upscale.md, "Asset pipeline").

  tools/hires/sheets.py --out PNG --ids ID,ID,... [--export DIR] [--detail] [--first] PACKDIR [PACKDIR ...]

For each picture ID (tools/hires/export.py ids, e.g. card.001 story_bg.01 portrait.48
inv.menu.main) one row: the native picture scaled by nearest, then the picture as each
pack draws it. Every cell takes the picture's own item's art for its key (what the
renderer draws while that item is active; a position-keyed one for the cell's own map
cell when the picture knows it, `vcell`), else the first non-position-keyed listing over
the pack's items in order, flipped by the
cell's flips and coloured with the cell's palette (with --detail: the RGB detail where
its palette equals the cell's). A cell with no art is drawn by nearest (the renderer
would use its filter) and counted. Prints per pack and picture: cells with art, without
art, and pixels that differ from the nearest-scaled native picture.
"""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from hireslib import OUT, TRANSPARENT, colour_image, composed, load_pictures, nearest, rgb_of, rgba_image, tile_px
from hireslib import read_image


class PackView:
    def __init__(self, d):
        d = Path(d)
        self.dir = d
        doc = json.loads((d / "pack.json").read_text())
        self.scale = None
        self.art = {}       # key -> first listing over the pack
        self.own = {}       # (item id, key) -> that item's first listing
        self.cells = {}     # (item id, key, (plane, cell)) -> that item's position-keyed listing
        for it in doc["items"]:
            hi = it.get("hires")
            if not hi:
                continue
            S = hi["scale"]
            self.scale = S
            img = read_image(d / hi["image"])[4]
            det = read_image(d / hi["detail"])[4] if "detail" in hi else None
            for i, t in enumerate(it["tiles"]):
                cx, cy = t.get("at", [i, 0])
                bs = 8 * S
                a = img[cy * bs:(cy + 1) * bs, cx * bs:(cx + 1) * bs]
                dd = det[cy * bs:(cy + 1) * bs, cx * bs:(cx + 1) * bs] if det is not None and "palette" in t else None
                v = (a, dd, tuple(int(x, 16) for x in t.get("palette", hi.get("palette", []))))
                if t.get("cells"):
                    for pc in t["cells"]:
                        self.cells.setdefault((it["id"], t["key"], tuple(pc)), v)
                    continue
                self.own.setdefault((it["id"], t["key"]), v)
                self.art.setdefault(t["key"], v)


def draw(pic, pv, use_detail, a_own_only=False, first=False):
    S = pv.scale
    imgs, stats = {}, dict(art=0, none=0)
    for lay in pic.layers:
        im = np.zeros((pic.height * S, pic.width * S, 4), dtype=np.uint8)
        for c in lay["cells"]:
            if first:
                got = pv.art.get(c["key"])
            else:
                got = (pv.cells.get((pic.id, c["key"], tuple(c["vcell"]))) if c.get("vcell") else None) or \
                    pv.own.get((pic.id, c["key"])) or (None if a_own_only else pv.art.get(c["key"]))
            if got is None:
                a = nearest(tile_px(bytes.fromhex(c["tile"])), S)
                det = None
                stats["none"] += 1
            else:
                a, det, dpal = got
                if not (use_detail and det is not None and tuple(v & 0xFFF for v in c["colors"][1:]) == dpal):
                    det = None
                stats["art"] += 1
            # stored unflipped; apply the cell's flips
            if c["hflip"]:
                a = a[:, ::-1]
                det = det[:, ::-1] if det is not None else None
            if c["vflip"]:
                a = a[::-1]
                det = det[::-1] if det is not None else None
            cols = np.array([TRANSPARENT] + [v & 0x0FFF for v in c["colors"][1:]], dtype=np.int32)
            rgb = rgb_of(cols[a]) if det is None else det
            x, y = c["x"] * S, c["y"] * S
            h, w = min(8 * S, im.shape[0] - y), min(8 * S, im.shape[1] - x)
            if h <= 0 or w <= 0:
                continue
            m = a[:h, :w] != 0
            sub = im[y:y + h, x:x + w]
            sub[m, :3] = rgb[:h, :w][m]
            sub[m, 3] = 255
        imgs[lay["name"]] = Image.fromarray(im, "RGBA")
    return composed(pic, imgs, S), stats


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--export", default=str(OUT / "export"))
    ap.add_argument("--detail", action="store_true")
    ap.add_argument("--first", action="store_true",
                    help="every cell takes the first non-position-keyed listing in the pack (what the "
                         "renderer draws when that listing's item is active and no cell-keyed art applies)")
    ap.add_argument("--max-width", type=int, default=0, help="crop wide pictures to this many native pixels")
    ap.add_argument("--ids", required=True, help="picture ids, comma-separated")
    ap.add_argument("packs", nargs="+")
    a = ap.parse_args()
    packs, ids = a.packs, a.ids.split(",")
    pvs = [PackView(p) for p in packs]
    S = max(pv.scale for pv in pvs)
    pics = {p.id: p for p in load_pictures(Path(a.export) / "pictures", ids)}
    rows = []
    for pid in ids:
        pic = pics[pid]
        native = composed(pic).convert("RGB")
        cells = [native.resize((pic.width * S, pic.height * S), Image.NEAREST)]
        labels = ["native x%d (nearest)" % S]
        for pv in pvs:
            im, stv = draw(pic, pv, a.detail, first=a.first)
            im = im.convert("RGB")
            if pv.scale != S:
                im = im.resize((pic.width * S, pic.height * S), Image.NEAREST)
            diff = int((np.asarray(im) != np.asarray(cells[0])).any(axis=2).sum())
            print("%-28s %-20s art %4d cells, none %3d, pixels differing from nearest %d" % (
                pid, pv.dir.name, stv["art"], stv["none"], diff))
            cells.append(im)
            labels.append("%s (%d cells w/o art)" % (pv.dir.name, stv["none"]))
        if a.max_width:
            cells = [c.crop((0, 0, min(c.width, a.max_width * S), c.height)) for c in cells]
        rows.append((pid, cells, labels))
    W = max(sum(c.width + 8 for c in cs) for _, cs, _ in rows) + 8
    H = sum(max(c.height for c in cs) + 24 for _, cs, _ in rows) + 8
    sheet = Image.new("RGB", (W, H), (40, 40, 40))
    d = ImageDraw.Draw(sheet)
    y = 4
    for pid, cs, labels in rows:
        x = 4
        for c, lab in zip(cs, labels):
            d.text((x, y), "%s: %s" % (pid, lab), fill=(255, 255, 0))
            sheet.paste(c, (x, y + 14))
            x += c.width + 8
        y += max(c.height for c in cs) + 24
    Path(a.out).parent.mkdir(parents=True, exist_ok=True)
    sheet.save(a.out)
    print(a.out)


if __name__ == "__main__":
    main()
