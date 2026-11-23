#!/usr/bin/env python3
"""Counts how the room ("layout") of every exported string was found, by kind.

  tools/bot/layout_counts.py [work/l10n/ja.json] [--before OLD.json] [--undrawn FILE]

Reads the export of tools/l10n/export.py. A layout is "probe" (measured by cf2-l10n-probe),
"default" (the kind's most common measured layout, a guess) or "unknown". With --before,
prints both exports side by side. With --undrawn, writes every key whose layout was not
measured (one per line: key, kind, text id range), for the report of still-undrawn text.
"""
import argparse
import json
from collections import Counter, defaultdict


def source_of(entry):
    lay = entry.get("layout")
    if not lay:
        return "unknown"
    src = lay.get("source", "")
    if src.startswith("probe"):
        return "probe"
    if src.startswith("kind default"):
        return "default"
    return "unknown"


def load(path):
    d = json.load(open(path, encoding="utf-8"))
    e = d["entries"]
    items = e.items() if isinstance(e, dict) else e
    by = defaultdict(Counter)
    keys = {}
    for k, v in items:
        s = source_of(v)
        by[v["kind"]][s] += 1
        keys[k] = (v["kind"], s)
    return by, keys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("export", nargs="?", default="work/l10n/ja.json")
    ap.add_argument("--before")
    ap.add_argument("--undrawn")
    a = ap.parse_args()
    now, keys = load(a.export)
    old = load(a.before)[0] if a.before else None
    kinds = sorted(set(now) | set(old or {}))
    cols = ["probe", "default", "unknown"]
    if old:
        print(f"{'kind':16} " + " ".join(f"{c + ' before':>15} {c + ' now':>12}" for c in cols))
    else:
        print(f"{'kind':16} " + " ".join(f"{c:>8}" for c in cols) + "   total")
    tot_now, tot_old = Counter(), Counter()
    for k in kinds:
        tot_now.update(now.get(k, Counter()))
        if old:
            tot_old.update(old.get(k, Counter()))
            print(f"{k:16} " + " ".join(f"{old.get(k, Counter())[c]:>15} {now.get(k, Counter())[c]:>12}" for c in cols))
        else:
            n = now[k]
            print(f"{k:16} " + " ".join(f"{n[c]:>8}" for c in cols) + f"   {sum(n.values()):>5}")
    if old:
        print(f"{'TOTAL':16} " + " ".join(f"{tot_old[c]:>15} {tot_now[c]:>12}" for c in cols))
    else:
        print(f"{'TOTAL':16} " + " ".join(f"{tot_now[c]:>8}" for c in cols) + f"   {sum(tot_now.values()):>5}")
    if a.undrawn:
        with open(a.undrawn, "w", encoding="utf-8") as f:
            for k, (kind, s) in keys.items():
                if s != "probe":
                    f.write(f"{k}\t{kind}\t{s}\n")


if __name__ == "__main__":
    main()
