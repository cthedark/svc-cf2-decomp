#!/usr/bin/env python3
"""Check a language file against the exported source (docs/l10n.md, "Checking").

  tools/l10n/check.py LANG.json [--source work/l10n/ja.json] [--font FILE.hex8]
                      [--untranslated] [--quiet]

Reports, per key:
  error    unknown key, a tag that does not parse, structural tags that differ from the
           source ({speaker}, inserts, prompts, menus and items, {code}), a tag a name
           field cannot have, a fixed-width label that is too long, a line or label
           longer than the room the probe measured
  warning  the same overflow where the room is only a guess (kind default), characters
           the font does not have (they show as '?')
and the totals: translated / empty / untranslated keys and the font cells used out of the
1,280 glyph numbers a language has. Exit code 1 if there is any error.
"""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cf2text  # noqa: E402
from cf2text import ROOT, TagError  # noqa: E402

PLAIN_KINDS = ("card_name", "card_ability", "prompt_label", "ui_label", "debug")


def find_font(lang_path, font):
    d = Path(lang_path).parent
    if "/" in font or font.endswith(".hex8"):
        return d / font
    for p in (d / ".." / "third_party" / font / (font + ".hex8"), d / (font + ".hex8"),
              ROOT / "third_party" / font / (font + ".hex8")):
        if p.exists():
            return p
    return None


def check_entry(key, target, src, font, charmap):
    """-> (errors, warnings, cells) for one translated key."""
    errs, warns = [], []
    try:
        toks = cf2text.parse_tags(target, charmap)
    except TagError as e:
        return [str(e)], [], set()
    kind = src["kind"]
    if kind == "name_entry":
        return ["the name entry grid cannot be translated as text"], [], set()
    if kind in PLAIN_KINDS:
        for t in toks:
            if t[0] not in ("text", "g", "col") and t != ("ins", 0x10):
                errs.append("{%s} is not allowed in a name or label" % t[0])
    else:
        want = cf2text.structure(cf2text.parse_tags(src["ja"], charmap))
        got = cf2text.structure(toks)
        if want != got:
            errs.append("structural tags differ from the source: want %s, got %s" %
                        (cf2text.format_tags(_unstruct(want), charmap) or "none",
                         cf2text.format_tags(_unstruct(got), charmap) or "none"))
    lay = cf2text.layout(toks, font, fixed=src.get("fixed"))
    errs += lay["errors"]
    if lay["missing"]:
        warns.append("not in the font (drawn as '?'): %s" % "".join(sorted(lay["missing"])))
    room = src.get("layout") or {}
    sure = room.get("source") == "probe"
    over = errs if sure else warns
    note = "" if sure else " (room is a guess: %s)" % room.get("source", "unknown")
    line = room.get("line")
    tiles = room.get("tiles")
    for i, (n, opened) in enumerate(lay["lines"], 1):
        if line and n > line:
            over.append("line %d is %d tiles, the room is %d%s" % (i, n, line, note))
        elif line and opened and n >= line:
            warns.append("line %d is %d tiles plus an insert, the room is %d" % (i, n, line))
    if tiles and not room.get("dialogue"):
        row = line or tiles
        used = sum(max(1, -(-n // row)) * row for n, _ in lay["lines"][:-1]) + (lay["lines"][-1][0] if lay["lines"] else 0)
        if used > tiles:
            over.append("%d tiles with line padding, the area is %d%s" % (used, tiles, note))
    items = src.get("menu_items") or []
    for i, (x, y, n, _) in enumerate(lay["items"]):
        if i < len(items) and items[i].get("room") is not None and n > items[i]["room"]:
            warns.append("menu item %d is %d tiles, about %d fit before the next item or the row's end"
                         % (i + 1, n, items[i]["room"]))
    return errs, warns, lay["cells"]


def _unstruct(s):
    out = []
    for t in s:
        out.append(("item", 0) + t[1:] if t[0] == "item" else t)
    return out


def main():
    ap = argparse.ArgumentParser(description="check a language file")
    ap.add_argument("lang")
    ap.add_argument("--source", default=str(ROOT / "work/l10n/ja.json"))
    ap.add_argument("--font")
    ap.add_argument("--charmap")
    ap.add_argument("--untranslated", action="store_true", help="list the keys with no translation")
    ap.add_argument("--quiet", action="store_true", help="totals and errors only")
    a = ap.parse_args()

    doc = json.loads(Path(a.lang).read_text(encoding="utf-8"))
    if doc.get("format") != "cf2-l10n/1":
        sys.exit("%s: not a cf2-l10n/1 language file" % a.lang)
    source = json.loads(Path(a.source).read_text(encoding="utf-8"))["entries"]
    font_path = Path(a.font) if a.font else find_font(a.lang, doc.get("font", "cf2mono8"))
    if not font_path or not font_path.exists():
        sys.exit("font %r not found" % doc.get("font"))
    font = cf2text.Font(font_path)
    charmap = cf2text.Charmap(a.charmap)
    strings = doc.get("strings", {})
    n_err = n_warn = translated = empty = 0
    cells = set()
    for key, target in strings.items():
        if key not in source:
            print("error   %s: unknown key" % key)
            n_err += 1
            continue
        if not isinstance(target, str):
            print("error   %s: not a string" % key)
            n_err += 1
            continue
        if target == "":
            empty += 1
            continue
        translated += 1
        errs, warns, c = check_entry(key, target, source[key], font, charmap)
        cells |= c
        for e in errs:
            print("error   %s: %s" % (key, e))
        if not a.quiet:
            for w in warns:
                print("warning %s: %s" % (key, w))
        n_err += len(errs)
        n_warn += len(warns)
    missing = [k for k in source if k not in strings]
    if a.untranslated:
        for k in missing:
            print("untranslated %s" % k)
    budget = cf2text.LANG_GLYPH_COUNT
    print("%s: %d translated, %d empty, %d keys not in the file (of %d); %d font cells of %d; %d errors, %d warnings"
          % (a.lang, translated, empty, len(missing), len(source), len(cells), budget, n_err, n_warn))
    if len(cells) > budget:
        print("error   the translation needs %d distinct tiles; a language has %d glyph numbers (docs/l10n.md)"
              % (len(cells), budget))
        n_err += 1
    sys.exit(1 if n_err else 0)


if __name__ == "__main__":
    main()
