#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Write a copy of a language file with layout members added (docs/l10n.md, "Layout"),
for trying a layout on a pack without editing it, e.g. the stress pseudo-locale:

  tools/l10n/with_layout.py work/l10n/pseudo.json work/l10n/pseudo-menu.json \\
      --set menu.auto=1 [--set prompt.yes_no.yes_x=3 ...] [--layout FILE.json]

--layout FILE: a JSON object merged first; --set KEY=VALUE: VALUE is JSON (a number,
"auto", or an object). Fonts named by relative path keep working when OUT is in the
same folder as the input.
"""
import argparse
import json
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("lang")
    ap.add_argument("out")
    ap.add_argument("--layout", help="a JSON object of layout members")
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE")
    a = ap.parse_args()
    doc = json.loads(Path(a.lang).read_text(encoding="utf-8"))
    lay = dict(doc.get("layout", {}))
    if a.layout:
        lay.update(json.loads(Path(a.layout).read_text(encoding="utf-8")))
    for kv in a.set:
        k, _, v = kv.partition("=")
        try:
            lay[k] = json.loads(v)
        except json.JSONDecodeError:
            lay[k] = v
    doc["layout"] = lay
    Path(a.out).write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("%s: layout %s" % (a.out, json.dumps(lay, ensure_ascii=False)))


if __name__ == "__main__":
    main()
