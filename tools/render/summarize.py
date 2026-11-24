#!/usr/bin/env python3
"""Totals of tools/render/check_all.sh logs: exactness and line-record statistics.

  tools/render/summarize.py work/hires/check/*.log
"""
import re
import sys


def main():
    checked = bad = px = 0
    runs = 0
    frames = 0
    cats = {}
    order = []
    for path in sys.argv[1:]:
        text = open(path).read()
        m = re.search(r"^check: (\d+) frames checked .*?, (\d+) pixels, (\d+) frames differ", text, re.M)
        if not m:
            print("%s: no check result" % path)
            continue
        runs += 1
        checked += int(m.group(1))
        px += int(m.group(2))
        bad += int(m.group(3))
        m = re.search(r"^stats: (\d+) frames recorded", text, re.M)
        frames += int(m.group(1)) if m else 0
        for m in re.finditer(r"^stats: (.+?)\s+lines\s+(\d+)\s+frames\s+(\d+)\s+units\s+(\d+)", text, re.M):
            name = m.group(1).strip()
            if name not in cats:
                cats[name] = [0, 0, 0]
                order.append(name)
            for i in range(3):
                cats[name][i] += int(m.group(2 + i))
    print("scripts %d: %d frames checked, %d pixels, %d frames differ" % (runs, checked, px, bad))
    print("line record: %d frames, %d lines 1-151 each" % (frames, 151))
    print("| category | lines with a change | % of lines | frames with one | % of frames | units |")
    print("|---|---:|---:|---:|---:|---:|")
    for name in order:
        lines, fr, units = cats[name]
        print("| %s | %d | %.3f | %d | %.2f | %d |" % (name, lines, 100.0 * lines / max(1, frames * 151), fr,
                                                      100.0 * fr / max(1, frames), units))


if __name__ == "__main__":
    main()
