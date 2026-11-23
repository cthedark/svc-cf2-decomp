#!/usr/bin/env python3
"""Sums the cf2-fntest and cf2-gamecheck logs of tools/game/verify_all.sh into
the per-routine table of docs/notes-game.md (markdown on stdout).

  tools/game/fn_table.py DIR      # DIR = the OUT of verify_all.sh

Columns: captured entries and failures over every fn_*.log, synthetic cases
(fn_reload.log's --synthetic part), ROM states and charged states per entry
(weighted by entries), and the override calls B made over every gc_*.log."""
import collections
import glob
import os
import re
import sys

ROW = re.compile(r"^([0-9A-F]{6})\s+(\S+)\s+(\d+)\s+(\d+)\s+(\d+)\s+([\d.]+)\s+(\d+)\s+([\d.]+)\s*$")
SYN = re.compile(r"^([0-9A-F]{6})\s+(\S+)\s+(\d+)\s+(\d+)\s+(\d+)\s*$")
GC = re.compile(r"^\s+([0-9A-F]{6})\s+(\S+)\s+(\d+) calls")


def main():
    d = sys.argv[1]
    order = []
    ent = collections.Counter()
    fail = collections.Counter()
    rom = collections.Counter()
    chg = collections.Counter()
    syn = {}
    calls = collections.Counter()
    names = {}
    for f in sorted(glob.glob(os.path.join(d, "fn_*.log"))):
        in_syn = False
        for line in open(f, errors="replace"):
            if line.startswith("synthetic cases"):
                in_syn = True
                continue
            m = ROW.match(line)
            if m and not in_syn:
                a, n = m.group(1), m.group(2)
                if a not in names:
                    order.append(a)
                names[a] = n
                e = int(m.group(3))
                ent[a] += e
                fail[a] += int(m.group(5))
                rom[a] += e * float(m.group(6))
                chg[a] += e * float(m.group(8))
                continue
            m = SYN.match(line)
            if m and in_syn:
                syn[m.group(1)] = (int(m.group(3)), int(m.group(5)))
    for f in sorted(glob.glob(os.path.join(d, "gc_*.log"))):
        for line in open(f, errors="replace"):
            m = GC.match(line)
            if m:
                calls[m.group(1)] += int(m.group(3))
    print("| Routine | Address | Captured entries | Failed | Synthetic | ROM states/entry | Charged/entry | Game-level calls |")
    print("|---|---|---|---|---|---|---|---|")
    for a in order:
        e = ent[a]
        s = syn.get(a)
        sy = f"{s[0]:,} ({s[1]} failed)" if s else "-"
        r = f"{rom[a] / e:.1f}" if e else "-"
        c = f"{chg[a] / e:.1f}" if e else "-"
        print(f"| {names[a]} | 0x{a} | {e:,} | {fail[a]} | {sy} | {r} | {c} | {calls[a]:,} |")


if __name__ == "__main__":
    main()
