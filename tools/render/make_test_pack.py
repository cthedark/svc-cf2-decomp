#!/usr/bin/env python3
"""A tiny cf2-gfx/2 test pack with our own procedural art (docs/upscale.md).

  tools/render/make_test_pack.py DUMP.bin OUT_DIR [--scale 4]
      [--picture PLANE,X,Y,W,H] [--sprite-slots S,S,...]

DUMP.bin is a cf2-gfx-shot --dump-at file (work RAM then K2GE VRAM, 32 KiB). The
pack holds:
  - "test.picture": one whole picture drawn across map cells (plane, column X..X+W-1,
    row Y..Y+H-1): concentric rings and stripes in colour indices 1-3, position-keyed
    to those cells, with RGB detail art (a smooth gradient) authored for each cell's
    live palette in the dump, so detail shows while the palette is unchanged;
  - "test.sprites": a solo hi-res diamond for each listed sprite tile slot (indexed
    only).
Only tile keys (hashes) come from the dump; every pixel of the art is generated here.
Write OUT_DIR under work/ (packs are never committed).
"""
import argparse
import json
import math
from pathlib import Path


def fnv(b):
    h = 0xCBF29CE484222325
    for x in b:
        h = ((h ^ x) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def pgm(path, w, h, px):
    path.write_bytes(b"P5\n%d %d\n3\n" % (w, h) + bytes(px))


def ppm(path, w, h, px):
    path.write_bytes(b"P6\n%d %d\n255\n" % (w, h) + bytes(px))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dump")
    ap.add_argument("out")
    ap.add_argument("--scale", type=int, default=4)
    ap.add_argument("--picture", default="1,1,2,7,8")
    ap.add_argument("--sprite-slots", default="")
    a = ap.parse_args()
    v = Path(a.dump).read_bytes()[0x4000:0x8000]
    S = a.scale
    ts = 8 * S
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    items = []

    plane, X, Y, W, H = (int(t) for t in a.picture.split(","))
    base = 0x1000 if plane == 1 else 0x1800
    pal_base = 0x280 if plane == 1 else 0x300
    iw, ih = W * ts, H * ts
    idx = bytearray(iw * ih)
    rgb = bytearray(iw * ih * 3)
    cx, cy = iw / 2, ih / 2
    for y in range(ih):
        for x in range(iw):
            r = math.hypot(x - cx, y - cy) / (min(iw, ih) / 2)
            ring = int(r * 6) % 3
            stripe = ((x + y) // (2 * S)) % 2
            idx[y * iw + x] = 1 + ring if r < 1 else 1 + stripe
            t = min(1.0, r)
            rgb[(y * iw + x) * 3:(y * iw + x) * 3 + 3] = bytes(
                (int(255 * (1 - t)), int(120 + 100 * math.sin(x / iw * math.pi)), int(255 * t)))
    tiles = []
    for row in range(H):
        for col in range(W):
            cell = (Y + row) * 32 + (X + col)
            e = v[base + 2 * cell] | v[base + 2 * cell + 1] << 8
            slot = e & 0x1FF
            code = (e >> 9) & 15
            key = fnv(v[0x2000 + slot * 16:0x2000 + slot * 16 + 16])
            pal = []
            for i in (1, 2, 3):
                o = pal_base + code * 8 + i * 2
                pal.append("%x" % ((v[o] | v[o + 1] << 8) & 0xFFF))
            tiles.append({"key": "%016x" % key, "at": [col, row], "cells": [[plane, cell]],
                          "palette": pal, "solo": True})
    pgm(out / "picture.pgm", iw, ih, idx)
    ppm(out / "picture.ppm", iw, ih, rgb)
    items.append({"id": "test.picture", "hires": {"scale": S, "image": "picture.pgm", "detail": "picture.ppm"},
                  "tiles": tiles})

    slots = [int(s, 0) for s in a.sprite_slots.split(",") if s]
    if slots:
        sw = ts * len(slots)
        px = bytearray(sw * ts)
        for k in range(len(slots)):
            for y in range(ts):
                for x in range(ts):
                    d = abs(x - ts / 2 + 0.5) + abs(y - ts / 2 + 0.5)
                    px[y * sw + k * ts + x] = 0 if d > ts / 2 - 1 else 3 if d > ts / 2 - 1 - S else 2 if d > ts / 4 else 1
        pgm(out / "sprites.pgm", sw, ts, px)
        stiles, seen = [], set()
        for k, s in enumerate(slots):
            key = fnv(v[0x2000 + s * 16:0x2000 + s * 16 + 16])
            if key in seen:
                continue
            seen.add(key)
            stiles.append({"key": "%016x" % key, "at": [k, 0], "solo": True})
        items.append({"id": "test.sprites", "hires": {"scale": S, "image": "sprites.pgm"}, "tiles": stiles})

    (out / "pack.json").write_text(json.dumps({"format": "cf2-gfx/2", "name": "renderer test pack (own art)",
                                               "items": items}, indent=1))
    print("%s: %d items, %d tiles" % (out / "pack.json", len(items), sum(len(i["tiles"]) for i in items)))


if __name__ == "__main__":
    main()
