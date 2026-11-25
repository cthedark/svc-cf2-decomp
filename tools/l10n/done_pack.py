#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Write the combined pseudo language of the phase 6a done test (docs/done-test.md): one
language file with made-up text, a layout, a name entry grid and the synthetic picture
pack, so every part of a language pack is exercised at once.

  tools/l10n/done_pack.py [--mode stress|sync] [--out FILE] [--graphics DIR]
                          [--names lang/names-latin.json] [--no-names] [--no-layout]

  stress (default)  text from work/l10n/pseudo.json (tools/l10n/pseudo.py: ~40% wider,
                    accents, Hangul words, grouped numbers) and the wide layout below;
                    writes work/l10n/done-stress.json
  sync              text from work/l10n/pseudo-sync.json (same width as the Japanese, so
                    the frame-keyed tests/inputs scripts stay in step); the same layout
                    members that do not move anything a script presses toward; writes
                    work/l10n/done-sync.json

Layout (docs/l10n.md "Layout"): "menu.auto": 1 and wider card fields (stress only):
card list / album names 10 tiles, the card view's ability name 11 tiles.
"graphics": the synthetic picture pack (tools/gfx/pseudo_pack.py, default
work/done/pseudo-pack), as a path relative to the output file.
"name_entry": the Latin grid of lang/names-latin.json (our own made-up sample).
The output is made from the game's text, so it stays in work/ (git ignores it).
"""
import argparse
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

WIDE_CARDS = {
    "card_list.name.tiles": 10, "card_list.count.x": 15,
    "card_album.name.tiles": 9,
    "card_view.ability.tiles": 11,
}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--mode", choices=("stress", "sync"), default="stress")
    ap.add_argument("--text", help="pseudo-locale to start from (default by mode)")
    ap.add_argument("--out")
    ap.add_argument("--graphics", default=str(ROOT / "work/done/pseudo-pack"))
    ap.add_argument("--names", default=str(ROOT / "lang/names-latin.json"))
    ap.add_argument("--no-names", action="store_true")
    ap.add_argument("--no-layout", action="store_true")
    ap.add_argument("--no-graphics", action="store_true")
    a = ap.parse_args()
    text = Path(a.text) if a.text else ROOT / "work/l10n" / ("pseudo.json" if a.mode == "stress" else "pseudo-sync.json")
    out = Path(a.out) if a.out else ROOT / "work/l10n" / ("done-%s.json" % a.mode)
    doc = json.loads(text.read_text(encoding="utf-8"))
    # fonts named by path stay valid from the output's folder
    doc["fonts"] = [Path(os.path.relpath((text.parent / f).resolve(), out.parent)).as_posix()
                    if ("/" in f or f.endswith(".hex8"))
                    else f for f in doc.get("fonts", [])]
    doc["language"] = "qps-done-" + a.mode
    doc["name"] = "Done test (%s text, layout, name entry, synthetic pictures)" % a.mode
    if not a.no_layout:
        lay = dict(doc.get("layout", {}))
        lay["menu.auto"] = 1
        if a.mode == "stress":
            lay.update(WIDE_CARDS)
        doc["layout"] = lay
    if not a.no_names:
        doc["name_entry"] = json.loads(Path(a.names).read_text(encoding="utf-8"))["name_entry"]
    if not a.no_graphics:
        doc["graphics"] = Path(os.path.relpath(Path(a.graphics).resolve(), out.parent.resolve())).as_posix()
    out.write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("%s: %d strings, layout %s, name entry %s, graphics %s" % (
        out, len(doc["strings"]), json.dumps(doc.get("layout")), "yes" if "name_entry" in doc else "no",
        doc.get("graphics")))


if __name__ == "__main__":
    main()
