#!/usr/bin/env python3
"""Summarise text audits (cf2-l10n-shot --audit; tools/l10n/audit_all.sh runs them).

  tools/l10n/audit.py DIR [--source work/l10n/ja.json]

DIR holds <script>.<tag>.json for tags ja (Japanese, readable routines), sync and stress
(the pseudo-locales). For every script it reports:
  - writes outside the text area the game gave (must be 0 for every run);
  - tiles the pseudo-locale wrote text to that the Japanese run never did (with the
    same-width pseudo-locale this must be none: the same areas, the same tiles);
  - the text still drawn in the ROM's own glyphs while the pseudo-locale is active, named
    by key (ROM strings) or decoded (RAM strings), Japanese ones first.
Exit code 1 if any run wrote outside its area.
"""
import argparse
import bisect
import json
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cf2text  # noqa: E402
from cf2text import ROOT  # noqa: E402


def japanese(s):
    return any(0x3040 <= ord(c) <= 0x30FF or 0x4E00 <= ord(c) <= 0x9FFF or 0xFF66 <= ord(c) <= 0xFF9F for c in s)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--source", default=str(ROOT / "work/l10n/ja.json"))
    a = ap.parse_args()
    entries = json.loads(Path(a.source).read_text(encoding="utf-8"))["entries"]
    spans = sorted((int(e["cpu"], 16), int(e["cpu"], 16) + max(1, e.get("bytes", 1)) + 1, k)
                   for k, e in entries.items() if "cpu" in e)
    starts = [s[0] for s in spans]
    cm = cf2text.Charmap()

    def key_of(addr):
        i = bisect.bisect_right(starts, addr) - 1
        if i >= 0 and spans[i][0] <= addr < spans[i][1]:
            return spans[i][2]
        return None

    runs = defaultdict(dict)
    for f in sorted(Path(a.dir).glob("*.json")):
        script, _, tag = f.stem.rpartition(".")
        try:
            runs[script][tag] = json.loads(f.read_text())
        except json.JSONDecodeError:
            print("unreadable: %s" % f)
    bad = 0
    still = defaultdict(set)  # what -> scripts
    print("%-18s %-7s %8s %6s %6s %s" % ("script", "run", "cells", "tiles", "outside", "tiles not in the Japanese run"))
    for script, r in sorted(runs.items()):
        ja_tiles = set(r.get("ja", {}).get("tiles", []))
        for tag in ("ja", "sync", "stress"):
            d = r.get(tag)
            if not d:
                continue
            bad += d["violations"]
            extra = sorted(set(d["tiles"]) - ja_tiles) if tag != "ja" and ja_tiles else []
            print("%-18s %-7s %8d %6d %6d %s" % (script, tag, d["cells"], len(d["tiles"]), d["violations"],
                                                ("%d: %s" % (len(extra), extra[:12])) if extra else "none"))
            if tag == "ja":
                continue
            for s in d["rom_text"]:
                addr = int(s["src"], 16)
                if addr >= 0x200000:
                    k = key_of(addr)
                    text = entries[k]["ja"] if k else "(no export key at 0x%06X)" % addr
                    what = "%s %s" % (k or "0x%06X" % addr, text[:40])
                else:
                    raw = bytes.fromhex(s["bytes"])
                    raw = raw[:raw.index(0)] if 0 in raw else raw
                    try:
                        text = cf2text.format_tags(cf2text.decode_plain(raw + b"\0", 0, cm)[0], cm)
                    except Exception:  # noqa: BLE001 - RAM can hold anything
                        text = raw.hex()
                    what = "RAM 0x%04X %s" % (addr, text[:40])
                still[(japanese(text), what)].add("%s/%s" % (script, tag))
    print("\nstill drawn in the ROM's glyphs with a pseudo-locale active (Japanese first):")
    for (jp, what), scripts in sorted(still.items(), key=lambda kv: (not kv[0][0], kv[0][1])):
        print("  %s %s   [%s]" % ("JA " if jp else "-- ", what, ", ".join(sorted(scripts))[:90]))
    print("\nwrites outside a text area, all runs: %d" % bad)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
