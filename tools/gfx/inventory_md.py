#!/usr/bin/env python3
"""Print the inventory table of docs/text-graphics.md from tools/gfx/text_graphics.json and
the templates export_text_graphics.py wrote (size, palettes, editable cells).

  tools/gfx/inventory_md.py [--export DIR] > table.md
"""
import argparse
import json
from collections import Counter
from pathlib import Path

from gfxlib import WORK

HERE = Path(__file__).resolve().parent


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--export", default=str(WORK / "gfx" / "export"))
    a = ap.parse_args()
    inv = json.loads((HERE / "text_graphics.json").read_text())
    kinds, langs = Counter(), Counter()
    print("| Id | Lettering | Lang | ROM | Where (script/frame or source) | Size px | Layer | Palettes |")
    print("|---|---|---|---|---|---|---|---|")
    for it in inv["items"]:
        kinds[it["kind"]] += 1
        langs[it["lang"]] += 1
        t = Path(a.export) / it["id"] / "template.json"
        tpl = json.loads(t.read_text()) if t.exists() else None
        size = "%dx%d" % (tpl["width"], tpl["height"]) if tpl else "?"
        layers = ",".join(tpl["layers"]) if tpl else "?"
        if "seen" in it:
            rom = "%s-%s" % tuple(it["rom"]) if "rom" in it else "made at run time"
            where = "%s %d" % tuple(it["seen"])
            pals = " ".join(tpl["where"]["palettes"]) if tpl else "?"
        elif "bg" in it:
            w = tpl["where"] if tpl else {}
            rom = "bg %d tiles %s" % (it["bg"][0], w.get("tiles", "?"))
            where = "background %d, cells %s" % (it["bg"][0], it["bg"][1])
            pals = "p2:%s+" % w.get("palette", "?")[2:]
        elif "glyphs" in it:
            gl = [g for r in it["glyphs"] for g in r]
            rom = "font 0x%03X-0x%03X" % (min(gl), max(gl))
            where = "font glyphs (drawn with the text's palette)"
            pals = "text"
        else:
            rom = "%s, %d tiles" % (it["tiles"][0], it["tiles"][1])
            where = "ROM only (no sampled screen)"
            pals = "unknown"
        print("| `%s` | %s | %s | %s | %s | %s | %s | %s |" % (it["id"], it["what"], it["lang"], rom, where, size,
                                                            layers, pals))
    print()
    print("Kinds: " + ", ".join("%s %d" % kv for kv in sorted(kinds.items())))
    print("Languages: " + ", ".join("%s %d" % kv for kv in sorted(langs.items())))
    print("Total: %d" % len(inv["items"]))


if __name__ == "__main__":
    main()
