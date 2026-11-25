#!/usr/bin/env python3
"""Make a pseudo-locale language pack from the exported source, to exercise every text path
without a translation (docs/l10n.md, "Pseudo-locale").

  tools/l10n/pseudo.py [--source work/l10n/ja.json] [--out work/l10n/pseudo.json] [--sync]

Every string keeps its structural tags ({speaker}, inserts, prompts, menus, {g:} icons) and
the ideographic spaces the game uses to line labels up; each run of Japanese text between
them becomes made-up Latin text with accented letters, in brackets so a cut-off end shows:

  stress (default)  each run ~40% wider than the Japanese, in words, with a Hangul word now
                    and then (full width, a second script), and numbers in the pack's own
                    format ("numbers": digits with a "," every 3). Long lines wrap; names and
                    labels get clipped. Scripted runs drift from the Japanese timing.
  --sync            each run exactly as many tiles as the Japanese, so the dialogue box pages
                    and reveals the same way and the tests/inputs scripts stay in step with
                    the Japanese game; numbers keep the ROM's digits. For running every script
                    and auditing (tools/l10n/audit.py).

The output names its font by path (third_party/cf2mono8), so it can live in work/. It is
made from the game's text, so it stays in work/ (git ignores it).
"""
import argparse
import hashlib
import json
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cf2text  # noqa: E402
from cf2text import ROOT  # noqa: E402

ACCENTED = "äëïöüÿðøþ"     # lowercase Latin-1 letters CF2 Mono 8 has (all 4 px)
PLAIN = "abcdefghijklmnoprstuvwxyz"
HANGUL = ["한글", "가나", "다라마", "바사"]
FIXED_LABELS = {  # the yes/no labels: the cursor sits at fixed tiles (docs/l10n.md)
    "code.206199": "{col:5}[Yës]{col:12}Nø",
    "code.2061A7": "{col:2}[Yës]{col:7}Nø",
}
IDEOGRAPHIC_SPACE = "\u3000"


def letters(rng, n):
    out = []
    for _ in range(n):
        out.append(rng.choice(ACCENTED) if rng.random() < 0.35 else rng.choice(PLAIN))
    return "".join(out)


def run_sync(rng, tiles):
    """Exactly `tiles` tiles of 4-px letters: '[' + letters + ']'."""
    if tiles <= 0:
        return ""
    n = 2 * tiles
    if n == 2:
        return "[]"
    return "[" + letters(rng, n - 2) + "]"


def run_stress(rng, tiles, chain, hangul=True):
    """Words ~40% wider than `tiles` Japanese tiles."""
    target = int(round(tiles * 8 * 1.4))
    words = []
    while True:
        text = "[" + " ".join(words) + "]"
        w = sum(chain.glyph(c).advance for c in text)
        if w >= target or len(words) > 60:
            return text
        if hangul and words and rng.random() < 0.12:
            words.append(rng.choice(HANGUL))
        else:
            words.append(letters(rng, rng.randint(2, 7)))


def transform(key, ja, charmap, chain, sync):
    rng = random.Random(int(hashlib.sha1(key.encode()).hexdigest()[:8], 16))
    toks = cf2text.parse_tags(ja, charmap)
    out = []
    for t in toks:
        if t[0] != "text":
            out.append(t)
            continue
        # keep ideographic spaces (they line labels up); replace the runs between them
        parts = t[1].split(IDEOGRAPHIC_SPACE)
        for i, part in enumerate(parts):
            if i:
                out.append(("text", IDEOGRAPHIC_SPACE))
            if part:
                tiles = len(part)  # one ROM glyph per tile
                out.append(("text", run_sync(rng, tiles) if sync else run_stress(rng, tiles, chain)))
    return cf2text.format_tags(out, charmap)


def main():
    ap = argparse.ArgumentParser(description="make a pseudo-locale language pack")
    ap.add_argument("--source", default=str(ROOT / "work/l10n/ja.json"))
    ap.add_argument("--out")
    ap.add_argument("--sync", action="store_true", help="same tiles per run as the Japanese (scripts stay in step)")
    a = ap.parse_args()
    out = Path(a.out) if a.out else ROOT / "work/l10n" / ("pseudo-sync.json" if a.sync else "pseudo.json")
    source = json.loads(Path(a.source).read_text(encoding="utf-8"))["entries"]
    charmap = cf2text.Charmap()
    font_path = ROOT / "third_party/cf2mono8/cf2mono8.hex8"
    chain = cf2text.Chain([cf2text.Font(font_path)])
    strings = {}
    for key, e in source.items():
        if e["kind"] == "name_entry":
            continue
        if key in FIXED_LABELS:
            strings[key] = FIXED_LABELS[key]
            continue
        # a fixed-width label (debug labels) keeps its width in both modes
        strings[key] = transform(key, e["ja"], charmap, chain, a.sync or bool(e.get("fixed")))
    import os
    rel = Path(os.path.relpath(font_path, out.parent)).as_posix()
    doc = {
        "format": "cf2-l10n/1",
        "language": "qps-sync" if a.sync else "qps",
        "name": "Pseudo-locale (%s, made-up text)" % ("same width" if a.sync else "40% wider"),
        "fonts": [rel],
        "strings": strings,
    }
    if not a.sync:
        doc["numbers"] = {"digits": "0123456789", "group": ",", "group_size": 3}
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print("%s: %d strings" % (out, len(strings)))


if __name__ == "__main__":
    main()
