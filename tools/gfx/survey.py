#!/usr/bin/env python3
"""Survey of the graphics the game shows, for the text-graphics inventory
(docs/text-graphics.md, evidence in docs/notes-gfx.md).

Reads the screen samples tools/gfx/scan_all.sh wrote (work/gfx/scan/<script>/s_*.bin
and .png), finds which ROM tiles each visible cell shows (exact matches, as runs of
consecutive ROM tiles), merges the ROM ranges seen across all samples and writes:

  work/gfx/survey/ranges.json   per ROM range: tiles, region, the samples it is on
                                (script, frame, screen box, layers, palette numbers)
  work/gfx/survey/sheet_NN.png  a crop of the best sample of each range, labelled
                                "#id 0xROM" (font and card-art ranges left out)

Usage: tools/gfx/survey.py [--scan DIR] [--out DIR]
"""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw

from gfxlib import WORK, RomIndex, Sample, known_blobs, load_rom, provenance, region_of


def runs_of(src):
    """Slots with consecutive ROM sources -> list of (slot0, slot1, rom0)."""
    out, t = [], 0
    while t < 512:
        if src[t] is None:
            t += 1
            continue
        s = t
        while t + 1 < 512 and src[t + 1] is not None and src[t + 1] == src[t] + 16:
            t += 1
        out.append((s, t, src[s]))
        t += 1
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scan", default=str(WORK / "gfx" / "scan"))
    ap.add_argument("--out", default=str(WORK / "gfx" / "survey"))
    a = ap.parse_args()
    rom = load_rom()
    rix = RomIndex(rom)
    blobs = known_blobs(rom)
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)

    uses = []   # (rom0, rom1, sample info)
    for binf in sorted(Path(a.scan).glob("*/s_*.bin")):
        s = Sample.load(binf)
        src, single = provenance(s, rix)
        pals = s.palette_numbers()
        slot_run = {}
        for s0, s1, r0 in runs_of(src):
            if s0 == s1 and single[s0]:
                continue
            for k in range(s0, s1 + 1):
                slot_run[k] = (s0, s1, r0)
        groups = {}
        for c in s.cells():
            run = slot_run.get(c["slot"])
            if not run:
                continue
            g = groups.setdefault(run, dict(cells=0, box=[999, 999, -999, -999], layers=set(), pals=set(),
                                            used=set()))
            g["cells"] += 1
            g["used"].add(c["slot"])
            b = g["box"]
            b[0], b[1] = min(b[0], c["x"]), min(b[1], c["y"])
            b[2], b[3] = max(b[2], c["x"] + 8), max(b[3], c["y"] + 8)
            g["layers"].add(c["layer"])
            g["pals"].add("%s:%03X" % (c["layer"], pals[c["layer"]][c["pal"]]))
        for (s0, s1, r0), g in groups.items():
            uses.append(dict(rom0=r0, rom1=r0 + 16 * (s1 - s0 + 1), script=s.name, frame=s.frame,
                             cells=g["cells"], box=[max(0, g["box"][0]), max(0, g["box"][1]),
                                                    min(160, g["box"][2]), min(152, g["box"][3])],
                             layers=sorted(g["layers"]), pals=sorted(g["pals"]), slots=[s0, s1],
                             used=len(g["used"])))
    # Merge overlapping ROM ranges.
    uses.sort(key=lambda u: u["rom0"])
    ranges = []
    for u in uses:
        if ranges and u["rom0"] < ranges[-1]["rom1"]:
            r = ranges[-1]
            r["rom1"] = max(r["rom1"], u["rom1"])
            r["uses"].append(u)
        else:
            ranges.append(dict(rom0=u["rom0"], rom1=u["rom1"], uses=[u]))
    for i, r in enumerate(ranges):
        r["id"] = i
        r["tiles"] = (r["rom1"] - r["rom0"]) // 16
        r["region"] = region_of(r["rom0"])
        r["blob"] = [w for st, n, w in blobs if st <= r["rom0"] < st + 16 * max(n, 1)]
        r["screens"] = sorted({(u["script"], u["frame"]) for u in r["uses"]})[:12]
        r["n_samples"] = len({(u["script"], u["frame"]) for u in r["uses"]})
    (out / "ranges.json").write_text(json.dumps(ranges, indent=1, default=list))

    # Contact sheets of crops.
    show = [r for r in ranges if r["region"] in ("ui", "bg", "other")]
    per, col_w, row_h = 20, 340, 150
    for k in range(0, len(show), per):
        sheet = Image.new("RGB", (col_w * 4, row_h * 5), (40, 40, 40))
        d = ImageDraw.Draw(sheet)
        for j, r in enumerate(show[k:k + per]):
            best = max(r["uses"], key=lambda u: (u["cells"], -u["frame"]))
            png = Path(a.scan) / best["script"] / ("s_%06d.png" % best["frame"])
            im = Image.open(png).convert("RGB")
            x0, y0, x1, y1 = best["box"]
            x0, y0, x1, y1 = max(0, x0 - 2), max(0, y0 - 2), min(160, x1 + 2), min(152, y1 + 2)
            crop = im.crop((x0, y0, x1, y1))
            sc = max(1, min(2, (col_w - 10) // max(1, crop.width), (row_h - 22) // max(1, crop.height)))
            crop = crop.resize((crop.width * sc, crop.height * sc), Image.NEAREST)
            ox, oy = (j % 4) * col_w, (j // 4) * row_h
            sheet.paste(crop, (ox + 4, oy + 18))
            d.text((ox + 4, oy + 3), "#%d 0x%06X n%d %s" % (r["id"], r["rom0"], r["tiles"],
                                                            ",".join(best["layers"])), fill=(255, 255, 0))
        sheet.save(out / ("sheet_%02d.png" % (k // per)))
    print("%d uses, %d ranges (%d shown in %d sheets)" % (len(uses), len(ranges), len(show),
                                                          (len(show) + per - 1) // per))
    by = {}
    for r in ranges:
        by[r["region"]] = by.get(r["region"], 0) + 1
    print("by region:", by)


if __name__ == "__main__":
    main()
