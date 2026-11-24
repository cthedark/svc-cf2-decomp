#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Write the Japanese tile keys cf2-l10n-leftover looks for (docs/done-test.md).

  tools/l10n/leftover_keys.py [--export work/done/export] [--out work/done/keys.txt]

  g KEY GLYPH  every ROM font glyph (0x08D00C + 16 * GLYPH) whose character is kana, kanji
               or Japanese punctuation (config/charmap.tbl), in each colour form the text
               renderer gives a glyph (as is, and recoloured for paper/ink 0-3:
               src/game/text.cpp recolour_row); one-colour forms are left out
  p KEY ITEM   each editable cell of a Japanese or mixed picture item
               (tools/gfx/text_graphics.json, exported by tools/gfx/export_text_graphics.py);
               a cell whose tile also shows outside the item on its sample screen is
               written as item "ITEM~shared", so the report can tell those apart
               a key that is an editable cell of three or more inventory items (any
               language: the frame and fill tiles all 13 town map place labels share) is
               written as "ITEM~common": common art, not one item's lettering
  q KEY ITEM@P:C,...  a position-keyed picture tile (gfxlib.tile_modes: made at run
               time, or shared and with known map cells): it counts only in those plane
               (1|2) map cells, as the override pack replaces it only there

The keys are FNV-1a 64 hashes of 16 tile bytes (src/gfx/pack.h), not ROM data, but the
file is derived from the cartridge, so it stays in work/.
"""
import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/l10n"))
sys.path.insert(0, str(ROOT / "tools/gfx"))
import cf2text  # noqa: E402
from gfxlib import load_rom, tile_key, tile_modes  # noqa: E402

FONT = 0x08D00C
GLYPHS = 0x2F0


def japanese(ch):
    if len(ch) != 1:
        return False
    o = ord(ch)
    return (0x3040 <= o <= 0x30FF or 0x31F0 <= o <= 0x31FF or 0x3400 <= o <= 0x4DBF or 0x4E00 <= o <= 0x9FFF
            or 0xFF65 <= o <= 0xFF9F or (0x3001 <= o <= 0x303F))


def recolour(b, paper, ink):
    out = bytearray()
    for r in range(8):
        w = b[2 * r] | b[2 * r + 1] << 8
        o = 0
        for px in range(8):
            s = 14 - 2 * px
            o |= ((ink if (w >> s) & 2 else paper) & 3) << s
        out += bytes((o & 0xFF, o >> 8))
    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--export", default=str(ROOT / "work/done/export"))
    ap.add_argument("--out", default=str(ROOT / "work/done/keys.txt"))
    ap.add_argument("--lang", default="ja,mixed")
    a = ap.parse_args()
    rom = load_rom()
    cm = cf2text.Charmap()
    lines, glyphs = [], 0
    seen = set()
    for g in range(GLYPHS):
        if not japanese(cm.glyph_text.get(g, "")):
            continue
        glyphs += 1
        b = bytes(rom[FONT + 16 * g:FONT + 16 * g + 16])
        forms = {b} | {recolour(b, p, i) for p in range(4) for i in range(4)}
        for t in forms:
            if t.count(t[0]) == 16:
                continue
            k = tile_key(t)
            if k not in seen:
                seen.add(k)
                lines.append("g %016x %03x" % (k, g))
    inv = json.loads((ROOT / "tools/gfx/text_graphics.json").read_text())
    langs = set(a.lang.split(","))
    pic = 0
    owners = {}
    for item in inv["items"]:
        t = Path(a.export) / item["id"] / "template.json"
        if t.exists():
            for c in json.loads(t.read_text())["cells"]:
                if c["editable"]:
                    owners.setdefault(c["key"], set()).add(item["id"])
    for item in inv["items"]:
        if item["lang"] not in langs:
            continue
        tpl = json.loads((Path(a.export) / item["id"] / "template.json").read_text())
        modes = tile_modes(tpl)
        for c in tpl["cells"]:
            if not c["editable"] or int(c["key"], 16) in seen:
                continue
            seen.add(int(c["key"], 16))
            where = modes[c["key"]]["cells"]
            if where:
                lines.append("q %s %s@%s" % (c["key"], item["id"], ",".join("%d:%d" % tuple(w) for w in where)))
            else:
                tag = "~common" if len(owners.get(c["key"], ())) >= 3 else "~shared" if c["shared"] else ""
                lines.append("p %s %s%s" % (c["key"], item["id"], tag))
            pic += 1
    Path(a.out).write_text("\n".join(lines) + "\n")
    print("%s: %d glyphs (%d keys), %d picture keys" % (a.out, glyphs, len(lines) - pic, pic))


if __name__ == "__main__":
    main()
