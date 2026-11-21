#!/usr/bin/env python3
"""Find the string pointer tables in the ROM and dump every string they reference.

Usage:
  tools/extract/text.py [--rom PATH] [--tbl config/charmap.tbl] [--out work/text]
  tools/extract/text.py --decode 0xOFFSET      (decode one string at a ROM offset)

Writes:
  work/text/strings.json   every string: table, group, index, pointer location, ROM offset,
                           raw bytes (hex), decoded text, kind
  work/text/<table>.txt    one readable file per pointer table
  work/text/unreferenced.txt  0x00-terminated strings inside the text banks that no table
                           entry points at (candidates for code-referenced strings)
  work/text/summary.txt    counts by table and kind

Encoding (see docs/formats.md): one byte per glyph for 0x20-0xFF, '01 xx' / '02 xx' for glyphs
0x100+xx / 0x200+xx, 0x00 ends a string, 0x0B breaks a line, other bytes < 0x20 are control
codes (0x08 and 0x0E take one parameter byte).
"""
import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from romlib import CART_BASE, ROOT, WORK, load_rom, u32  # noqa: E402

NULL_PTR = 0xFFFFFFFF


class Table:
    """A Thingy-style table: 'HEX=text', '/HEX=' end token, '*HEX=' line break.
    A value containing %02X takes one parameter byte."""

    def __init__(self, path):
        self.one = {}      # byte -> text
        self.two = {}      # (b0, b1) -> text
        self.arity = {}    # control byte -> number of parameter bytes
        self.end = 0x00
        self.newline = 0x0B
        for line in Path(path).read_text(encoding="utf-8").splitlines():
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            if k.startswith("/"):
                self.end = int(k[1:], 16)
                continue
            if k.startswith("*"):
                self.newline = int(k[1:], 16)
                continue
            if len(k) == 2:
                b = int(k, 16)
                self.one[b] = v
                if "%02X" in v:
                    self.arity[b] = v.count("%02X")
            elif len(k) == 4:
                self.two[(int(k[:2], 16), int(k[2:], 16))] = v
        self.escapes = {k[0] for k in self.two}

    def decode(self, rom, off, limit=2048):
        """Return (text, end_offset, unknown_count). end_offset is the offset of the 0x00."""
        out, unk, o = [], 0, off
        while o < len(rom) and o - off < limit:
            b = rom[o]
            if b == self.end:
                return "".join(out), o, unk
            if b == self.newline:
                out.append("\n")
                o += 1
            elif b in self.escapes:
                t = self.two.get((b, rom[o + 1]))
                if t is None:
                    unk += 1
                    t = f"[{b:02X}{rom[o + 1]:02X}]"
                out.append(t)
                o += 2
            elif b in self.arity:
                n = self.arity[b]
                out.append(self.one[b] % tuple(rom[o + 1:o + 1 + n]))
                o += 1 + n
            else:
                t = self.one.get(b)
                if t is None:
                    unk += 1
                    t = f"[{b:02X}]"
                out.append(t)
                o += 1
        return "".join(out), None, unk + 1

    def decode_menu(self, rom, off):
        """Menu record (likely format, see docs/formats.md):
        [08 ss] 0E a b c 0B, then items of 6 bytes (x, y, up, down, left, right) followed by a
        label ending in 0B, then 00. Returns (items, end_offset) or None if it does not parse."""
        o = off
        prefix = ""
        if rom[o] == 0x08:
            prefix = self.one[0x08] % rom[o + 1]
            o += 2
        if rom[o] != 0x0E or rom[o + 4] != self.newline:
            return None
        head = rom[o + 1:o + 4]
        o += 5
        items = []
        while rom[o] != 0x00:
            if len(items) > 32:
                return None
            nav = list(rom[o:o + 6])
            o += 6
            lab_start = o
            while rom[o] != self.newline:
                if rom[o] == 0x00 or o - lab_start > 64:
                    return None
                o += 2 if rom[o] in self.escapes else 1
            label, _, unk = self.decode(bytes(rom[lab_start:o]) + b"\x00", 0)
            if unk:
                return None
            items.append({"x": nav[0], "y": nav[1], "nav": nav[2:], "label": label})
            o += 1
        if not items:
            return None
        return {"prefix": prefix, "head": head.hex(), "items": items}, o


def is_rom_ptr(v, size):
    return CART_BASE <= v < CART_BASE + size


def find_tables(rom, tbl, min_entries=4):
    """Scan 4-aligned runs of u32 values that are ROM addresses (0xFFFFFFFF allowed as a
    hole). Keep a run when at least 90% of its targets decode cleanly as strings that start
    right after a 0x00 byte (or at a run boundary)."""
    size = len(rom)
    tables = []
    o = 0
    while o <= size - 4:
        v = u32(rom, o)
        if not is_rom_ptr(v, size):
            o += 4
            continue
        start = o
        entries = []
        while o <= size - 4:
            v = u32(rom, o)
            if is_rom_ptr(v, size) or v == NULL_PTR:
                entries.append((o, v))
                o += 4
            else:
                break
        while entries and entries[-1][1] == NULL_PTR:
            entries.pop()
        real = [(loc, v) for loc, v in entries if v != NULL_PTR]
        if len(real) < min_entries:
            continue
        good = 0
        for loc, v in real:
            t = v - CART_BASE
            text, end, unk = tbl.decode(rom, t)
            if end is not None and unk == 0 and (t == 0 or rom[t - 1] == 0x00):
                good += 1
        if good >= 0.9 * len(real) and len({v for _, v in real}) >= min_entries:
            tables.append((start, entries))
    return tables


def split_groups(entries):
    """Split a table at runs of 0xFFFFFFFF holes. Returns list of (group_no, [(loc, v)])."""
    groups, cur = [], []
    for loc, v in entries:
        if v == NULL_PTR:
            if cur:
                groups.append(cur)
                cur = []
            continue
        cur.append((loc, v))
    if cur:
        groups.append(cur)
    return groups


# Sections of the main table at 0x0E0000, by pointer location (end exclusive). Labels come
# from reading the decoded strings (docs/notes-data.md, 2026-11-21).
MAIN_SECTIONS = [
    (0x0E0000, 0x0E0FA0, "system"),          # menus, options, save, link, trade machine
    (0x0E0FA0, 0x0E1F40, "battle"),          # in-battle messages, battle tutorial pages
    (0x0E1F40, 0x0E2710, "card_ability"),    # 425 entries, one per card number
    (0x0E2710, 0x0E2EE0, "card_profile"),    # 425 entries, one per card number
    (0x0E2EE0, 0x0E3070, "names"),           # story character names
    (0x0E3070, 0x0E3200, "rules_help"),      # rule explanation pages
    (0x0E3200, 0x0E3784, "support_hint"),    # "援護の「?」は…つながり" hints
    (0x0E3784, 0x0E61A8, "story"),           # story scenes (dialogue, menus)
]


def classify(text, table, ptr_at):
    if table == 0x0E0000:
        for lo, hi, name in MAIN_SECTIONS:
            if lo <= ptr_at < hi:
                return name
    if table == 0x042EF8:
        return "debug_menu"
    return "other"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rom")
    ap.add_argument("--tbl", default=str(ROOT / "config" / "charmap.tbl"))
    ap.add_argument("--out", default=str(WORK / "text"))
    ap.add_argument("--decode", type=lambda s: int(s, 0))
    a = ap.parse_args()
    rom = load_rom(a.rom)
    tbl = Table(a.tbl)
    if a.decode is not None:
        text, end, unk = tbl.decode(rom, a.decode)
        print(f"0x{a.decode:06X}-0x{(end or 0):06X} unknown={unk}\n{text}")
        return

    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    tables = find_tables(rom, tbl)
    records = []
    covered = set()
    summary = []
    for start, entries in tables:
        name = f"table_{start:06X}"
        lines = []
        groups = split_groups(entries)
        for gi, group in enumerate(groups):
            lines.append(f"===== group {gi} (entries at 0x{group[0][0]:06X}-0x{group[-1][0]:06X}) =====")
            for idx, (loc, v) in enumerate(group):
                t = v - CART_BASE
                menu = None
                if rom[t] == 0x0E or (rom[t] == 0x08 and rom[t + 2] == 0x0E):
                    menu = tbl.decode_menu(rom, t)
                if menu:
                    m, end = menu
                    text = m["prefix"] + "<menu> " + " / ".join(i["label"] for i in m["items"])
                    unk, kind = 0, classify(text, start, loc) + "/menu"
                else:
                    text, end, unk = tbl.decode(rom, t)
                    end = end if end is not None else t
                    kind = "card_name" if start == 0x080000 else classify(text, start, loc)
                covered.update(range(t, end + 1))
                rec = {"table": f"0x{start:06X}", "group": gi, "index": idx,
                       "ptr_at": f"0x{loc:06X}", "rom": f"0x{t:06X}", "cpu": f"0x{v:06X}",
                       "bytes": end - t, "raw": rom[t:end].hex(), "text": text,
                       "unknown": unk, "kind": kind}
                if menu:
                    rec["menu"] = menu[0]
                records.append(rec)
                lines.append(f"[{gi}:{idx} ptr@{loc:06X} -> {t:06X}] {text}")
        (out / f"{name}.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
        summary.append((name, len(entries), sum(1 for _, v in entries if v != NULL_PTR), len(groups)))

    # Unreferenced strings inside the address span the tables point into.
    spans = defaultdict(list)
    for r in records:
        spans[r["table"]].append(int(r["rom"], 16))
    unref = []
    for tname, offs in spans.items():
        lo, hi = min(offs), max(offs)
        o = lo
        while o < hi:
            if o in covered:
                o += 1
                continue
            text, end, unk = tbl.decode(rom, o)
            if end is None:
                o += 1
                continue
            if unk == 0 and end > o:
                unref.append((o, text))
            o = end + 1
    (out / "unreferenced.txt").write_text(
        "\n".join(f"[{o:06X}] {t}" for o, t in unref) + "\n", encoding="utf-8")

    (out / "strings.json").write_text(json.dumps(records, ensure_ascii=False, indent=1), encoding="utf-8")

    def chars(t):
        # count visible characters: tags like <br>/<08:02> count as 0, others as 1
        n, i = 0, 0
        while i < len(t):
            if t[i] == "<":
                j = t.find(">", i)
                if j > 0:
                    i = j + 1
                    continue
            if t[i] != "\n":
                n += 1
            i += 1
        return n

    lines = ["table           entries  strings  groups"]
    for name, n, s, g in summary:
        lines.append(f"{name:15s} {n:7d} {s:8d} {g:7d}")
    uniq = {}
    for r in records:
        uniq.setdefault(r["rom"], r)
    kinds = Counter(r["kind"] for r in uniq.values())
    kchars = Counter()
    for r in uniq.values():
        kchars[r["kind"]] += chars(r["text"])
    lines.append("")
    lines.append(f"pointer entries {len(records)}, distinct strings {len(uniq)}, "
                 f"bytes {sum(r['bytes'] + 1 for r in uniq.values())}, "
                 f"visible chars {sum(kchars.values())}")
    for k, v in kinds.most_common():
        lines.append(f"  {k:13s} strings {v:5d}  chars {kchars[k]:7d}")
    lines.append(f"unknown codes in referenced strings: {sum(r['unknown'] for r in uniq.values())}")
    lines.append(f"unreferenced strings in the text spans: {len(unref)} "
                 f"({sum(chars(t) for _, t in unref)} chars) - see unreferenced.txt")
    (out / "summary.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
