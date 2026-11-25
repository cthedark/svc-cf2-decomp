#!/usr/bin/env python3
"""Merge several language files of one language into one pack, then check it.

  tools/l10n/merge_packs.py OUT.json PART.json [PART.json ...] [--source work/l10n/ja.json]
                            [--name NAME] [--no-check] [--quiet]

Translators can split a language into parts (for example the names and menus in one file,
the story in another). This joins them:

- strings: a key in several parts takes the LATER part's text, with a warning naming both
  parts (identical texts are not reported). An empty string ("" = keep the Japanese) never
  replaces a translation from an earlier part.
- the other top-level fields ("fonts"/"font", "numbers", "name_entry", ...): the first part
  that has one gives it; a later part with a different value replaces it, with a warning.
  "layout" is merged field by field the same way. Relative paths in "font", "fonts",
  "hires_fonts", "graphics" and "hires" are rewritten relative to OUT's folder.
- "format", "language" and "name" come from the first part ("--name" sets the name); a part
  of another language is an error.

It then reports, per kind of the source (work/l10n/ja.json), how many of the keys whose
Japanese is not empty the merged file translates, lists keys the source does not have, writes
OUT and runs check.py on it (exit code 1 if the merge or the check finds an error).
"""
import argparse
import collections
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
FORMAT = "cf2-l10n/1"
HEAD = ("format", "language", "name")


def load_part(path):
    try:
        doc = json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        raise SystemExit("%s: %s" % (path, e))
    if not isinstance(doc, dict) or doc.get("format") != FORMAT or not isinstance(doc.get("strings"), dict):
        raise SystemExit("%s: not a %s language file" % (path, FORMAT))
    return doc


def merge(parts, warn, out_dir=None):
    """parts: [(name, doc)] -> merged doc. warn(msg) is called for each override; with out_dir,
    font paths are made relative to it."""
    first_name, first = parts[0]
    out = {k: first[k] for k in HEAD if k in first}
    origin = {}
    strings = {}
    src_of = {}
    layout = {}
    layout_of = {}
    for name, doc in parts:
        if doc.get("language") != first.get("language"):
            raise SystemExit("%s: language %r, but %s is %r" % (name, doc.get("language"), first_name,
                                                                first.get("language")))
        for key, value in doc.items():
            if key in HEAD or key == "strings":
                continue
            if key == "layout" and isinstance(value, dict):
                for f, v in value.items():
                    if f in layout and layout[f] != v:
                        warn("layout %s: %s overrides %s" % (f, name, layout_of[f]))
                    layout[f] = v
                    layout_of[f] = name
                continue
            if key in ("font", "fonts"):
                other = "fonts" if key == "font" else "font"
                if other in out:
                    warn("%s: %s replaces %s's %s" % (name, key, origin[other], other))
                    del out[other]
            if key in out and out[key] != value:
                warn("%s: %s overrides %s" % (key, name, origin[key]))
            out[key] = value
            origin[key] = name
        for key, text in doc["strings"].items():
            if key in strings:
                if text == strings[key]:
                    continue
                if text == "":
                    warn("%s: empty in %s, keeping the text from %s" % (key, name, src_of[key]))
                    continue
                if strings[key] != "":
                    warn("%s: %s overrides %s" % (key, name, src_of[key]))
            strings[key] = text
            src_of[key] = name
    if layout:
        out["layout"] = layout
    out["strings"] = strings
    if out_dir is not None:
        for key in PATH_KEYS:
            if key in out:
                base = Path(origin[key]).resolve().parent
                single = isinstance(out[key], str)
                paths = [rebase(f, base, out_dir) for f in ([out[key]] if single else out[key])]
                out[key] = paths[0] if single else paths
    return out


# Top-level fields that hold file or pack paths, relative to the language file.
PATH_KEYS = ("font", "fonts", "hires_fonts", "graphics", "hires")


def rebase(font, base, out_dir):
    """A font or pack given as a relative path is relative to its part: make it relative to OUT.
    Bare names (a font id such as "cf2mono8") are left alone."""
    if not isinstance(font, str) or Path(font).is_absolute():
        return font
    if not ("/" in font or font.endswith((".hex8", ".hexhi"))):
        return font
    # Language files are shared between platforms, so always write "/" (Windows reads it too).
    return Path(os.path.relpath(str((base / font).resolve()), str(out_dir))).as_posix()


def coverage(strings, source):
    """-> (rows [(kind, translated, total)], unknown keys)."""
    total = collections.Counter()
    done = collections.Counter()
    for key, e in source.items():
        if not e.get("ja"):
            continue
        total[e["kind"]] += 1
        if strings.get(key):
            done[e["kind"]] += 1
    rows = [(k, done[k], total[k]) for k in sorted(total)]
    unknown = sorted(k for k in strings if k not in source)
    return rows, unknown


def main(argv=None):
    ap = argparse.ArgumentParser(description="merge language files of one language and check the result")
    ap.add_argument("out")
    ap.add_argument("parts", nargs="+")
    ap.add_argument("--source", default=str(ROOT / "work/l10n/ja.json"))
    ap.add_argument("--name", help="the merged pack's name (default: the first part's)")
    ap.add_argument("--no-check", action="store_true", help="do not run check.py on the result")
    ap.add_argument("--quiet", action="store_true", help="pass --quiet to check.py")
    a = ap.parse_args(argv)

    if Path(a.out).resolve() in {Path(p).resolve() for p in a.parts}:
        raise SystemExit("the output must not be one of the parts")
    warnings = []
    doc = merge([(p, load_part(p)) for p in a.parts], warnings.append, Path(a.out).resolve().parent)
    if a.name:
        doc["name"] = a.name
    for w in warnings:
        print("warning: " + w)

    try:
        source = json.loads(Path(a.source).read_text(encoding="utf-8"))["entries"]
    except (OSError, ValueError, KeyError) as e:
        raise SystemExit("%s: %s" % (a.source, e))
    rows, unknown = coverage(doc["strings"], source)
    print("coverage by kind (translated / keys with source text):")
    for kind, n, t in rows:
        print("  %-14s %5d / %-5d %3d%%" % (kind, n, t, 100 * n // t if t else 0))
    n = sum(r[1] for r in rows)
    t = sum(r[2] for r in rows)
    print("  %-14s %5d / %-5d %3d%%" % ("all", n, t, 100 * n // t if t else 0))
    for k in unknown:
        print("error: %s: not in the source" % k)

    Path(a.out).write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("%s: %d strings from %d parts, %d warnings" % (a.out, len(doc["strings"]), len(a.parts), len(warnings)))

    status = 1 if unknown else 0
    sys.stdout.flush()
    if not a.no_check:
        cmd = [sys.executable, str(HERE / "check.py"), a.out, "--source", a.source]
        if a.quiet:
            cmd.append("--quiet")
        status = max(status, subprocess.run(cmd).returncode)
    return status


if __name__ == "__main__":
    sys.exit(main())
