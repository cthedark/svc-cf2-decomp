#!/usr/bin/env python3
"""Summarise cf2-l10n-probe output: which routine draws from which kind of source, by caller.

  tools/l10n/probe_summary.py [work/l10n/probe/*.json]
"""
import glob
import json
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from cf2text import ROOT  # noqa: E402


def load_rom():
    return next((ROOT / "rom").glob("*.ngc")).read_bytes()


def main():
    files = sys.argv[1:] or sorted(glob.glob(str(ROOT / "work/l10n/probe/*.json")))
    rom = load_rom()
    starts = {}
    for i in range(6250):
        v = struct.unpack_from("<I", rom, 0x0E0000 + 4 * i)[0]
        if v != 0xFFFFFFFF:
            starts[v] = "text.%d" % i
    for n in range(425):
        v = struct.unpack_from("<I", rom, 0x080000 + 4 * n)[0]
        starts[v] = "card.%d.name" % n
        starts[v + 0x10] = "card.%d.ability" % n
    kinds = Counter()
    by_caller = defaultdict(Counter)
    caps = defaultdict(Counter)
    for f in files:
        d = json.load(open(f))
        for r in d["draws"]:
            src = int(r["src"], 16)
            if r["routine"] in ("draw_card_name", "draw_card_ability"):
                k = "card number"
            elif src in starts:
                k = "string start"
            elif 0x2E0000 <= src < 0x300000:
                k = "inside a main-table string"
            elif 0x280000 <= src < 0x288000:
                k = "inside a card record"
            elif 0x4000 <= src < 0x8000:
                k = "RAM 0x%04X" % (src & 0xFFF0)
            elif 0x200000 <= src < 0x260000:
                k = "code region 0x%06X" % src
            else:
                k = "other 0x%06X" % src
            kinds[(r["routine"], k)] += r["count"]
            by_caller[(r["routine"], r["caller"])][k] += r["count"]
            caps[(r["routine"], r["caller"])][(r["capacity"], r["row"], r["window_width"], r["layout"])] += 1
    print("routine / source kind -> draws")
    for (rt, k), n in sorted(kinds.items()):
        print("  %-18s %-34s %8d" % (rt, k, n))
    print("\nby caller (routine caller: sources; areas capacity/row/window/layout)")
    for key in sorted(by_caller):
        srcs = ", ".join("%s %d" % kv for kv in by_caller[key].most_common(3))
        areas = ", ".join("%d/%d/%d/%d" % a for a, _ in caps[key].most_common(4))
        print("  %-18s %s: %s | %s" % (key[0], key[1], srcs, areas))


if __name__ == "__main__":
    main()
