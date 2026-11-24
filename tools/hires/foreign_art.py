#!/usr/bin/env python3
"""Cells of a picture drawn with another picture's art that uses colour indices the tile
itself never uses (docs/upscale.md, "Polish: dark specks"): art made in that other
picture's context, e.g. index 0 (a transparent hole) in a tile that is opaque everywhere.

  tools/hires/foreign_art.py PACKDIR [--ids ID,...] [--first] [--export DIR]

Each cell takes its art as tools/hires/sheets.py draws it: the picture's own item's
listing first, else the first listing in the pack (--first: always the first listing in
the pack, the selection a renderer makes when every item naming the key is active).
Prints the cells with foreign indices and the item their art came from; exit 1 if any.
"""
import argparse
import json
import sys
from collections import Counter
from pathlib import Path

import numpy as np

from hireslib import OUT, load_pictures, nearest, tile_px
from sheets import PackView


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--ids", default="inv.menu.main")
    ap.add_argument("--first", action="store_true")
    ap.add_argument("--export", default=str(OUT / "export"))
    a = ap.parse_args()
    pv = PackView(a.pack)
    doc = json.loads((Path(a.pack) / "pack.json").read_text())
    first = {}
    for it in doc["items"]:
        for t in it["tiles"]:
            if not t.get("cells"):
                first.setdefault(t["key"], it["id"])
    bad = Counter()
    for pic in load_pictures(Path(a.export) / "pictures", a.ids.split(",")):
        for lay in pic.layers:
            for c in lay["cells"]:
                own = None if a.first else pv.own.get((pic.id, c["key"]))
                got = own or pv.art.get(c["key"])
                if got is None:
                    continue
                art = got[0]
                if c["hflip"]:
                    art = art[:, ::-1]
                if c["vflip"]:
                    art = art[::-1]
                ob = nearest(tile_px(bytes.fromhex(c["tile"]), c["hflip"], c["vflip"]), pv.scale)
                new = set(np.unique(art).tolist()) - set(np.unique(ob).tolist())
                src = pic.id if own else first[c["key"]]
                if new and src != pic.id:   # a picture's own smoothing may bring in neighbours' indices
                    bad[(pic.id, src)] += 1
                    print("%s cell (%d, %d) key %s: indices %s from %s" % (pic.id, c["x"], c["y"], c["key"],
                                                                          sorted(new), src))
    print("cells with foreign indices:", sum(bad.values()), dict(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
