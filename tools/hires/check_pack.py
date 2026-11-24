#!/usr/bin/env python3
"""Check a cf2-gfx/2 hi-res pack against the format (docs/upscale.md, "Pack format
cf2-gfx/2") and the user's ROM.

  tools/hires/check_pack.py PACKDIR [--rom ROM] [--scale N]

Checks: format string; every item's image is a binary PGM whose values are all 0-3 and
whose size is a multiple of 8S; detail (if any) a P6 PPM of the same size; every tile's
`at` block lies inside the image; palette entries are 3 hex words of at most 12 bits;
`data` (if any) is 32 hex digits; a key listed twice in an item has no `data`; cells
are [1|2, 0-1023]; min_tiles is in range; one scale for the whole pack (and = --scale);
every key is the FNV-1a 64 of 16 bytes at some ROM offset (keys of tiles the game makes
at run time cannot be, and are reported, not failed, when their item is position-keyed,
i.e. every listing has cells). Exit 1 on any error.
"""
import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

import numpy as np

from hireslib import load_rom


def rom_keys(rom):
    """FNV-1a 64 of the 16 bytes at every ROM offset (vectorised)."""
    b = np.frombuffer(rom, dtype=np.uint8).astype(np.uint64)
    n = len(b) - 15
    h = np.full(n, 0xCBF29CE484222325, dtype=np.uint64)
    prime = np.uint64(0x100000001B3)
    with np.errstate(over="ignore"):
        for i in range(16):
            h ^= b[i:i + n]
            h *= prime
    return set(h.tolist())


def glyph_form_keys(rom):
    """Keys of the colour forms the text renderer gives the ROM font glyphs (gfxlib.text_forms):
    tiles the game makes at run time from ROM glyphs."""
    from gfxlib import text_forms, tile_key
    out = set()
    for g in range(0x2F0):
        o = 0x08D00C + 16 * g
        out.update(tile_key(f) for f in text_forms(rom[o:o + 16]))
    return out


def read_netpbm(path):
    data = path.read_bytes()
    toks, pos = [], 0
    while len(toks) < 4:
        m = re.compile(rb"\s*(#[^\n]*\n\s*)*(\S+)").match(data, pos)
        if not m:
            raise ValueError("bad header")
        toks.append(m.group(2))
        pos = m.end()
    magic, w, h, mx = toks[0], int(toks[1]), int(toks[2]), int(toks[3])
    pos += 1
    ch = {b"P5": 1, b"P6": 3}.get(magic)
    if ch is None or mx > 255:
        raise ValueError("not a binary 8-bit PGM/PPM (%r, maxval %d)" % (magic, mx))
    px = np.frombuffer(data, dtype=np.uint8, count=w * h * ch, offset=pos)
    return magic.decode(), w, h, mx, px.reshape(h, w, ch) if ch == 3 else px.reshape(h, w)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--rom")
    ap.add_argument("--scale", type=int)
    a = ap.parse_args()
    d = Path(a.pack)
    pj = d / "pack.json" if d.is_dir() else d
    d = pj.parent
    doc = json.loads(pj.read_text())
    errs, notes = [], Counter()
    if doc.get("format") != "cf2-gfx/2":
        errs.append("format is %r, not cf2-gfx/2" % doc.get("format"))
    rom = load_rom(a.rom)
    keys = rom_keys(rom)
    forms = glyph_form_keys(rom)
    scales = Counter()
    hexw = re.compile(r"^[0-9a-fA-F]{1,4}$")
    for it in doc.get("items", []):
        iid = it.get("id", "?")
        hi = it.get("hires")
        tiles = it.get("tiles") or []
        if not tiles:
            errs.append("%s: no tiles" % iid)
            continue
        img = None
        if hi:
            S = hi.get("scale")
            scales[S] += 1
            if not isinstance(S, int) or not 2 <= S <= 8:
                errs.append("%s: scale %r not 2-8" % (iid, S))
                continue
            try:
                mg, w, h, mx, img = read_netpbm(d / hi["image"])
                if mg != "P5":
                    errs.append("%s: image is %s, not P5" % (iid, mg))
                if w % (8 * S) or h % (8 * S):
                    errs.append("%s: image %dx%d not a multiple of %d" % (iid, w, h, 8 * S))
                if img.max() > 3:
                    errs.append("%s: image holds index %d > 3" % (iid, img.max()))
                notes["image_pixels"] += img.size
            except (OSError, ValueError, KeyError) as e:
                errs.append("%s: image: %s" % (iid, e))
                continue
            if "detail" in hi:
                try:
                    mg2, w2, h2, _, _ = read_netpbm(d / hi["detail"])
                    if mg2 != "P6" or (w2, h2) != (w, h):
                        errs.append("%s: detail %s %dx%d, image %dx%d" % (iid, mg2, w2, h2, w, h))
                    notes["items_with_detail"] += 1
                except (OSError, ValueError) as e:
                    errs.append("%s: detail: %s" % (iid, e))
            for pv in ([hi["palette"]] if "palette" in hi else []):
                if len(pv) != 3 or not all(hexw.match(x) and int(x, 16) < 0x1000 for x in pv):
                    errs.append("%s: bad item palette %r" % (iid, pv))
        seen = Counter(t.get("key") for t in tiles)
        pos_keyed = all(t.get("cells") for t in tiles)
        for i, t in enumerate(tiles):
            k = t.get("key", "")
            if not re.match(r"^[0-9a-f]{16}$", k):
                errs.append("%s: bad key %r" % (iid, k))
                continue
            if int(k, 16) not in keys:
                if int(k, 16) in forms:
                    notes["keys_glyph_forms"] += 1
                elif pos_keyed:
                    notes["keys_not_in_rom_position_keyed"] += 1
                else:
                    errs.append("%s: key %s is no 16-byte run of the ROM" % (iid, k))
            notes["listings"] += 1
            if "data" in t:
                if not re.match(r"^[0-9a-fA-F]{32}$", t["data"]):
                    errs.append("%s: bad data for %s" % (iid, k))
                if seen[k] > 1:
                    errs.append("%s: key %s listed %d times with data" % (iid, k, seen[k]))
            elif not hi:
                errs.append("%s: tile %s has neither data nor hires art" % (iid, k))
            for c in t.get("cells", []):
                if not (isinstance(c, list) and len(c) == 2 and c[0] in (1, 2) and 0 <= c[1] <= 1023):
                    errs.append("%s: bad cell %r" % (iid, c))
            if "palette" in t and (len(t["palette"]) != 3 or
                                   not all(hexw.match(x) and int(x, 16) < 0x1000 for x in t["palette"])):
                errs.append("%s: bad tile palette %r" % (iid, t["palette"]))
            if img is not None:
                S = hi["scale"]
                at = t.get("at", [i, 0])
                if not (0 <= at[0] and 0 <= at[1] and (at[0] + 1) * 8 * S <= img.shape[1]
                        and (at[1] + 1) * 8 * S <= img.shape[0]):
                    errs.append("%s: at %r outside the image" % (iid, at))
                elif "palette" in t and "detail" not in hi:
                    errs.append("%s: tile palette without detail" % iid)
        nk = len(seen)
        if "min_tiles" in it and not 1 <= it["min_tiles"] <= nk:
            errs.append("%s: min_tiles %r not 1..%d" % (iid, it["min_tiles"], nk))
        notes["items"] += 1
        notes["keys"] += nk
        notes["solo"] += sum(1 for t in tiles if t.get("solo"))
        notes["position_keyed_listings"] += sum(1 for t in tiles if t.get("cells"))
    if len(scales) > 1:
        errs.append("more than one scale in the pack: %s" % dict(scales))
    if a.scale and set(scales) - {a.scale}:
        errs.append("scale %s, expected %d" % (dict(scales), a.scale))
    for e in errs[:40]:
        print("error:", e)
    print("%s: %s; %d errors; scale %s" % (pj, dict(notes), len(errs), sorted(scales)))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
