#!/usr/bin/env python3
"""Export what needs hi-res art from the user's ROM (docs/upscale.md, "Asset pipeline", step 1).

  tools/hires/export.py [--out DIR] [--scan DIR] [--no-scan] [--jobs N]

Writes (default work/hires/export/, git-ignored: the game's own art):
  pictures/<id>/picture.json + <layer>.png   whole pictures with palettes and cell layout
      card.NNN        424 card pictures, layers front (plane 1) and back (plane 2)
      story_bg.NN     17 story backgrounds (plane 2); 16 is the 40 x 32 town map
      portrait.NN     23 standing portraits (objects 48-70): front = sprites, back = plane 1
      face.NN         22 faces (objects 71-92), front plane 1, back plane 2
      card_back       the card back (object 30)
      inv.<id>        every item of tools/gfx/text_graphics.json (as
                      tools/gfx/export_text_graphics.py exports it; cells it does not own
                      are kept with edit = false)
  loose.json          every (tile, palette number) pair on screen in the screen samples
                      (tools/gfx/scan_all.sh -> work/gfx/scan/), with the pictures it
                      belongs to
  loose_NN.png        the pairs as 8 x 8 tiles at 2x, 64 per row (key-colour background)
  placements.json     where each picture was seen in plane map cells (for cells keys)
  summary.json/.txt   counts and coverage
"""
import argparse
import json
import multiprocessing as mp
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
from PIL import Image

from hireslib import (BG_DIR, BG_PAL, OBJ_PAL, OUT, Picture, WORK, is_uniform, khex, load_rom, rgb12,
                      rom_palette, tile_key, u16, u32)

import tiles as T                       # tools/extract
import screens as S                     # tools/extract
import export_text_graphics as ETG      # tools/gfx
from gfxlib import RomIndex, Sample, provenance  # noqa: F401


def pal_colors(rom, p):
    return rom_palette(rom, p)


# ---------------------------------------------------------------- whole pictures

def card_picture(rom, n):
    ents, data, count = T.card_art(rom, n)
    first = u16(rom, T.CARD_PAL_TABLE + 2 * n)
    pic = Picture("card.%03d" % n, "card", 72, 64, card=n, tiles_rom="0x%06X" % data, tile_count=count,
                  first_palette="0x%03X" % first, background=0x000)
    for name, plane, cols, base in (("front", "p1", T.PIC_A_COLS, first), ("back", "p2", T.PIC_B_COLS, first + 6)):
        lay = pic.layer(name, plane)
        for y in range(8):
            for x, col in enumerate(cols):
                e = ents[y][col]
                t = (e & 0x1FF) - 1
                if t < 0 or t >= count:
                    continue
                b = rom[data + 16 * t:data + 16 * t + 16]
                p = base + ((e >> 9) & 15)
                lay["cells"].append(Picture.cell(8 * x, 8 * y, b, p, pal_colors(rom, p), e & 0x8000, e & 0x4000,
                                                 rom="0x%06X" % (data + 16 * t)))
    return pic


def object_pictures(rom):
    firsts = struct.unpack_from("<94H", rom, OBJ_PAL)
    out = []
    for i in range(93):
        tmap = S.obj_picture(rom, i)
        if tmap is None:
            continue
        per_layer = (firsts[i + 1] - firsts[i]) // 2 if i + 1 < 93 else 6
        if i in (70, 92):
            per_layer = (firsts[i] - firsts[i - 1]) // 2
        w, h = rom[tmap + 2], rom[tmap + 3]
        ent = tmap + 4
        trailer = ent + 4 * w * h
        data = S.ptr24(rom, trailer + 2)
        count = u16(rom, trailer) // 8
        front, back = S.layer_columns(w)
        if 48 <= i <= 70:
            pid, kind, planes = "portrait.%02d" % i, "portrait", ("spr", "p1")
        elif 71 <= i <= 92:
            pid, kind, planes = "face.%02d" % i, "face", ("p1", "p2")
        else:
            pid, kind, planes = "card_back" if i == 30 else "object.%02d" % i, "object", ("p1", "p2")
        pic = Picture(pid, kind, 8 * w, 8 * h, object=i, map="0x%06X" % tmap, tiles_rom="0x%06X" % data,
                      tile_count=count, first_palette="0x%03X" % firsts[i], palettes_per_layer=per_layer,
                      background=0x000)
        for name, plane, cols, base in (("front", planes[0], front, firsts[i]),
                                        ("back", planes[1], back, firsts[i] + per_layer)):
            lay = pic.layer(name, plane)
            for y in range(h):
                for x, c in enumerate(cols):
                    e = u16(rom, ent + 2 * (2 * w * y + c))
                    t = e & 0x1FF
                    if t == 0 or t > count:
                        continue
                    o = data + 16 * (t - 1)
                    p = base + ((e >> 9) & 15)
                    lay["cells"].append(Picture.cell(8 * x, 8 * y, rom[o:o + 16], p, pal_colors(rom, p),
                                                     e & 0x8000, e & 0x4000, rom="0x%06X" % o))
        out.append(pic)
    return out


def background_pictures(rom):
    out = []
    recs = {}
    for i in range(17):
        rec = u32(rom, BG_DIR + 4 * i) - 0x200000
        m, t = u32(rom, rec) - 0x200000, u32(rom, rec + 4) - 0x200000
        w, h, count = u16(rom, rec + 8), u16(rom, rec + 10), u16(rom, rec + 12)
        p0 = u16(rom, BG_PAL + 2 * i)
        bgc = u16(rom, rec + 14) & 0x0FFF
        meta = dict(background_index=i, record="0x%06X" % rec, map="0x%06X" % m, tiles_rom="0x%06X" % t,
                    tile_count=count, first_palette="0x%03X" % p0, background=bgc)
        if rec in recs:
            meta["same_record_as"] = "story_bg.%02d" % recs[rec]
        recs.setdefault(rec, i)
        pic = Picture("story_bg.%02d" % i, "background", 8 * w, 8 * h, **meta)
        lay = pic.layer("bg", "p2")
        order = [(x, y) for x0 in range(0, w, 20) for y in range(h) for x in range(x0, min(x0 + 20, w))]
        unresolved = Counter()
        for k_ent, (x, y) in enumerate(order):
            e = u16(rom, m + 2 * k_ent)
            k = e & 0x1FF
            if k < count:
                o = t + 16 * k
            else:
                o = None
                for lo, hi, base in ETG.TOWN_EXTRA:
                    if lo <= k < hi:
                        o = base + 16 * (k - lo)
                if o is None:
                    unresolved[k] += 1
                    continue
            p = p0 + ((e >> 9) & 15)
            extra = dict(rom="0x%06X" % o)
            if i == 16:
                extra["vcell"] = [2, 32 * y + x % 32]    # as tools/gfx/export_text_graphics.py from_town
            lay["cells"].append(Picture.cell(8 * x, 8 * y, rom[o:o + 16], p, pal_colors(rom, p), e & 0x8000,
                                             e & 0x4000, **extra))
        if unresolved:
            pic.meta["unresolved_tiles"] = dict(cells=sum(unresolved.values()), numbers=len(unresolved),
                                                note="tile numbers past the set that the game fills from other "
                                                     "blobs depending on the screen (tools/gfx/town_map.py)")
        out.append(pic)
    return out


def inventory_pictures(rom, scan):
    inv = json.loads((Path(ETG.HERE) / "text_graphics.json").read_text())
    rix = None
    out, missing = [], []
    for item in inv["items"]:
        try:
            if "seen" in item:
                rix = rix or RomIndex(rom)
                cells, size, where = ETG.from_sample(item, scan, rom, rix)
            elif "bg" in item:
                cells, size, where = ETG.from_bg(item, rom)
            elif "town" in item:
                cells, size, where = ETG.from_town(item, rom)
            elif "glyphs" in item:
                cells, size, where = ETG.from_glyphs(item, rom)
            else:
                cells, size, where = ETG.from_tiles(item, rom)
        except SystemExit as e:
            missing.append(dict(id=item["id"], why=str(e)))
            continue
        pic = Picture("inv." + item["id"], "inventory", size[0], size[1], item=item["id"], lang=item["lang"],
                      what=item["what"], where=where, position_keyed=bool(item.get("rect")), background=None)
        for layer in sorted({c["layer"] for c in cells}):
            lay = pic.layer(layer, layer if layer in ("p1", "p2", "spr") else None)
            for c in cells:
                if c["layer"] != layer:
                    continue
                extra = {}
                if c.get("vcell"):
                    extra["vcell"] = c["vcell"]
                if c.get("rom"):
                    extra["rom"] = c["rom"]
                if c.get("shared"):
                    extra["shared"] = c["shared"]
                lay["cells"].append(Picture.cell(c["x"], c["y"], bytes.fromhex(c["orig"]), None, c["palette"],
                                                 c["hflip"], c["vflip"], edit=c["editable"], **extra))
        out.append(pic)
    return out, missing


# ---------------------------------------------------------------- screen samples

KEYIDX = {}     # key -> [(pic id, layer name, plane, cx, cy, pal)] for owned, non-uniform cells


def build_key_index(pics):
    idx = defaultdict(list)
    for p in pics:
        for lay in p.layers:
            if lay["plane"] not in ("p1", "p2"):
                continue
            for c in lay["cells"]:
                if c["edit"]:
                    idx[c["key"]].append((p.id, lay["name"], lay["plane"], c["x"] // 8, c["y"] // 8, c["pal"]))
    return idx


def scan_one(path):
    s = Sample.load(path)
    pals = s.palette_numbers()
    pairs = {}
    votes = Counter()
    for c in s.cells():
        b = bytes(s.char(c["slot"]))
        pn = pals[c["layer"]][c["pal"]]
        live = tuple(s.hw_palette(c["layer"], c["pal"]))
        k = (b.hex(), pn)
        e = pairs.get(k)
        if e is None:
            pairs[k] = e = [set(), set()]
        e[0].add(c["layer"])
        e[1].add(live)
        if c["layer"] in ("p1", "p2") and not is_uniform(b):
            for pid, lname, plane, cx, cy, ppal in KEYIDX.get(khex(tile_key(b)), ()):
                if ppal is not None and ppal != pn:
                    continue
                ty, tx = divmod(c["cell"], 32)
                votes[(pid, lname, c["layer"], (ty - cy) % 32, (tx - cx) % 32)] += 1
    return s.name, s.frame, {k: (sorted(v[0]), sorted(v[1])) for k, v in pairs.items()}, dict(votes)


def scan_samples(scan, pics, jobs):
    global KEYIDX
    KEYIDX = build_key_index(pics)
    files = sorted(Path(scan).glob("*/[sd]_*.bin"))
    ctx = mp.get_context("fork")
    with ctx.Pool(jobs) as pool:
        results = pool.map(scan_one, files, chunksize=16)
    return files, results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(OUT / "export"))
    ap.add_argument("--scan", default=str(WORK / "gfx" / "scan"))
    ap.add_argument("--no-scan", action="store_true")
    ap.add_argument("--jobs", type=int, default=max(1, mp.cpu_count() - 2))
    a = ap.parse_args()
    rom = load_rom()
    out = Path(a.out)
    pdir = out / "pictures"
    pdir.mkdir(parents=True, exist_ok=True)

    pics = [card_picture(rom, n) for n in range(1, 425)]
    pics += background_pictures(rom)
    pics += object_pictures(rom)
    inv, missing = inventory_pictures(rom, a.scan)
    pics += inv
    for p in pics:
        p.save(pdir)
    kinds = Counter(p.kind for p in pics)
    print("pictures:", dict(kinds), "inventory items not exported:", len(missing))

    summary = dict(pictures=dict(kinds), inventory_missing=missing)
    whole = [p for p in pics if p.kind != "inventory"]
    whole_keys = {c["key"] for p in whole for l in p.layers for c in l["cells"] if c["edit"]}
    inv_keys = {c["key"] for p in inv for l in p.layers for c in l["cells"] if c["edit"]}
    summary["picture_cells"] = sum(len(l["cells"]) for p in pics for l in p.layers)
    summary["picture_keys_whole"] = len(whole_keys)
    summary["picture_keys_inventory"] = len(inv_keys)
    summary["picture_keys_inventory_not_in_whole"] = len(inv_keys - whole_keys)
    # keys of whole pictures owned by several pictures
    owners = defaultdict(set)
    for p in whole:
        for l in p.layers:
            for c in l["cells"]:
                if c["edit"]:
                    owners[c["key"]].add(p.id)
    summary["picture_keys_shared_by_pictures"] = sum(1 for v in owners.values() if len(v) > 1)

    if not a.no_scan:
        files, results = scan_samples(a.scan, pics, a.jobs)
        pairs = {}
        place = defaultdict(lambda: dict(samples=0, first=None))
        # picture layer sizes, for accepting a placement
        size = {(p.id, l["name"]): len({c["key"] for c in l["cells"] if c["edit"]}) for p in pics for l in p.layers}
        for name, frame, pr, votes in results:
            for k, (layers, lives) in pr.items():
                e = pairs.get(k)
                if e is None:
                    pairs[k] = e = dict(samples=0, first=[name, frame], layers=set(), live=set())
                e["samples"] += 1
                e["layers"].update(layers)
                e["live"].update(lives)
            for (pid, lname, plane, oy, ox), n in votes.items():
                need = max(2, (size[(pid, lname)] + 1) // 2)
                if n >= need:
                    pl = place[(pid, lname, plane, oy * 32 + ox)]
                    pl["samples"] += 1
                    pl["first"] = pl["first"] or [name, frame]
        # link pairs to pictures
        by_kp = defaultdict(set)
        for p in pics:
            for l in p.layers:
                for c in l["cells"]:
                    by_kp[(c["key"], c["pal"])].add(p.id)
                    by_kp[(c["key"], None)].add(p.id)
        loose = []
        for (th, pn), e in sorted(pairs.items(), key=lambda kv: (-kv[1]["samples"], kv[0])):
            b = bytes.fromhex(th)
            k = khex(tile_key(b))
            same_pal = sorted(by_kp.get((k, pn), ()))
            any_pal = sorted(by_kp.get((k, None), ()))
            loose.append(dict(key=k, tile=th, pal=pn, colors=rom_palette(rom, pn) if pn < 0x1A2C else None,
                              uniform=is_uniform(b), layers=sorted(e["layers"]), samples=e["samples"],
                              first=e["first"], live_variants=len(e["live"]),
                              pictures=same_pal[:8], pictures_other_palette=[x for x in any_pal if x not in same_pal][:8],
                              whole=any(not x.startswith("inv.") for x in same_pal),
                              inventory=any(x.startswith("inv.") for x in any_pal)))
        (out / "loose.json").write_text(json.dumps(dict(format="cf2-hires-loose/1", samples=len(files),
                                                        pairs=loose), separators=(",", ":")))
        plist = [dict(picture=pid, layer=lname, plane=plane, origin=org, samples=v["samples"], first=v["first"])
                 for (pid, lname, plane, org), v in sorted(place.items())]
        (out / "placements.json").write_text(json.dumps(dict(format="cf2-hires-placements/1", placements=plist),
                                                        indent=0))
        # coverage
        nonu = [p for p in loose if not p["uniform"]]
        tiles_seen = {p["tile"] for p in nonu}
        tiles_whole = {p["tile"] for p in nonu if khex(tile_key(bytes.fromhex(p["tile"]))) in whole_keys}
        tiles_inv = {p["tile"] for p in nonu if khex(tile_key(bytes.fromhex(p["tile"]))) in inv_keys} - tiles_whole
        cov = dict(samples=len(files), pairs=len(loose), pairs_uniform=len(loose) - len(nonu),
                   pairs_nonuniform=len(nonu),
                   pairs_in_whole_picture_same_palette=sum(1 for p in nonu if p["whole"]),
                   pairs_in_any_picture_any_palette=sum(1 for p in nonu if p["pictures"] or p["pictures_other_palette"]),
                   tiles_seen=len(tiles_seen), tiles_in_whole_picture=len(tiles_whole),
                   tiles_only_in_inventory=len(tiles_inv),
                   tiles_only_loose=len(tiles_seen) - len(tiles_whole) - len(tiles_inv),
                   whole_picture_keys_seen=len({khex(tile_key(bytes.fromhex(t))) for t in tiles_whole}),
                   placements=len(plist), pictures_placed=len({p["picture"] for p in plist}),
                   cards_seen=len({p["picture"] for p in plist if p["picture"].startswith("card.")}))
        summary["coverage"] = cov
        print("coverage:", json.dumps(cov))
        sheets(out, loose)
    (out / "summary.json").write_text(json.dumps(summary, indent=1))
    txt = ["%s: %s" % (k, v) for k, v in summary.items() if k != "inventory_missing"]
    txt += ["inventory item not exported: %s (%s)" % (m["id"], m["why"][:120]) for m in missing]
    (out / "summary.txt").write_text("\n".join(txt) + "\n")
    print("\n".join(txt))


def sheets(out, loose, per_row=64, rows=48):
    """Loose pairs as tiles (2x), non-uniform first, most-seen first."""
    order = [p for p in loose if not p["uniform"]]
    per = per_row * rows
    for k in range(0, len(order), per):
        img = np.zeros((rows * 18, per_row * 18, 3), dtype=np.uint8)
        img[:] = (48, 48, 48)
        for j, p in enumerate(order[k:k + per]):
            t = np.array(T.decode_tile_2bpp(bytes.fromhex(p["tile"]), 0), dtype=np.uint8)
            cols = p["colors"] or [0, 0xAAA, 0x555, 0x000]
            pal = np.array([(255, 0, 255)] + [rgb12(c) for c in cols[1:]], dtype=np.uint8)
            tile = np.repeat(np.repeat(pal[t], 2, 0), 2, 1)
            y, x = (j // per_row) * 18 + 1, (j % per_row) * 18 + 1
            img[y:y + 16, x:x + 16] = tile
        Image.fromarray(img).save(out / ("loose_%02d.png" % (k // per)))


if __name__ == "__main__":
    main()
