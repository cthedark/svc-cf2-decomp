#!/usr/bin/env python3
"""Export the loose tiles in context: whole screens as the game showed them (docs/upscale.md,
"Polish: loose tiles").

  tools/hires/export_screens.py [--out DIR] [--export DIR] [--scan DIR] [--max N] [--jobs J]

A *loose* tile is one seen on screen (tools/hires/export.py's loose.json, from the
tools/gfx/scan_all.sh samples in work/gfx/scan/) that no exported picture owns: window
frames, the text box, duel effects, text the ROM draws at run time, objects of kinds not
decoded. Such a tile has no picture to be upscaled in, so this tool picks screen samples
that show them (greedy: each next sample shows the most loose tiles not yet covered, until
all are covered or --max samples) and exports each as a picture of kind "screen":

  screen.<script>.<frame>    layers p1 and p2: the whole 32 x 32 plane map (256 x 256
                             pixels, map cell (tx, ty) at (8 tx, 8 ty), cells keep their map
                             cell as `vcell` for position-keyed listings), and spr: the
                             sprites at their screen position (+8, so a sprite partly off
                             the left/top edge stays inside), drawn with sprite 0 on top.

Colours are the sample's live palettes. Every cell is exported (the neighbours are the
context the upscaler sees) but only the loose tiles are `edit` (owned), and each loose
tile is owned by exactly one screen picture (the first chosen one that shows it), so the
pack lists it once, `solo`. Writes DIR/pictures/screen.*/ (default work/hires/export_screens/,
git-ignored) and DIR/summary.json. Then, like the other pictures:

  tools/hires/upscale.py --in work/hires/export_screens/pictures --scale 4 --filter scalex --name scalex4_screens
  tools/hires/build_pack.py work/hires/up/scalex4 work/hires/up/scalex4_screens --name scalex4
"""
import argparse
import json
import multiprocessing as mp
from collections import Counter
from pathlib import Path

from hireslib import OUT, WORK, Picture, is_uniform, khex, tile_key
from gfxlib import Sample

LOOSE = set()


def sample_keys(path):
    s = Sample.load(path)
    keys = set()
    for c in s.cells():
        b = bytes(s.char(c["slot"]))
        if is_uniform(b):
            continue
        k = khex(tile_key(b))
        if k in LOOSE:
            keys.add(k)
    return str(path), keys


def screen_picture(path, owned):
    s = Sample.load(path)
    pic = Picture("screen.%s.%06d" % (s.name, s.frame), "screen", 256, 256, sample="%s/%s" % (s.name, Path(path).name),
                  background=s.color(0x3E0 + 2 * ((s.vram[0x118] & 7) if (s.vram[0x118] & 0xC0) == 0x80 else 0)))
    pals = s.palette_numbers()
    cells = s.cells()
    for layer, base in (("p1", 0x1000), ("p2", 0x1800)):
        lay = pic.layer(layer, layer)
        for ty in range(32):
            for tx in range(32):
                e = s.vram[base + 2 * (32 * ty + tx)] | s.vram[base + 2 * (32 * ty + tx) + 1] << 8
                b = bytes(s.char(e & 0x1FF))
                k = khex(tile_key(b))
                pal = (e >> 9) & 15
                lay["cells"].append(Picture.cell(8 * tx, 8 * ty, b, pals[layer][pal], s.hw_palette(layer, pal),
                                                 e & 0x8000, e & 0x4000, edit=k in owned,
                                                 vcell=[1 if layer == "p1" else 2, 32 * ty + tx]))
    lay = pic.layer("spr", "spr")
    for c in sorted((c for c in cells if c["layer"] == "spr"), key=lambda c: -c["index"]):
        b = bytes(s.char(c["slot"]))
        k = khex(tile_key(b))
        x, y = c["x"] + 8, c["y"] + 8
        if x < 0 or y < 0 or x + 8 > 256 or y + 8 > 256:
            continue
        lay["cells"].append(Picture.cell(x, y, b, pals["spr"][c["pal"]], s.hw_palette("spr", c["pal"]), c["hflip"],
                                         c["vflip"], edit=k in owned, sprite=c["index"], prio=c["prio"]))
    if not lay["cells"]:
        pic.layers.pop()
    return pic


def main():
    global LOOSE
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(OUT / "export_screens"))
    ap.add_argument("--export", default=str(OUT / "export"))
    ap.add_argument("--scan", default=str(WORK / "gfx" / "scan"))
    ap.add_argument("--max", type=int, default=600)
    ap.add_argument("--jobs", type=int, default=max(1, mp.cpu_count() - 2))
    a = ap.parse_args()
    exp = Path(a.export)
    # keys any exported picture owns (export.py pictures, whole and inventory)
    owned_by_pictures = set()
    for pj in (exp / "pictures").glob("*/picture.json"):
        d = json.loads(pj.read_text())
        for l in d["layers"]:
            for c in l["cells"]:
                if c["edit"]:
                    owned_by_pictures.add(c["key"])
    loose = json.loads((exp / "loose.json").read_text())["pairs"]
    LOOSE = {p["key"] for p in loose if not p["uniform"]} - owned_by_pictures
    print("loose tiles (non-uniform, in no picture):", len(LOOSE), flush=True)
    files = sorted(Path(a.scan).glob("*/[sd]_*.bin"))
    with mp.get_context("fork").Pool(a.jobs) as pool:
        per = dict(pool.map(sample_keys, files, chunksize=16))
    left = set(LOOSE)
    chosen = []      # (path, keys it owns)
    while left and len(chosen) < a.max:
        best = max(per, key=lambda p: (len(per[p] & left), p))
        got = per[best] & left
        if not got:
            break
        chosen.append((best, got))
        left -= got
    print("samples chosen: %d of %d, loose tiles covered %d, not seen in any sample %d" % (
        len(chosen), len(files), len(LOOSE) - len(left), len(left)), flush=True)
    out = Path(a.out)
    (out / "pictures").mkdir(parents=True, exist_ok=True)
    by_layer = Counter()
    for path, got in chosen:
        pic = screen_picture(path, got)
        for l in pic.layers:
            by_layer[l["name"]] += sum(1 for c in l["cells"] if c["edit"])
        pic.save(out / "pictures")
    summary = dict(loose_tiles=len(LOOSE), samples=len(files), chosen=len(chosen),
                   covered=len(LOOSE) - len(left), uncovered=len(left), owned_cells_by_layer=dict(by_layer),
                   pictures=[dict(id="screen.%s" % Path(p).parent.name, sample=Path(p).relative_to(a.scan).as_posix(),
                                  owns=len(g)) for p, g in chosen])
    (out / "summary.json").write_text(json.dumps(summary, indent=1))
    print(json.dumps({k: v for k, v in summary.items() if k != "pictures"}))


if __name__ == "__main__":
    main()
