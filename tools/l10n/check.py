#!/usr/bin/env python3
"""Check a language file against the exported source (docs/l10n.md, "Checking").

  tools/l10n/check.py LANG.json [--source work/l10n/ja.json] [--font FILE.hex8 ...]
                      [--untranslated] [--quiet]

The text is laid out the way the game will draw it (cf2text.fit(), the same rules as
src/game/l10n_layout.cpp): word wrap in rows of the area's width, per-character breaks for
CJK, names and labels clipped to their room. Reports, per key:
  error    unknown key, a tag that does not parse, structural tags that differ from the
           source ({speaker}, inserts, prompts, menus and items, {code}, {part}), a tag a
           name field cannot have, a fixed-width label that is too long, text that the game
           will cut off (more rows than the area has, a name longer than its room) where the
           room was measured by the probe
  warning  the same overflow where the room is only a guess (kind default) or only because
           of an insert's assumed width, characters the fonts do not have (drawn as '?'),
           menu labels longer than the room up to the next item
and the totals: translated / empty / untranslated keys and the distinct characters used.
Exit code 1 if there is any error.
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
        p = Path(font) if Path(font).is_absolute() else d / font
        return p if p.exists() else None
    for p in (d / ".." / "third_party" / font / (font + ".hex8"), d / (font + ".hex8"),
              ROOT / "third_party" / font / (font + ".hex8")):
        if p.exists():
            return p
    return None


def font_names(doc):
    fonts = doc.get("fonts")
    if fonts is None:
        return [doc.get("font", "cf2mono8")]
    if not isinstance(fonts, list) or not fonts or not all(isinstance(f, str) for f in fonts):
        sys.exit('"fonts" must be a list of font names')
    return fonts


def load_chain(lang_path, doc, override=None):
    paths = [Path(p) for p in override] if override else []
    if not paths:
        for name in font_names(doc):
            p = find_font(lang_path, name)
            if p is None:
                sys.exit("font %r not found" % name)
            paths.append(p)
    return cf2text.Chain(cf2text.Font(p) for p in paths)


def check_entry(key, target, src, chain, charmap):
    """-> (errors, warnings, characters) for one translated key."""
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
    elif kind == "ram_format":
        for t in toks:
            if t[0] not in ("text", "g", "col", "part"):
                errs.append("{%s} is not allowed in a string the game builds in RAM" % t[0])
        if sum(1 for t in toks if t[0] == "part") != 1:
            errs.append("{part} must appear exactly once")
    else:
        if any(t[0] == "part" for t in toks):
            errs.append("{part} is only for ram.* keys")
        want = cf2text.structure(cf2text.parse_tags(src["ja"], charmap))
        got = cf2text.structure(toks)
        if want != got:
            errs.append("structural tags differ from the source: want %s, got %s" %
                        (cf2text.format_tags(_unstruct(want), charmap) or "none",
                         cf2text.format_tags(_unstruct(got), charmap) or "none"))
    room = src.get("layout") or {}
    sure = room.get("source") == "probe"
    note = "" if sure else " (room is a guess: %s)" % room.get("source", "unknown")
    line = room.get("line")
    tiles = room.get("tiles")
    fixed = src.get("fixed")
    if fixed or (tiles and not line):  # a one-row area: the game clips
        lay = cf2text.analyse(toks, chain, fixed or tiles, "clip", fixed=fixed)
    else:
        lay = cf2text.analyse(toks, chain, line, "wrap", fixed=fixed)
    errs += lay["errors"]
    if lay["missing"]:
        warns.append("not in the fonts (drawn as '?'): %s" % "".join(sorted(lay["missing"])))

    def over(msg, opened):
        (errs if sure and not opened else warns).append(msg + note + (" (with an insert's assumed width)" if opened else ""))

    for i, (rows, opened, clipped) in enumerate(lay["lines"], 1):
        if clipped:
            over("line %d does not fit its %d tiles: the game cuts it" % (i, fixed or tiles), opened)
    if line and tiles and not room.get("dialogue"):
        used = 0
        for rows, opened, _ in lay["lines"]:
            used += len(rows)
        any_open = any(o for _, o, _ in lay["lines"])
        if used * line > tiles:
            over("%d rows of %d tiles, the area has %d rows: the rest is cut" % (used, line, tiles // line), any_open)
    items = src.get("menu_items") or []
    for i, (x, y, n, _) in enumerate(lay["items"]):
        if i < len(items) and items[i].get("room") is not None and n > items[i]["room"]:
            warns.append("menu item %d is %d tiles, about %d fit before the next item or the row's end"
                         % (i + 1, n, items[i]["room"]))
    return errs, warns, lay["chars"]


def _unstruct(s):
    out = []
    for t in s:
        out.append(("item", 0) + t[1:] if t[0] == "item" else t)
    return out


def main():
    ap = argparse.ArgumentParser(description="check a language file")
    ap.add_argument("lang")
    ap.add_argument("--source", default=str(ROOT / "work/l10n/ja.json"))
    ap.add_argument("--font", action="append", help="font file(s) instead of the file's own, first first")
    ap.add_argument("--charmap")
    ap.add_argument("--untranslated", action="store_true", help="list the keys with no translation")
    ap.add_argument("--quiet", action="store_true", help="totals and errors only")
    a = ap.parse_args()

    doc = json.loads(Path(a.lang).read_text(encoding="utf-8"))
    if doc.get("format") != "cf2-l10n/1":
        sys.exit("%s: not a cf2-l10n/1 language file" % a.lang)
    source = json.loads(Path(a.source).read_text(encoding="utf-8"))["entries"]
    chain = load_chain(a.lang, doc, a.font)
    charmap = cf2text.Charmap(a.charmap)
    nf = doc.get("numbers")
    n_err = n_warn = translated = empty = 0
    if nf is not None:
        if not isinstance(nf, dict) or len(nf.get("digits", "0123456789")) != 10 or \
                not 1 <= int(nf.get("group_size", 3)) <= 8:
            print('error   "numbers": "digits" must be 10 characters and "group_size" 1-8')
            n_err += 1
    strings = doc.get("strings", {})
    chars = set()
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
        errs, warns, c = check_entry(key, target, source[key], chain, charmap)
        chars |= c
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
    print("%s: %d translated, %d empty, %d keys not in the file (of %d); %d distinct characters; %d errors, %d warnings"
          % (a.lang, translated, empty, len(missing), len(source), len(chars), n_err, n_warn))
    sys.exit(1 if n_err else 0)


if __name__ == "__main__":
    main()
