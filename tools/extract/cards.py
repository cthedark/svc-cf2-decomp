#!/usr/bin/env python3
"""Dump the card database to work/cards.json (and a readable work/cards.txt).

Layout (docs/formats.md): pointer table at ROM 0x080000, 425 u32 CPU addresses, one per card
number 0-424; each points at a 0x40-byte record (records are contiguous from 0x0806A4).
Card 0 is an all-zero dummy. Card text lives in the main text table at 0x0E0000, indexed by
text id: ability text id = 2000 + n, profile text id = 2500 + n, support hint id = 3200 + n
(characters only, see SUPPORT_HINT_BASE).

Usage: tools/extract/cards.py [--rom PATH] [--tbl config/charmap.tbl]
"""
import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from romlib import CART_BASE, ROOT, WORK, load_rom, u16, u32  # noqa: E402
from text import Table  # noqa: E402

CARD_PTRS = 0x080000
CARD_COUNT = 425
REC_SIZE = 0x40
TEXT_TABLE = 0x0E0000
SUPPORT_HINT_BASE = 3200   # 0x0E3200 / 4; 321 entries (cards 0-320)

ABILITY_KIND = {0: None, 1: "■ activated (freezes the user)", 2: "● passive", 3: "▲ on entering play"}
# Rarity order is inferred from the counts (0 most common) and from the story text, which names
# grades D, C and S. The letters are a guess; the 0-4 order is likely.
RARITY = {0: "D?", 1: "C?", 2: "B?", 3: "A?", 4: "S?"}


def card_class(n):
    """Number ranges, from the names (see docs/formats.md)."""
    if n == 0:
        return "dummy"
    if n <= 160:
        return "character_snk"
    if n <= 320:
        return "character_capcom"
    return "action_or_reaction"


def text_by_id(rom, tbl, tid):
    p = u32(rom, TEXT_TABLE + 4 * tid)
    if p == 0xFFFFFFFF:
        return None
    return tbl.decode(rom, p - CART_BASE)[0]


def parse(rom, tbl):
    cards = []
    for n in range(CARD_COUNT):
        loc = CARD_PTRS + 4 * n
        r = u32(rom, loc) - CART_BASE
        d = rom[r:r + REC_SIZE]
        ability_tid, profile_tid = u16(d, 0x24), u16(d, 0x26)
        c = {
            "no": n,
            "class": card_class(n),
            "record_rom": f"0x{r:06X}",
            "name": tbl.decode(rom, r)[0],
            "ability_name": tbl.decode(rom, r + 0x10)[0],
            "rarity": d[0x20],
            "rarity_guess": RARITY.get(d[0x20]),
            "ability_effect": d[0x22],
            "ability_kind": d[0x23],
            "ability_kind_name": ABILITY_KIND.get(d[0x23]),
            "ability_text_id": ability_tid,
            "profile_text_id": profile_tid,
            "bp": d[0x28] * 100,
            "sp": d[0x29],
            "support": [v for v in (u16(d, 0x2A), u16(d, 0x2C), u16(d, 0x2E)) if v],
            "unk_32": d[0x32],
            "raw_20_33": d[0x20:0x34].hex(" "),
            "ability_text": text_by_id(rom, tbl, ability_tid) if ability_tid else None,
            "profile_text": text_by_id(rom, tbl, profile_tid) if profile_tid else None,
            "support_hint": text_by_id(rom, tbl, SUPPORT_HINT_BASE + n) if n <= 320 else None,
        }
        nonzero_tail = [i for i in range(0x34, REC_SIZE) if d[i]] + [i for i in (0x21, 0x30, 0x31, 0x33) if d[i]]
        if nonzero_tail:
            c["warning"] = f"bytes assumed zero are set at {nonzero_tail}"
        cards.append(c)
    return cards


def checks(cards):
    """Consistency checks that back the layout claims. Returns list of strings."""
    out = []
    ids_ok = all(c["ability_text_id"] in (0, 2000 + c["no"]) and c["profile_text_id"] in (0, 2500 + c["no"])
                 for c in cards)
    out.append(f"text ids follow 2000+n / 2500+n: {ids_ok}")
    by_eff = defaultdict(set)
    for c in cards:
        if c["ability_effect"]:
            by_eff[(c["ability_kind"], c["ability_effect"])].add(c["ability_text"])
    same = sum(1 for v in by_eff.values() if len(v) == 1)
    out.append(f"ability (kind, effect) keys: {len(by_eff)}, with one text each: {same}")
    chars = [c for c in cards if c["class"].startswith("character")]
    acs = [c for c in cards if c["class"] == "action_or_reaction"]
    out.append(f"characters {len(chars)} (bp>0: {sum(1 for c in chars if c['bp'])}), "
               f"action/reaction {len(acs)} (bp>0: {sum(1 for c in acs if c['bp'])})")
    out.append(f"rarity counts {sorted(Counter(c['rarity'] for c in cards[1:]).items())}")
    out.append(f"bp values {sorted(Counter(c['bp'] for c in chars).items())}")
    out.append(f"character sp values {sorted(Counter(c['sp'] for c in chars).items())}")
    out.append(f"ability kinds {sorted(Counter(c['ability_kind'] for c in chars).items())}")
    bad_support = [c["no"] for c in cards for s in c["support"] if not 1 <= s <= 320]
    out.append(f"support entries outside 1-320: {bad_support}")
    warn = [c["no"] for c in cards if "warning" in c]
    out.append(f"records with unexpected non-zero bytes: {warn}")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rom")
    ap.add_argument("--tbl", default=str(ROOT / "config" / "charmap.tbl"))
    a = ap.parse_args()
    rom = load_rom(a.rom)
    tbl = Table(a.tbl)
    cards = parse(rom, tbl)
    WORK.mkdir(exist_ok=True)
    (WORK / "cards.json").write_text(json.dumps(cards, ensure_ascii=False, indent=1), encoding="utf-8")
    lines = []
    for c in cards[1:]:
        sup = ",".join(str(s) for s in c["support"])
        kind = "■●▲"[c["ability_kind"] - 1] if c["ability_kind"] else " "
        lines.append(f"{c['no']:3d} {c['name']:<12s} r{c['rarity']} BP{c['bp']:5d} SP{c['sp']:2d} "
                     f"{kind}{c['ability_effect']:3d} {c['ability_name']:<12s} sup[{sup}] "
                     f"| {(c['ability_text'] or '').replace(chr(10), ' ')}")
    (WORK / "cards.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    for line in checks(cards):
        print(line)
    print(f"wrote {WORK / 'cards.json'} and {WORK / 'cards.txt'}")


if __name__ == "__main__":
    main()
