#!/usr/bin/env python3
"""Export every string Card Fighters 2 shows, for translators.

  tools/l10n/export.py [--rom PATH] [--probe 'work/l10n/probe/*.json'] [--out work/l10n]

Writes (all under work/, which is git-ignored, since they hold the game's text):
  ja.json        the source: one entry per key with the Japanese text (tags, docs/l10n.md),
                 kind, ROM location and the room it must fit
  template.json  a language file with every key and empty targets (docs/l10n.md, format)
  summary.txt    counts by kind and how much of the layout is known

The room ("layout") comes from cf2-l10n-probe runs (tools/l10n/probe_all.sh): for every
draw the probe saw, the area's capacity and row width in tiles. Keys the probe never saw
get the most common layout of their kind, marked "kind default".
Every string is decoded and re-encoded; the export stops if a string does not round-trip.
"""
import argparse
import glob
import hashlib
import json
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cf2text  # noqa: E402
from cf2text import ROOT, TagError  # noqa: E402

CART = 0x200000
TEXT_TABLE, TEXT_SLOTS = 0x0E0000, 6250
CARD_TABLE, CARD_COUNT = 0x080000, 425
DEBUG_TABLE, DEBUG_COUNT = 0x042EF8, 24

# Text id ranges (docs/formats.md, Pointer tables).
TEXT_KINDS = [
    (0, 999, "system"),
    (1000, 1999, "battle"),
    (2000, 2499, "card_text"),
    (2500, 2999, "card_profile"),
    (3000, 3099, "speaker_name"),
    (3100, 3199, "rules_help"),
    (3200, 3552, "support_hint"),
    (3553, 6249, "story"),
]

# Fixed strings inside the program, found by cf2-l10n-probe (draws whose source is in the
# code region) and by reading the renderer (the yes/no labels). length = tiles drawn.
CODE_STRINGS = [
    (0x006199, 13, "prompt_label", "yes/no prompt label, first layout (0x206199): the cursor sits at tiles 5 and 12"),
    (0x0061A7, 10, "prompt_label", "yes/no prompt label, second layout (0x2061A7): the cursor sits at tiles 2 and 7"),
    (0x0196B2, 1, "ui_label", "one-tile label drawn by 0x219669"),
    (0x019706, 2, "ui_label", "two-tile label drawn by 0x2196DE"),
    (0x03B6F9, 1, "ui_label", "one-tile label drawn by 0x23B640 / 0x23B6B0"),
    (0x04E6FA, 1, "ui_label", "one-tile label drawn by 0x24E278"),
    (0x047A56, None, "name_entry", "name entry character grid (0x200E60), 17 tiles per row; selecting a cell "
     "enters that glyph, so it cannot be translated as text (docs/l10n.md)"),
]

# Strings the game builds in RAM from a variable piece and text in the program: a pack
# translates them with {part} where the piece goes (src/game/l10n.cpp kRamFormats; the C++
# matches the RAM bytes against suffix). (key, suffix bytes, area tiles, note)
RAM_FORMATS = [
    ("ram.248FD5", bytes([0xF4, 0xE6, 0xB6]), 13,
     "a deck's label: the deck's name from the save, then the suffix (built by 0x248FD5 at RAM 0x64D6, "
     "drawn by draw_text from tile 0x103, 13 tiles)"),
]

DIALOGUE_CALLERS = {"0x20589A", "0x2058D1", "0x205906"}   # 0x205875, the dialogue box
DIALOGUE_LOOKUPS = {"0x205767", "0x205816"}               # cont_20573D: string_address of a dialogue
CARD_NAME_CALLERS = {"draw_card_name": ".name", "draw_card_ability": ".ability"}


def u32(rom, o):
    return struct.unpack_from("<I", rom, o)[0]


def text_kind(i):
    for lo, hi, name in TEXT_KINDS:
        if lo <= i <= hi:
            return name
    return "other"


class Exporter:
    def __init__(self, rom, charmap):
        self.rom = rom
        self.cm = charmap
        self.entries = {}
        self.spans = []  # (rom start, rom end, key) for mapping probe sources to keys

    def add(self, key, toks, kind, rom_off, end, extra=None):
        e = {"kind": kind, "ja": cf2text.format_tags(toks, self.cm), "rom": "0x%06X" % rom_off,
             "cpu": "0x%06X" % (rom_off + CART), "bytes": end - rom_off}
        if extra:
            e.update(extra)
        self.entries[key] = e
        self.spans.append((rom_off, max(end, rom_off + 1), key))

    def check_roundtrip(self, key, toks, raw, plain=False):
        again = cf2text.parse_tags(cf2text.format_tags(toks, self.cm), self.cm)
        enc = cf2text.encode_plain(again, self.cm) if plain else cf2text.encode_rom(again, self.cm)
        if enc != raw:
            raise SystemExit("%s does not round-trip:\n  rom %s\n  enc %s" % (key, raw.hex(), enc.hex()))

    def main_table(self):
        for i in range(TEXT_SLOTS):
            ptr_at = TEXT_TABLE + 4 * i
            v = u32(self.rom, ptr_at)
            if v == 0xFFFFFFFF:
                continue
            o = v - CART
            toks, end = cf2text.decode(self.rom, o, self.cm)
            key = "text.%d" % i
            self.check_roundtrip(key, toks, self.rom[o:end + 1])
            kind = text_kind(i)
            if any(t[0] == "menu" for t in toks):
                kind += "_menu"
            self.add(key, toks, kind, o, end, {"ptr": "0x%06X" % ptr_at})

    def cards(self):
        for n in range(1, CARD_COUNT):
            rec = u32(self.rom, CARD_TABLE + 4 * n) - CART
            for field, off in (("name", 0x00), ("ability", 0x10)):
                o = rec + off
                if self.rom[o] == 0:
                    continue
                toks, end = cf2text.decode_plain(self.rom, o, self.cm, 16)
                key = "card.%d.%s" % (n, field)
                self.check_roundtrip(key, toks, self.rom[o:end], plain=True)
                self.add(key, toks, "card_" + field, o, end,
                         {"field": "card %d record +0x%02X, 16 bytes" % (n, off)})

    def code_strings(self):
        for o, length, kind, note in CODE_STRINGS:
            if length is None:
                toks, end = cf2text.decode(self.rom, o, self.cm)
                self.check_roundtrip("code", toks, self.rom[o:end + 1])
            else:
                toks, end = cf2text.decode_plain(self.rom, o, self.cm, glyphs=length)
                self.check_roundtrip("code", toks, self.rom[o:end], plain=True)
            extra = {"note": note}
            if length:
                extra["fixed"] = length  # drawn into exactly this many tiles; shorter targets are padded
            self.add("code.%06X" % (o + CART), toks, kind, o, end, extra)

    def debug_labels(self):
        for i in range(DEBUG_COUNT):
            o = u32(self.rom, DEBUG_TABLE + 4 * i) - CART
            toks, end = cf2text.decode_plain(self.rom, o, self.cm, 8)
            self.add("debug.%d" % i, toks, "debug", o, end,
                     {"note": "test menu label (0x242EF8 table), 8 tiles, not shown in normal play", "fixed": 8})

    def ram_formats(self):
        for key, suffix, tiles, note in RAM_FORMATS:
            toks, _ = cf2text.decode_plain(suffix + b"\0", 0, self.cm)
            self.entries[key] = {"kind": "ram_format", "ja": "{part}" + cf2text.format_tags(toks, self.cm),
                                 "note": note, "layout": {"source": "probe", "line": tiles, "tiles": tiles}}

    # --- layout from probe runs -------------------------------------------------------------

    def key_at(self, rom_off):
        # spans are small and not overlapping; a linear scan per distinct source is fine
        for lo, hi, key in self.spans:
            if lo <= rom_off < hi:
                return key, rom_off - lo
        return None, None

    def apply_probe(self, files):
        seen = defaultdict(Counter)       # key -> Counter of (what, capacity, row, window, layout)
        dialogue_ids = set()
        sources = Counter()
        for f in files:
            d = json.load(open(f))
            for r in d["lookups"]:
                if r["caller"] in DIALOGUE_LOOKUPS:
                    dialogue_ids.add(r["id"])
            for r in d["draws"]:
                src = int(r["src"], 16)
                area = (r["capacity"], r["row"], r["window_width"], r["layout"])
                if r["routine"] in CARD_NAME_CALLERS:
                    key = "card.%d%s" % (src, CARD_NAME_CALLERS[r["routine"]])
                    if key in self.entries:
                        seen[key][("name",) + area] += r["count"]
                    sources["card number"] += 1
                    continue
                if not (CART <= src < CART + len(self.rom)):
                    sources["RAM 0x%04X" % (src & 0xFFF0)] += 1
                    continue
                if r["routine"] == "draw_name" and (self.rom[src - CART] == 0 or self.key_at(src - CART)[1]):
                    # the name drawer loops back to its own entry for every character: only
                    # the first entry of a name tells where the name starts
                    continue
                key, at = self.key_at(src - CART)
                if key is None:
                    sources["not exported 0x%06X" % src] += 1
                    continue
                sources["exported"] += 1
                if r["routine"] == "draw_name" and r["caller"] in ("0x20667D", "0x2066B5"):
                    continue  # the card-name drawer's per-character loop; the area is seen above
                what = "dialogue" if r["caller"] in DIALOGUE_CALLERS else ("start" if at == 0 else "part")
                seen[key][(what,) + area] += r["count"]
        for key, c in seen.items():
            self.entries[key]["layout"] = self.layout_of(c)
        for i in dialogue_ids:
            e = self.entries.get("text.%d" % i)
            if e is not None and "layout" not in e:
                e["layout"] = {"dialogue": True, "line": 18, "source": "dialogue lookup seen, window width guess"}
        return sources

    @staticmethod
    def layout_of(c):
        """Observed areas -> the room a translation has. Dialogue: one window row per draw."""
        lay = {"source": "probe"}
        dia = [k for k in c if k[0] == "dialogue"]
        if dia:
            lay["dialogue"] = True
            lay["line"] = min(k[3] for k in dia)   # the window row width (one row per draw)
            lay["lines_per_page"] = sorted({k[4] for k in dia})  # 0x4158: 2 or 3 rows (likely)
        areas = sorted({(k[1], k[2]) for k in c if k[0] in ("start", "name")})
        if areas:
            cap = min(a[0] for a in areas)
            rows = [a[1] for a in areas if a[1]]
            lay["tiles"] = cap
            if rows and min(rows) < cap:
                lay["line"] = min(rows) if "line" not in lay else min(lay["line"], min(rows))
            lay["areas"] = ["%d tiles%s" % (a[0], (", rows of %d" % a[1]) if a[1] else "") for a in areas]
        win = sorted({k[3] for k in c})
        lay["window_width"] = win
        return lay

    def kind_defaults(self):
        by_kind = defaultdict(Counter)
        for e in self.entries.values():
            lay = e.get("layout")
            if lay and lay.get("source") == "probe":
                sig = json.dumps({k: v for k, v in lay.items() if k in ("dialogue", "line", "tiles")}, sort_keys=True)
                by_kind[e["kind"]][sig] += 1
        n = 0
        for e in self.entries.values():
            if "layout" in e or e["kind"] not in by_kind:
                continue
            sig, _ = by_kind[e["kind"]].most_common(1)[0]
            lay = json.loads(sig)
            lay["source"] = "kind default (guess: most common layout of %s seen by the probe)" % e["kind"]
            e["layout"] = lay
            n += 1
        return n

    # --- menus: room per item ---------------------------------------------------------------

    def menu_items(self):
        for e in self.entries.values():
            if not e["kind"].endswith("_menu"):
                continue
            toks = cf2text.parse_tags(e["ja"], self.cm)
            _, items = cf2text.source_lines(toks)
            wins = (e.get("layout") or {}).get("window_width") or [18]
            w = min(wins)
            out = []
            for x, y, n, _ in items:
                # up to the next item on the same row (one tile is left for its cursor), else the row's end
                nxt = [x2 for x2, y2, _, _ in items if y2 == y and x2 > x]
                room = (min(nxt) - 1 - x) if nxt else w - x
                out.append({"x": x, "y": y, "tiles": n, "room": room})
            e["menu_items"] = out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--rom")
    ap.add_argument("--charmap")
    ap.add_argument("--probe", default=str(ROOT / "work/l10n/probe/*.json"))
    ap.add_argument("--out", default=str(ROOT / "work/l10n"))
    a = ap.parse_args()
    rom_path = Path(a.rom) if a.rom else next((ROOT / "rom").glob("*.ngc"))
    rom = rom_path.read_bytes()
    cm = cf2text.Charmap(a.charmap)
    ex = Exporter(rom, cm)
    ex.main_table()
    ex.cards()
    ex.code_strings()
    ex.debug_labels()
    ex.ram_formats()
    files = sorted(glob.glob(a.probe))
    sources = ex.apply_probe(files) if files else Counter()
    defaults = ex.kind_defaults()
    ex.menu_items()

    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    kinds = Counter(e["kind"] for e in ex.entries.values())
    src = {
        "format": "cf2-l10n-source/1",
        "rom": {"file": rom_path.name, "sha1": hashlib.sha1(rom).hexdigest().upper()},
        "note": "Japanese text of the game. Generated from your own ROM; do not share. Tag syntax: docs/l10n.md.",
        "counts": dict(sorted(kinds.items())),
        "entries": ex.entries,
    }
    (out / "ja.json").write_text(json.dumps(src, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    template = {
        "format": "cf2-l10n/1",
        "language": "",
        "name": "",
        "font": "cf2mono8",
        "strings": {k: "" for k in ex.entries},
    }
    (out / "template.json").write_text(json.dumps(template, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")

    lines = ["cf2 l10n export from %s" % rom_path.name, "", "entries by kind:"]
    chars = Counter()
    for e in ex.entries.values():
        toks = cf2text.parse_tags(e["ja"], cm)
        chars[e["kind"]] += sum(len(t[1]) if t[0] == "text" else (1 if t[0] == "g" else 0) for t in toks)
    for k, n in sorted(kinds.items()):
        lines.append("  %-20s %5d  (%6d glyphs)" % (k, n, chars[k]))
    lines.append("  %-20s %5d  (%6d glyphs)" % ("total", len(ex.entries), sum(chars.values())))
    lay = Counter((e.get("layout") or {}).get("source", "unknown").split(" (")[0] for e in ex.entries.values())
    lines.append("")
    lines.append("layout known from: " + ", ".join("%s %d" % kv for kv in lay.most_common()))
    lines.append("probe files: %d; draw sources: %s" % (len(files), ", ".join("%s %d" % kv for kv in sources.most_common())))
    lines.append("kind defaults applied: %d" % defaults)
    (out / "summary.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))


if __name__ == "__main__":
    try:
        main()
    except TagError as e:
        raise SystemExit("error: %s" % e)
