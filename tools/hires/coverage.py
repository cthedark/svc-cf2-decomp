#!/usr/bin/env python3
"""How many of the tiles seen on screen have hi-res art in a pack (docs/upscale.md, "Polish").

  tools/hires/coverage.py PACKDIR [PACKDIR ...] [--export DIR]

Counts the distinct non-uniform tiles of the screen samples (tools/hires/export.py's
loose.json) whose key has at least one listing in the pack (a position-keyed listing
counts: the tile has art somewhere), split by where export.py found them: in a whole
picture, only in an inventory item, or only loose (in no picture).
"""
import argparse
import json
from pathlib import Path

from hireslib import OUT, khex, tile_key


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("packs", nargs="+")
    ap.add_argument("--export", default=str(OUT / "export"))
    a = ap.parse_args()
    exp = Path(a.export)
    loose = json.loads((exp / "loose.json").read_text())["pairs"]
    whole, inv = set(), set()
    for pj in (exp / "pictures").glob("*/picture.json"):
        d = json.loads(pj.read_text())
        for l in d["layers"]:
            for c in l["cells"]:
                if c["edit"]:
                    (inv if d["kind"] == "inventory" else whole).add(c["key"])
    tiles = {}
    for p in loose:
        if not p["uniform"]:
            k = khex(tile_key(bytes.fromhex(p["tile"])))
            tiles[k] = "whole" if k in whole else "inventory" if k in inv else "loose"
    for pk in a.packs:
        doc = json.loads((Path(pk) / "pack.json").read_text())
        keys = {t["key"] for it in doc["items"] if it.get("hires") for t in it["tiles"]}
        out = {}
        for grp in ("whole", "inventory", "loose"):
            ks = [k for k, g in tiles.items() if g == grp]
            out[grp] = "%d of %d" % (sum(1 for k in ks if k in keys), len(ks))
        n = sum(1 for k in tiles if k in keys)
        print("%-40s tiles seen with art: %d of %d (%.1f%%)  %s" % (pk, n, len(tiles), 100.0 * n / len(tiles), out))


if __name__ == "__main__":
    main()
