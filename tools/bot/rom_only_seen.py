#!/usr/bin/env python3
"""Which "ROM only" picture-text items (tools/gfx/text_graphics.json, ids rom.*) a set of
screen samples shows.

  tools/bot/rom_only_seen.py RANGES.json [--min-tiles 2]

RANGES.json is what tools/gfx/survey.py writes (--scan DIR --out OUTDIR, OUTDIR/ranges.json)
for the samples cf2-gfx-scan --scan made of some runs. An item counts as seen on a sample
when at least --min-tiles and --min-frac of its tiles are on screen there (cells shown from
its ROM tiles).
Prints per item: the tiles seen, the first and last sample (script, frame), the screen box
and layers of the first. Nothing here is ROM data: offsets and frame numbers only.
"""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ranges")
    ap.add_argument("--inventory", default=str(ROOT / "tools/gfx/text_graphics.json"))
    ap.add_argument("--min-tiles", type=int, default=2)
    # A neighbouring picture can share an item's first or last tiles (AVERAGE ends where
    # CARD BATTLE starts: 3 of its 6 tiles on every duel screen), so most must be seen.
    ap.add_argument("--min-frac", type=float, default=0.75)
    a = ap.parse_args()
    items = [i for i in json.load(open(a.inventory))["items"] if i["id"].startswith("rom.")]
    ranges = json.load(open(a.ranges))
    uses = [u for r in ranges for u in r["uses"]]
    seen_any = 0
    for it in items:
        start, n = int(it["tiles"][0], 16), int(it["tiles"][1])
        end = start + 16 * n
        hits = []
        for u in uses:
            lo, hi = max(start, u["rom0"]), min(end, u["rom1"])
            k = (hi - lo) // 16
            if k >= a.min_tiles and k >= a.min_frac * n:
                hits.append((k, u))
        if not hits:
            print("%-24s %-28s not seen" % (it["id"], it["what"][:28]))
            continue
        seen_any += 1
        hits.sort(key=lambda h: (h[1]["script"], h[1]["frame"]))
        best = max(h[0] for h in hits)
        f, l = hits[0][1], hits[-1][1]
        print("%-24s %-28s %d/%d tiles; first %s %d box %s %s; last %s %d; %d samples" % (
            it["id"], it["what"][:28], best, n, f["script"], f["frame"], f["box"], ",".join(f["layers"]),
            l["script"], l["frame"], len({(h[1]["script"], h[1]["frame"]) for h in hits})))
    print("%d of %d ROM-only items seen" % (seen_any, len(items)))


if __name__ == "__main__":
    main()
