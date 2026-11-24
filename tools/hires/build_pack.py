#!/usr/bin/env python3
"""Convert upscaled pictures back into a cf2-gfx/2 hi-res pack (docs/upscale.md, "Asset
pipeline", step 3; pack format: "Pack format cf2-gfx/2").

  tools/hires/build_pack.py UPDIR [UPDIR...] [--out PACKDIR] [--name NAME] [--dither]
                            [--detail auto|always|never] [--no-inventory] [--export DIR]
                            [--image-format png|netpbm]

UPDIR is what tools/hires/upscale.py wrote (work/hires/up/<name>/); several (e.g. the
pictures and the screens of tools/hires/export_screens.py) make one pack, whole pictures
first, then inventory items, then screens. Default output
work/hires/packs/<name>/ (pack.json, one image per item, detail art, stats.json). Images
are 2-bit greyscale PNG (indices 0-3) and RGB PNG detail (`<id>.d.png`) by default, or
PGM/PPM with --image-format netpbm.

Per picture layer and per cell (tile):
  1. Crop the cell's 8N x 8N block of the upscaled layer.
  2. Quantize it to the cell's palette: each pixel takes the nearest (redmean-weighted
     RGB) of the key colour (index 0, transparent) and the colours of the indices this
     palette is used with in the layer (only the tile's own indices and 0 when other
     pictures share its key: their palettes give other indices other colours). Ordered
     4x4 Bayer dithering between the two nearest with --dither
     (off by default). An alpha channel from the upscaler (alpha < 128) also means 0.
  3. Un-flip it into the tile's own orientation (the renderer applies the map's flips).
  4. Keep the RGB block as detail art with the cell's colours 1-3 as its palette
     (--detail auto: only when the RGB holds colours the indices cannot show).
A key shared by several pictures gets one art for all of them: the consensus of every
art its cells got in any owner (pixels where all agree, else the nearest upscale of the
tile), so one picture's context is never drawn into another's (index-0 holes); a cell
whose art differs from it is position-keyed where its map cells are known.
Cells of one key that come out the same share one listing. A key that comes out
differently in different cells of a picture (context: the neighbours differ) gets one
listing per variant keyed by plane map cells, for the places the picture was seen
(export placements.json), followed by a fallback listing: the variants' consensus (their
art where they all agree, else the nearest upscale of the tile); a variant with no known
cells is dropped (counted in stats). One-colour tiles and the
cells a picture does not own are left to the renderer's filter. Keys already listed by
an earlier picture with the same art are not repeated; whole pictures come first, then
inventory items for the keys only they have, then screens (export_screens.py). A tile is
"solo" (art drawn whenever it is loaded; every listing of the key) when only one picture
has its key; items otherwise turn on when 60% of their keys are loaded (min_tiles).

External upscalers (--silhouette scalex, the default): index 0 follows our Scale2x/3x of
the layer instead of the upscaler's blend with the key colour, and detail pixels nearer
the key colour than their index's colour take that colour (no key-colour fringes).

The pack is checked with tools/hires/check_pack.py at the end.
"""
import argparse
import json
import math
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
from PIL import Image

from hireslib import (OUT, TRANSPARENT, colour_image, load_pictures, nearest, quantize_tile, rgb_of, scalex, tile_px,
                      unflip, weighted_dist2,
                      write_index_png, write_pgm,
                      write_ppm, write_rgb_png)

HERE = Path(__file__).resolve().parent
COLS = 16       # tiles per row in an item's image


def phex(colors):
    return ["%03x" % (c & 0x0FFF) for c in colors[1:4]]


def placements(export):
    p = Path(export) / "placements.json"
    out = defaultdict(list)
    if p.exists():
        for e in json.loads(p.read_text())["placements"]:
            out[(e["picture"], e["layer"])].append((1 if e["plane"] == "p1" else 2, e["origin"]))
    return out


def cell_of(origin, cx, cy):
    oy, ox = divmod(origin, 32)
    return 32 * ((oy + cy) % 32) + (ox + cx) % 32


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("updir", nargs="+", help="upscaled pictures (several: one pack of all, same scale)")
    ap.add_argument("--out")
    ap.add_argument("--name")
    ap.add_argument("--dither", action="store_true")
    ap.add_argument("--detail", choices=("auto", "always", "never"), default="auto")
    ap.add_argument("--no-inventory", action="store_true")
    ap.add_argument("--export", default=str(OUT / "export"))
    ap.add_argument("--min-frac", type=float, default=0.6)
    ap.add_argument("--silhouette", choices=("scalex", "upscaler"), default="scalex",
                    help="external upscalers: where index 0 (transparent) goes: our Scale2x/3x of the "
                         "layer's silhouette (default) or wherever the output is nearest the key colour")
    ap.add_argument("--image-format", choices=("png", "netpbm"), default="png",
                    help="art files: PNG (2-bit grey index, RGB detail; default) or PGM/PPM")
    a = ap.parse_args()
    ups = [Path(u) for u in a.updir]
    mans = [json.loads((u / "manifest.json").read_text()) for u in ups]
    man = mans[0]
    S = man["scale"]
    if any(m["scale"] != S for m in mans):
        sys.exit("the upscaled directories have different scales")
    name = a.name or ups[0].name
    out = Path(a.out) if a.out else OUT / "packs" / name
    out.mkdir(parents=True, exist_ok=True)
    pics, where_up = [], {}      # picture -> (its updir, its manifest)
    for u, m in zip(ups, mans):
        for p in load_pictures(m["source"]):
            if p.id in m["pictures"] and p.id not in where_up:
                pics.append(p)
                where_up[p.id] = (u, m)
    if a.no_inventory:
        pics = [p for p in pics if p.kind != "inventory"]
    pics.sort(key=lambda p: ({"inventory": 1, "screen": 2}.get(p.kind, 0), p.id))
    place = placements(a.export)

    # which pictures own each key (for solo)
    owners = defaultdict(set)
    for p in pics:
        for l in p.layers:
            for c in l["cells"]:
                if c["edit"]:
                    owners[c["key"]].add(p.id)

    st = Counter()
    err_sum = err_n = 0.0
    err_hist = Counter()
    per_kind = defaultdict(lambda: Counter())
    listed = {}          # key -> art bytes of the listing already in the pack (first wins)
    items = []
    allvars = {}         # picture -> its cells' art variants (first pass)
    shared_arts = defaultdict(set)   # key owned by several pictures -> every art it got

    def consensus(arts, tile_hex):
        """Art where all `arts` agree, the nearest upscale of the tile elsewhere."""
        st_ = np.stack([np.frombuffer(x, np.uint8) for x in arts])
        agree = (st_ == st_[0]).all(axis=0)
        base = nearest(tile_px(bytes.fromhex(tile_hex)), S).ravel()
        return np.where(agree, st_[0], base).astype(np.uint8).tobytes(), int((~agree).sum())

    for p in pics:
        up, pman = where_up[p.id]
        ent = pman["pictures"][p.id]
        key = tuple(ent.get("key", (255, 0, 255)))
        variants = defaultdict(list)     # key -> [(art bytes, detail bytes or None, pal hex, cell info)]
        for l in p.layers:
            img = Image.open(up / p.id / ("%s.png" % l["name"])).convert("RGBA")
            arr = np.asarray(img)
            if arr.shape[:2] != (p.height * S, p.width * S):
                sys.exit("%s/%s: upscaled size %s is not %d x the picture" % (p.id, l["name"], arr.shape, S))
            rgb = arr[..., :3].astype(np.int32)
            alpha = arr[..., 3] >= 128
            has_alpha = not alpha.all()
            # External upscalers blend thin lines next to colour 0 with the key colour, so
            # quantizing can turn a 1-pixel border transparent (the mini card back's white
            # rim with xbr). By default transparency follows our own Scale2x/3x of the
            # layer (the scalex pack's silhouette); colours still come from the upscaler.
            smask = None
            if pman.get("method") == "external" and a.silhouette == "scalex":
                smask = scalex(colour_image(p, l), S) != TRANSPARENT
            # which cell shows each pixel (sprites of an inventory item may overlap)
            owner = np.full((p.height, p.width), -1, dtype=np.int32)
            for ci, c in enumerate(l["cells"]):
                t = tile_px(bytes.fromhex(c["tile"]), c["hflip"], c["vflip"])
                x0, y0 = c["x"], c["y"]
                h, w = min(8, p.height - y0), min(8, p.width - x0)
                if h > 0 and w > 0:
                    sub = owner[y0:y0 + h, x0:x0 + w]
                    sub[t[:h, :w] != 0] = ci
            owner = nearest(owner, S)
            # indices each palette is used with in this layer
            used = defaultdict(set)
            for c in l["cells"]:
                used[tuple(c["colors"])].update(int(v) for v in np.unique(tile_px(bytes.fromhex(c["tile"]))))
            for ci, c in enumerate(l["cells"]):
                if not c["edit"]:
                    st["cells_not_owned_or_one_colour"] += 1
                    continue
                x, y = c["x"] * S, c["y"] * S
                bs = 8 * S
                if c["x"] + 8 > p.width or c["y"] + 8 > p.height:
                    st["cells_clipped"] += 1
                    continue
                blk = rgb[y:y + bs, x:x + bs]
                al = alpha[y:y + bs, x:x + bs] if has_alpha else None
                ob = nearest(tile_px(bytes.fromhex(c["tile"]), c["hflip"], c["vflip"]), S)
                if len(owners[c["key"]]) > 1:
                    # the art is drawn wherever the key shows, with other palettes too:
                    # only the tile's own indices (and 0)
                    cands = sorted({int(v) for v in np.unique(ob)} | {0})
                else:
                    cands = sorted(used[tuple(c["colors"])] | {0})
                idx, err = quantize_tile(blk, al, cands, c["colors"], key, ob, a.dither)
                if smask is not None:
                    m = smask[y:y + bs, x:x + bs]
                    st["pixels_silhouette_from_scalex"] += int((m != (idx != 0)).sum())
                    opq = [i for i in cands if i]
                    if opq and (m & (idx == 0)).any():
                        i2, e2 = quantize_tile(blk, None, opq, c["colors"], key, ob, a.dither)
                        z = idx == 0
                        idx = np.where(z, i2, idx)
                        err = np.where(z, e2, err)
                    idx = np.where(m, idx, 0).astype(np.uint8)
                    err = np.where(m, err, 0)
                err = np.maximum(err, 0)
                ow = owner[y:y + bs, x:x + bs]
                foreign = (ow >= 0) & (ow != ci)      # covered by another cell: keep the original
                if foreign.any():
                    idx = np.where(foreign, ob, idx).astype(np.uint8)
                    err = np.where(foreign, 0, err)
                    st["pixels_covered_by_other_cell"] += int(foreign.sum())
                # error stats on opaque pixels of the result
                op = idx != 0
                e = np.sqrt(err[op] / 9.0) if op.any() else np.zeros(0)    # ~ RGB units
                err_sum += float(e.sum())
                err_n += float(op.sum())
                for b_ in (0, 4, 16, 32, 64):
                    err_hist["<=%d" % b_] += int((e <= b_).sum())
                st["pixels"] += int(idx.size)
                st["pixels_changed_vs_nearest"] += int((idx != ob).sum())
                st["pixels_transparency_changed"] += int(((idx == 0) != (ob == 0)).sum())
                art = unflip(idx, c["hflip"], c["vflip"])
                det = None
                exact = pman.get("method") != "external" and not (e > 0).any()
                if a.detail == "always" or (a.detail == "auto" and not exact):
                    # Opaque pixels whose RGB is nearer the key colour than their own colour
                    # are the upscaler's blend with colour 0 (an edge); as detail they drew a
                    # fringe of the key colour (green rims on xbr text). They take their
                    # index's colour instead.
                    own = rgb_of(np.array([0] + [v & 0x0FFF for v in c["colors"][1:]], dtype=np.int32)[idx])
                    fr = (idx != 0) & (weighted_dist2(blk.astype(np.float64), np.array(key, dtype=np.float64)) <
                                       weighted_dist2(blk.astype(np.float64), own.astype(np.float64)))
                    st["detail_pixels_key_fringe_fixed"] += int(fr.sum())
                    blk = np.where(fr[..., None], own, blk)
                    det = unflip(blk.astype(np.uint8), c["hflip"], c["vflip"])
                    det = np.where(unflip(idx, c["hflip"], c["vflip"])[..., None] == 0, 0, det).astype(np.uint8)
                variants[c["key"]].append((art.tobytes(), det.tobytes() if det is not None else None,
                                           phex(c["colors"]), l["name"], c["x"] // 8, c["y"] // 8,
                                           tuple(c["vcell"]) if c.get("vcell") else None))
                per_kind[p.kind]["cells"] += 1
        allvars[p.id] = variants
        for k, vs in variants.items():
            if len(owners[k]) > 1:
                shared_arts[k].update(v[0] for v in vs)
    for p in pics:
        variants = allvars.pop(p.id)
        # listings
        tiles = []
        posk = bool(p.meta.get("position_keyed"))

        def where(g):
            """Plane map cells known for these cells: their own (town map, items from a
            screen sample) and the picture's placements."""
            out = {v[6] for v in g if v[6]}
            out |= {(pl, cell_of(org, v[4], v[5])) for v in g for (pl, org) in place.get((p.id, v[3]), ())}
            return sorted(out)
        for k, vs in variants.items():
            groups = defaultdict(list)
            for v in vs:
                groups[(v[0], tuple(v[2]) if v[1] is not None else None)].append(v)
            order = sorted(groups.items(), key=lambda kv: -len(kv[1]))
            if posk:
                # made at run time: drawn only in the item's own cells
                for (ab, _), g in order:
                    cells = sorted({v[6] for v in g if v[6]})
                    if not cells:
                        st["position_keyed_without_cells"] += 1
                        continue
                    tiles.append((dict(key=k, cells=[list(c) for c in cells]), g[0]))
                continue
            if len(owners[k]) > 1:
                # Shared by several pictures: one art for all of them, the consensus of
                # every art any owner's context gave it (identical contexts, e.g. a
                # portrait's body in each expression, keep their smoothing; where contexts
                # disagree the tile stays as it is). Taking the first picture's art drew its
                # context into the others: index-0 holes from card.105 on inv.menu.main.
                tb = next(c["tile"] for l in p.layers for c in l["cells"] if c["key"] == k)
                arts = sorted(shared_arts[k])
                if len(arts) > 1:
                    G, nreset = consensus(arts, tb)
                    st["shared_keys_consensus"] += 1
                    st["shared_fallback_pixels_reset"] += nreset
                else:
                    G = arts[0]
                for (ab, _), g in order:
                    if ab == G:
                        continue
                    cells = where(g)
                    if not cells:
                        st["shared_variants_dropped_no_cells"] += 1
                        continue
                    st["shared_variants_position_keyed"] += 1
                    tiles.append((dict(key=k, cells=[list(c) for c in cells]), g[0]))
                if listed.get(k) == G:
                    st["keys_same_as_earlier_picture"] += 1
                    continue
                listed.setdefault(k, G)
                same = [v for (ab, _), g in order if ab == G for v in g]
                g0 = order[0][1][0]
                tiles.append((dict(key=k), same[0] if same else (G, None, g0[2]) + tuple(g0[3:])))
                continue
            if len(order) == 1:
                (ab, _), g = order[0]
                if listed.get(k) == ab and len(owners[k]) > 1:
                    st["keys_same_as_earlier_picture"] += 1
                    continue
                listed.setdefault(k, ab)
                t = dict(key=k)
                if len(owners[k]) == 1:
                    t["solo"] = True
                tiles.append((t, g[0]))
                continue
            st["keys_with_context_variants"] += 1
            # The fallback (cells with no known place, and other pictures' cells) is the
            # consensus of the variants: where they all agree their art, elsewhere the
            # nearest upscale of the tile. Taking the most common variant whole drew one
            # context's smoothing (a neighbour's edge, a drip of a darker index) into
            # cells whose neighbours differ: the residual specks on inv.menu.main.
            arts = np.stack([np.frombuffer(ab, np.uint8) for (ab, _), _ in order])
            agree = (arts == arts[0]).all(axis=0)
            tb = bytes.fromhex(next(c["tile"] for l in p.layers for c in l["cells"] if c["key"] == k))
            base = nearest(tile_px(tb), S).ravel()
            cons = np.where(agree, arts[0], base).astype(np.uint8).tobytes()
            st["context_fallback_pixels_reset"] += int((~agree).sum())
            for (ab, _), g in order:     # every variant that is not the fallback: by cell
                if ab == cons:
                    continue
                cells = where(g)
                if not cells:
                    st["variants_dropped_no_cells"] += 1
                    continue
                st["variants_position_keyed"] += 1
                t = dict(key=k, cells=[list(c) for c in cells])
                if len(owners[k]) == 1:
                    t["solo"] = True     # only this picture has the key: no need to wait for the item
                tiles.append((t, g[0]))
            g0 = order[0][1][0]
            fb = (cons, None, g0[2]) + tuple(g0[3:]) if cons != g0[0] else g0
            listed.setdefault(k, fb[0])
            t = dict(key=k)
            if len(owners[k]) == 1:
                t["solo"] = True
            tiles.append((t, fb))
        if not tiles:
            st["pictures_without_new_tiles"] += 1
            continue
        n = len(tiles)
        rows = math.ceil(n / COLS)
        bs = 8 * S
        image = np.zeros((rows * bs, min(n, COLS) * bs), dtype=np.uint8)
        detail = np.zeros(image.shape + (3,), dtype=np.uint8)
        any_det = False
        tl = []
        for i, (t, v) in enumerate(tiles):
            cx, cy = i % COLS, i // COLS
            image[cy * bs:(cy + 1) * bs, cx * bs:(cx + 1) * bs] = np.frombuffer(v[0], np.uint8).reshape(bs, bs)
            t["at"] = [cx, cy]
            if v[1] is not None:
                detail[cy * bs:(cy + 1) * bs, cx * bs:(cx + 1) * bs] = np.frombuffer(v[1], np.uint8).reshape(bs, bs, 3)
                t["palette"] = v[2]
                any_det = True
            tl.append(t)
        png = a.image_format == "png"
        fn = p.id + (".png" if png else ".pgm")
        (write_index_png if png else write_pgm)(out / fn, image)
        it = dict(id=p.id, hires=dict(scale=S, image=fn), tiles=tl)
        if any_det:
            dn = p.id + (".d.png" if png else ".ppm")
            (write_rgb_png if png else write_ppm)(out / dn, detail)
            it["hires"]["detail"] = dn
        distinct = len({t["key"] for t in tl})
        if p.kind != "inventory" and distinct >= 4:
            it["min_tiles"] = max(1, math.ceil(a.min_frac * distinct))
        items.append(it)
        st["listings"] += len(tl)
        per_kind[p.kind]["items"] += 1
        per_kind[p.kind]["listings"] += len(tl)
    doc = {"format": "cf2-gfx/2", "name": name, "items": items}
    (out / "pack.json").write_text(json.dumps(doc, separators=(",", ":")) + "\n")
    stats = dict(scale=S, method=man.get("method"), command=man.get("command"), dither=a.dither, items=len(items),
                 keys=len({t["key"] for it in items for t in it["tiles"]}), **st,
                 mean_error_rgb=round(err_sum / max(err_n, 1), 3),
                 error_cdf={k: round(v / max(err_n, 1), 5) for k, v in err_hist.items()},
                 per_kind={k: dict(v) for k, v in per_kind.items()})
    stats["pixels_changed_vs_nearest_frac"] = round(st["pixels_changed_vs_nearest"] / max(st["pixels"], 1), 4)
    (out / "stats.json").write_text(json.dumps(stats, indent=1))
    print(json.dumps(stats, indent=1), flush=True)
    r = subprocess.run([sys.executable, str(HERE / "check_pack.py"), str(out)])
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
