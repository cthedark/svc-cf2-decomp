#!/usr/bin/env python3
"""English picture pack for Card Fighters 2 (work/gfx/en/notes.md).

  python3 tools/gfx/lang/make_en_pack.py [--only ID,...] [--no-pack]

For every Japanese / mixed item of tools/gfx/text_graphics.json listed in SPEC below:
  1. reads the exported item (work/gfx/en/export/<id>/, tools/gfx/export_text_graphics.py);
  2. erases the Japanese lettering inside the item's text area: each row of the area is
     refilled with the row's background (the most common colour per row and x parity, so
     dithered rows stay dithered);
  3. draws the English lettering with our pixel fonts (third_party/cf2mono8, OFL;
     third_party/cf2hi16, OFL; glyph tables in this file) in the colours the original
     lettering used (most common lettering colour = ink, second = shadow / outline);
  4. maps every pixel of an editable cell to the nearest of that cell's 4 palette colours,
     restores locked cells, and checks that no ink was lost in a cell that cannot change;
  5. writes work/gfx/en/src/<id>/ (template + edited PNGs) and builds the pack with
     tools/gfx/pack.py into work/gfx/en/pack/.

A tile that repeats inside one item must get one picture (pack.py). On a scroll plane with
known map cells the other cells of such a tile are split into extra items "<id>#n" that
name the tile by position only (same keys required, so they are active together).
Items of one GROUP (a town map label and the label in its story background) show the same
tiles: the background item copies the town label's tiles.
"""
import argparse
import json
import math
import shutil
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
WORK = ROOT / "work" / "gfx" / "en"  # export/, src/, pack/, reports
sys.path.insert(0, str(ROOT / "tools/gfx"))
sys.path.insert(0, str(HERE))
from gfxlib import decode_tile, encode_tile, rgb12  # noqa: E402
from fontlib import load_hex8, load_hexhi, from_table  # noqa: E402
from groups import GROUP  # noqa: E402

EXP = WORK / "export"
SRC = WORK / "src"
OUT = ROOT / "lang" / "gfx" / "en"
KEY = (255, 0, 255)

M8 = load_hex8()
HI = load_hexhi()

# Our own 3x5 capitals for tiny signs (made for this pack).
TINY = from_table({
    "A": ["###", "# #", "###", "# #", "# #"], "B": ["## ", "# #", "## ", "# #", "## "],
    "C": ["###", "#  ", "#  ", "#  ", "###"], "D": ["## ", "# #", "# #", "# #", "## "],
    "E": ["###", "#  ", "## ", "#  ", "###"], "H": ["# #", "# #", "###", "# #", "# #"],
    "I": ["###", " # ", " # ", " # ", "###"], "L": ["#  ", "#  ", "#  ", "#  ", "###"],
    "N": ["## ", "# #", "# #", "# #", "# #"], "O": ["###", "# #", "# #", "# #", "###"],
    "P": ["###", "# #", "###", "#  ", "#  "], "R": ["## ", "# #", "## ", "# #", "# #"],
    "S": ["###", "#  ", "###", "  #", "###"], "T": ["###", " # ", " # ", " # ", " # "],
    "W": ["# #", "# #", "# #", "###", "# #"], "!": ["#", "#", "#", " ", "#"],
    "U": ["# #", "# #", "# #", "# #", "###"], "G": ["###", "#  ", "# #", "# #", "###"],
    "M": ["# #", "###", "###", "# #", "# #"], "V": ["# #", "# #", "# #", "# #", " # "],
    "Y": ["# #", "# #", " # ", " # ", " # "], "K": ["# #", "# #", "## ", "# #", "# #"],
    "F": ["###", "#  ", "## ", "#  ", "#  "], " ": ["  "], ".": ["", "", "", "", "#"],
}, 5, "tiny3x5")


def bold(font, name):
    g = {}
    for ch, (adv, px) in font.g.items():
        s = set(px) | {(x + 1, y) for x, y in px}
        g[ch] = (adv + (1 if px else 0), sorted(s))
    return type(font)(g, font.height, name)


M8B = bold(M8, "cf2mono8 bold")
HIB = bold(HI, "cf2hi16 bold")
FONTS = {"m8": M8, "m8b": M8B, "hi": HI, "hib": HIB, "tiny": TINY}


def narrow_punct(font):
    """Dots and spaces 2 px wide (cf2mono8 draws them in a 4 px cell)."""
    g = dict(font.g)
    for ch in ".'":
        adv, px = g[ch]
        if px:
            x0 = min(x for x, _ in px)
            g[ch] = (2, [(x - x0, y) for x, y in px])
    g[" "] = (2, [])
    return type(font)(g, font.height, font.name + " narrow")


FONTS["m8n"] = narrow_punct(M8)
from font57 import G as G57  # noqa: E402
FONTS["f57"] = from_table(G57, 7, "own 5x7")


def stretch(font, name, sy=2):
    g = {ch: (adv, [(x, sy * y + k) for x, y in px for k in range(sy)]) for ch, (adv, px) in font.g.items()}
    return type(font)(g, font.height * sy, name)


FONTS["f57t"] = stretch(FONTS["f57"], "own 5x7, double height")
FONTS["f57tb"] = bold(FONTS["f57t"], "own 5x7, double height, bold")
FONTS["f57tbw"] = type(FONTS["f57tb"])({ch: (adv + 1, px) for ch, (adv, px) in FONTS["f57tb"].g.items()}, 14,
                                       "own 5x7, double height, bold, wide")

# --- what to draw ----------------------------------------------------------------------------
# area: [x0, y0, x1, y1) erased (row background); box: where the text is centred (default
# area); lines: list of strings; font; style none|shadow|outline; align c|l; y: top of the
# first line (default: centred); pitch: line pitch; layer.
BTN = dict(edge=True, area=[7, 2, 79, 13], box=[10, 2, 78, 13], fill=[6, 5], font=["f57", "m8"], style="shadow", ink_role="dark")
BTN_LIT = dict(edge=True, area=[6, 1, 78, 12], box=[9, 1, 77, 12], fill=[5, 4], font=["f57", "m8"], style="shadow", ink_role="dark")
BTN_BATTLE = dict(BTN, font="m8")
BTN_BATTLE_LIT = dict(BTN_LIT, font="m8")
BUBBLE = dict(area=[3, 3, 93, 29], font="m8", style="none", align="l", x=6, y=3, pitch=9, case="keep", ink=[0, 0, 0], fill=[90, 11])
STEP = dict(area=[32, 0, 96, 13], fill="key", align="l", x=35, box=[33, 1, 95, 13], font="m8", style="shadow", ink_role="light")
LABEL = dict(area=[4, 3, 60, 13], box=[3, 3, 61, 13], font="m8n", style="none", layer="spr", fill=["col", 2], ink=[255, 255, 255])


def bg_label(dx=8, dy=0):
    return dict(LABEL, area=[4 + dx, 3 + dy, 60 + dx, 13 + dy], box=[3 + dx, 3 + dy, 61 + dx, 13 + dy], layer="p2",
                fill=["col", 2 + dx])


SPEC = {
    "btn.story": dict(BTN, lines=["STORY"]),
    "btn.battle": dict(BTN, lines=["BATTLE"]),
    "btn.deck_work": dict(BTN, lines=["DECK WORK"]),
    "btn.save": dict(BTN, lines=["SAVE"]),
    "btn.story_lit": dict(BTN_LIT, lines=["STORY"]),
    "btn.battle_lit": dict(BTN_LIT, lines=["BATTLE"]),
    "btn.deck_work_lit": dict(BTN_LIT, lines=["DECK WORK"]),
    "btn.save_lit": dict(BTN_LIT, lines=["SAVE"]),
    "btn.free_battle": dict(BTN_BATTLE, lines=["FREE BATTLE"]),
    "btn.link_exhibition": dict(BTN_BATTLE, lines=["LINK EXHIBITION"]),
    "btn.link_deathmatch": dict(BTN_BATTLE, lines=["LINK DEATHMATCH"]),
    "btn.tutorial": dict(BTN_BATTLE, lines=["TUTORIAL"]),
    "btn.glossary": dict(BTN_BATTLE, lines=["GLOSSARY"]),
    "btn.free_battle_lit": dict(BTN_BATTLE_LIT, lines=["FREE BATTLE"]),
    "btn.link_exhibition_lit": dict(BTN_BATTLE_LIT, lines=["LINK EXHIBITION"]),
    "btn.link_deathmatch_lit": dict(BTN_BATTLE_LIT, lines=["LINK DEATHMATCH"]),
    "btn.tutorial_lit": dict(BTN_BATTLE_LIT, lines=["TUTORIAL"]),
    "btn.glossary_lit": dict(BTN_BATTLE_LIT, lines=["GLOSSARY"]),
    "btn.card_menu": dict(BTN, lines=["CARD MENU"]),
    "btn.give_card": dict(BTN, lines=["GIVE A CARD"]),
    "btn.receive_card": dict(BTN, lines=["GET A CARD"]),
    "btn.card_menu_lit": dict(BTN_LIT, lines=["CARD MENU"]),
    "btn.give_card_lit": dict(BTN_LIT, lines=["GIVE A CARD"]),
    "btn.receive_card_lit": dict(BTN_LIT, lines=["GET A CARD"]),
    # help bubbles: Japanese lines -> English (our translation of the bubble's own text)
    "bubble.0": dict(BUBBLE, lines=["Card-battle your way", "through the story!"]),
    "bubble.1": dict(BUBBLE, lines=["Duel past rivals, or", "a friend by link!"]),
    "bubble.2": dict(BUBBLE, lines=["Edit your decks, or", "trade cards with a", "friend by link!"]),
    "bubble.4": dict(BUBBLE, area=[3, 3, 93, 21], lines=["Save your progress", "right now!"]),
    "bubble.5": dict(BUBBLE, lines=["Duel Haruna and co.", "as much as you like!", "No holding back~!"]),
    "bubble.6": dict(BUBBLE, lines=["Duel a friend! The", "winner gets one", "card~!"]),
    "bubble.7": dict(BUBBLE, lines=["Lose, and one card", "is taken from your", "deck~!"]),
    "bubble.8": dict(BUBBLE, lines=["Learn how battles", "work! The basics", "matter most!"]),
    "bubble.9": dict(BUBBLE, lines=["What the battle", "terms mean! Lots", "of text (+_+!)"]),
    "bubble.10": dict(BUBBLE, lines=["Build decks or look", "at your Card Album."]),
    # tutorial step titles
    "tut.step1": dict(STEP, box=[33, 1, 88, 13], lines=["BUILD A DECK"]),
    "tut.step2": dict(STEP, lines=["BATTLE START"]),
    "tut.step3": dict(STEP, box=[33, 1, 88, 13], x=33, lines=["USING THE HAND"]),
    "tut.step4": dict(STEP, box=[33, 1, 80, 13], lines=["ATK/COUNTER"]),
    "tut.step5": dict(STEP, box=[33, 1, 80, 13], lines=["UNITED ATK"]),
    "tut.step6": dict(STEP, lines=["RE CARDS"]),
    "tut.step7": dict(STEP, box=[33, 1, 88, 13], lines=["WHO WINS?"]),
    # town map place labels (and the same tiles in the story backgrounds)
    "town.place_school": dict(LABEL, lines=["CF SCHOOL"]),
    "town.place_park": dict(LABEL, lines=["JOYFUL PARK"]),
    "town.place_duel_room": dict(LABEL, lines=["DUEL ROOM"]),
    "town.place_gof_hideout": dict(LABEL, lines=["C.O.F HIDEOUT"]),
    "town.place_lab": dict(LABEL, lines=["POWERED LAB"]),
    "town.place_muland": dict(LABEL, lines=["MV LAND"]),
    "town.place_church": dict(LABEL, lines=["ROOSTER CH."], hi_lines=["ROOSTER CHURCH"]),
    "town.place_cp_ship": dict(LABEL, lines=["THE CP"]),
    "town.place_vanguard": dict(LABEL, lines=["VANGUARD"]),
    "town.place_lost_world": dict(LABEL, lines=["LOST WORLD"]),
    "town.place_joyjoy": dict(LABEL, font="f57", parts=[dict(lines=["JOY"], box=[8, 3, 32, 13]), dict(lines=["JOY"], box=[32, 3, 56, 13])]),
    "town.place_rooftop": dict(LABEL, lines=["CF ROOFTOP"], hi_lines=["CF SCHOOL ROOF"]),
    "bg.0": dict(bg_label(), lines=["CF SCHOOL"]),
    "bg.1": dict(bg_label(), space=1, lines=["CARD CLUB"]),
    "bg.2": dict(bg_label(), lines=["PRINCIPAL"]),
    "bg.3": dict(bg_label(), lines=["CF ROOFTOP"], hi_lines=["CF SCHOOL ROOF"]),
    "bg.5": dict(bg_label(), lines=["JOYFUL PARK"]),
    "bg.6": dict(bg_label(8, 8), font="f57", parts=[dict(lines=["JOY"], box=[16, 11, 40, 21]), dict(lines=["JOY"], box=[40, 11, 64, 21])]),
    "bg.7": dict(bg_label(), lines=["LOST WORLD"]),
    "bg.8": dict(bg_label(8, 8), lines=["VANGUARD"]),
    "bg.9": dict(bg_label(), lines=["THE CP"]),
    "bg.10": dict(bg_label(), lines=["ROOSTER CH."], hi_lines=["ROOSTER CHURCH"]),
    "bg.11": dict(bg_label(8, 8), lines=["MV LAND"]),
    "bg.12": dict(bg_label(), lines=["POWERED LAB"]),
    "bg.13": dict(bg_label(), lines=["C.O.F HIDEOUT"]),
    "bg.15": dict(bg_label(), lines=["DUEL ROOM"]),
}

def fn_dash(img, orig):
    """font.dash: the long katakana dash (6 px) -> a short dash (4 px) in every colour form."""
    p = img.load()
    for cx in range(0, img.width, 8):
        bg = p[cx, 0]
        for x in (cx + 1, cx + 6):
            p[x, 4] = bg


def fn_plates(texts, font="f57"):
    """rom.win_lose: two grey plates with a two-kanji word each -> English words."""
    def f(img, orig):
        p = img.load()
        po = orig.load()
        cols = Counter(po[x, y] for x in range(img.width) for y in range(img.height) if po[x, y] != KEY)
        plate = max(cols, key=lum)
        ink = min(cols, key=lum)
        fnt = FONTS[font]
        for i, t in enumerate(texts):
            x0, x1 = 40 * i, 40 * i + 40
            for y in range(img.height):
                for x in range(x0, x1):
                    if po[x, y] != KEY:
                        p[x, y] = plate
            w = fnt.width(t)
            ox = x0 + (40 - w) // 2
            for x, y in fnt.ink(t):
                p[ox + x, y] = ink
    return f


def fn_sign(text):
    """town.sign_shop: the tiny yellow sign on the town map building (3x5 letters)."""
    def f(img, orig):
        p = img.load()
        bg = p[3, 1]
        ink = p[2, 2]
        for y in range(2, 7):
            for x in range(2, 24):
                p[x, y] = bg
        w = TINY.width(text)
        ox = 2 + (22 - w) // 2
        for x, y in TINY.ink(text):
            p[ox + x, 2 + y] = ink
    return f


SPEC.update({
    "font.dash": dict(area=[0, 0, 0, 0], fn=fn_dash, layer="font"),
    "rom.win_lose": dict(area=[0, 0, 0, 0], fn=fn_plates(["WIN", "LOSE"]), layer="rom"),
    "town.sign_shop": dict(area=[0, 0, 0, 0], fn=fn_sign("LOST W"), layer="p2"),
    "duel.first_attack": dict(area=[0, 0, 80, 18], fill="key", font="hib", style="none", lines=["FIRST"],
                              box=[0, 1, 80, 18], shear=0.35, ink=[0, 187, 187]),
    "duel.first_attack_b": dict(area=[0, 0, 80, 18], fill="key", font="hib", style="none", lines=["FIRST"],
                                box=[0, 1, 80, 18], shear=0.35, ink=[0, 187, 187]),
    "duel.second_attack": dict(area=[0, 0, 80, 18], fill="key", font="hib", style="none", lines=["SECOND"],
                               box=[0, 1, 80, 18], shear=0.35, ink=[0, 187, 187]),
    "duel.second_attack_b": dict(area=[8, 24, 80, 42], fill="key", font="hib", style="none", lines=["SECOND"],
                                 box=[8, 25, 80, 42], shear=0.35, ink=[0, 187, 187]),
    "title.logo": dict(layer="p2", area=[3, 25, 98, 48], fill="key",
                       erase_also={"p1": [3, 25, 98, 48], "p1b": [95, 22, 127, 48], "p2b": [98, 25, 126, 48]},
                       font="f57tb", style="outline", lines=["CARD FIGHTERS"], box=[3, 25, 95, 48],
                       ink=["px", 8, 30], shade=["px", 5, 30]),
})

# Help bubbles that no screen sample of the inventory holds (or only a slice of): drawn from
# their ROM tiles (12 x 4 tiles each, 0x300 bytes apart from 0x0CF1D9; read from the ROM's own
# lettering, viewed at 4x: work/gfx/en/tmp/rom_b*.png). Only tiles whose 16 bytes occur once in
# the ROM's graphics change (solo: replaced whenever loaded); the plain white and frame tiles
# every bubble shares stay as they are, so the text must stay in the cells that had Japanese.
ROM_BUBBLES = {
    3: ["Use shops and more", "via the terminal!"],
    11: ["Give a friend cards.", "Up to 6 kinds, so", "be careful, okay?"],
    12: ["Get cards from a", "friend."],
    13: ["Trade cards at the", "shop."],
    14: ["You can use the", "Trade Machine."],
    15: ["Connects to \"CAPCOM", "VS. SNK 2\" (DC)."],
    16: ["Go dowsing with the", "wireless unit."],
    17: ["Sorry~! You don't", "have enough cards~!"],
    18: ["You have no \"ESP\"", "AC Card, so you", "can't use this."],
}


def rom_bubbles(report, hires_dir=None):
    from gfxlib import RomIndex, load_rom, tile_key
    rom = load_rom(next((ROOT / "rom").glob("*.ngc")))
    rix = RomIndex(rom)
    items = []
    for n, lines in sorted(ROM_BUBBLES.items()):
        base = 0x0CF1D9 + 0x300 * n
        raw = [bytes(rom[base + 16 * i: base + 16 * i + 16]) for i in range(48)]
        px = [[0] * 96 for _ in range(32)]
        for i, b in enumerate(raw):
            t = decode_tile(b)
            for y in range(8):
                for x in range(8):
                    px[(i // 12) * 8 + y][(i % 12) * 8 + x] = t[y][x]
        new = [row[:] for row in px]
        for y in range(3, 29):
            for x in range(3, 93):
                if new[y][x] == 3:
                    new[y][x] = 1
        ink = set()
        for li, l in enumerate(lines):
            top = min(y for _, y in M8.ink("A"))
            for x, y in M8.ink(l):
                ink.add((8 + x, 3 + 9 * li + y - top))
        for x, y in ink:
            new[y][x] = 3
        tiles, lost = [], 0
        want = defaultdict(set)
        for i, b in enumerate(raw):
            tx, ty = (i % 12) * 8, (i // 12) * 8
            want[b].add(encode_tile([new[ty + y][tx:tx + 8] for y in range(8)]))
        for i, b in enumerate(raw):
            tx, ty = (i % 12) * 8, (i // 12) * 8
            t = [new[ty + y][tx:tx + 8] for y in range(8)]
            enc = encode_tile(t)
            if enc == b:
                continue
            k = tile_key(b)
            k = "%016x" % k if isinstance(k, int) else k
            if b.count(b[0]) == len(b) or len(want[b]) > 1:
                lost += sum(1 for (x, y) in ink if tx <= x < tx + 8 and ty <= y < ty + 8)
                continue
            if any(t_["key"] == k for t_ in tiles):
                continue
            tile = dict(key=k, data=enc.hex())
            if len(rix.find(b)) == 1:
                tile["solo"] = True
            tiles.append(tile)
        keys_all = sorted({("%016x" % tile_key(b)) for b in raw})
        changed = {t_["key"] for t_ in tiles}
        req = [k for k in keys_all if k not in changed]
        iid = "rombubble.%d" % n
        letter = set()
        for i, b in enumerate(raw):
            tx, ty = (i % 12) * 8, (i // 12) * 8
            if all(0x0CF1D9 <= o < 0x0D2AD9 for o in rix.find(b)) and \
                    any(px[y][x] == 3 for y in range(max(3, ty), min(29, ty + 8)) for x in range(max(3, tx), min(93, tx + 8))):
                letter.add("%016x" % tile_key(b))
        report.append(dict(id=iid, rom="0x%06X" % base, tiles=len(tiles), lettering_keys=sorted(letter),
                           problems=["%d ink pixels in shared tiles (not drawn)" % lost] if lost else []))
        it = dict(id=iid, tiles=tiles, require=req,
                  min_tiles=max(1, math.ceil(0.75 * (len(tiles) + len(req)))))
        if hires_dir is not None and tiles:
            import numpy as np
            sys.path.insert(0, str(ROOT / "tools/hires"))
            from hireslib import write_index_png
            er = [row[:] for row in px]
            for y in range(3, 29):
                for x in range(3, 93):
                    if er[y][x] == 3:
                        er[y][x] = 1
            big = np.kron(np.array(er, dtype=np.uint8), np.ones((HS, HS), dtype=np.uint8))
            k = HS // 2
            for li, l in enumerate(lines):
                oy = (3 + 9 * li) * HS - min(y for _, y in HI.ink("A")) * k
                for gx, gy in HI.ink(l):
                    big[oy + gy * k: oy + gy * k + k, 8 * HS + gx * k: 8 * HS + gx * k + k] = 3
            strips = []
            for t_ in tiles:
                i = next(i for i, b in enumerate(raw) if "%016x" % tile_key(b) == t_["key"])
                tx, ty = (i % 12) * 8 * HS, (i // 12) * 8 * HS
                strips.append(big[ty:ty + 8 * HS, tx:tx + 8 * HS])
            name = "%s@%dx.png" % (iid, HS)
            write_index_png(hires_dir / name, np.hstack(strips))
            it["hires"] = dict(scale=HS, image=name)
            for j, t_ in enumerate(tiles):
                t_["at"] = [j, 0]
        items.append(it)
        # preview
        im = Image.new("RGB", (96, 32))
        pp = im.load()
        cols = [(255, 0, 255), (255, 255, 255), (119, 119, 119), (0, 0, 0)]
        for i, b in enumerate(raw):
            tx, ty = (i % 12) * 8, (i // 12) * 8
            changed = any(t["key"] == ("%016x" % tile_key(b)) for t in tiles)
            for y in range(8):
                for x in range(8):
                    pp[tx + x, ty + y] = cols[(new if changed else px)[ty + y][tx + x]]
        (SRC / iid).mkdir(parents=True, exist_ok=True)
        im.save(SRC / iid / "preview.png")
    return items


TITLE_SPRITES = ["4b78da136a2fdd05", "612b38c17fa5cc55", "1d16168475780695", "ba1a95a1c8627833",
                 "06829b8004a41180", "1d3acb49f1dc969d", "c834e9b502a137e2", "a76e62a70c4311f5",
                 "1a9bcf971ca0aa27"]

# Items left as they are (reason in notes.md).
SKIP = {}


HIRES_SRC = {}
HS = 4                      # hi-res art scale
HIRES_KINDS = ("btn.", "bubble.", "tut.", "town.place", "bg.")


def hires_text(spec, big, ink, shade):
    """Draw spec's text into the S x big RGB picture with cf2hi16 (2 art pixels per font
    pixel at S = 4, the font's own scale 2)."""
    parts = spec.get("parts") or [{}]
    p = big.load()
    W, H = big.size
    k = HS // 2
    boldx = spec["font"] in ("m8b", "f57", "f57t", "f57tb", "hib") or (
        isinstance(spec["font"], list) and spec.get("_font", "").startswith("own"))
    for part in parts:
        sp = dict(spec, **part)
        lines = [l.upper() if sp.get("case", "upper") == "upper" else l for l in sp.get("hi_lines", sp["lines"])]
        x0, y0, x1, y1 = [v * HS for v in sp.get("box", sp["area"])]
        style = sp.get("style", "none")
        ys = [y for l in lines for _, y in HI.ink(l)]
        top, bot = min(ys), max(ys)
        pitch = sp.get("pitch", None)
        pts = set()
        for i, l in enumerate(lines):
            w = HI.width(l) * k + (k if boldx else 0)
            if pitch:
                oy = sp["y"] * HS + i * pitch * HS - min(y for _, y in HI.ink("A")) * k
            else:
                th = (bot - top + 1) * k * len(lines)
                oy = y0 + (y1 - y0 - th) // 2 - top * k
            if sp.get("align", "c") == "l":
                ox = sp.get("x", sp.get("box", sp["area"])[0]) * HS
            else:
                ox = x0 + (x1 - x0 - w) // 2
            for gx, gy in HI.ink(l):
                for dx in range(k + (k if boldx else 0)):
                    for dy in range(k):
                        pts.add((ox + gx * k + dx, oy + gy * k + dy))
        ring = set()
        if style == "shadow":
            ring = {(x + k, y + k) for x, y in pts} - pts
        elif style == "outline":
            ring = {(x + dx, y + dy) for x, y in pts for dx in range(-k, k + 1) for dy in range(-k, k + 1)} - pts
        for (x, y) in ring:
            if 0 <= x < W and 0 <= y < H:
                p[x, y] = shade
        for (x, y) in pts:
            if 0 <= x < W and 0 <= y < H:
                p[x, y] = ink
        allpts = pts | ring
    return (min(x for x, _ in allpts), max(x for x, _ in allpts))


def hires_items(doc, outdir):
    """Add cf2-gfx/2 hi-res art (S = 4, 2-bit index PNG strips) to the lettering items."""
    sys.path.insert(0, str(ROOT / "tools/hires"))
    import numpy as np
    from hireslib import write_index_png
    n = 0
    byid = {it["id"]: it for it in doc["items"]}
    for iid, h in HIRES_SRC.items():
        if not iid.startswith(HIRES_KINDS):
            continue
        tpl, spec = h["tpl"], h["spec"]
        big = h["erased"].resize((h["erased"].width * HS, h["erased"].height * HS), Image.NEAREST)
        hx0, hx1 = hires_text(spec, big, h["ink"], h["shade"])
        if "hi_lines" in spec:
            base = next((x for x in doc["items"] if x["id"] == iid), None)
            ok_keys = {t["key"] for t in base["tiles"]} if base else set()
            ok_cells = {(c["x"] // 8, c["y"] // 8) for c in tpl["cells"] if c["layer"] == h["layer"] and
                        (c["key"] in ok_keys or (c["key"], tuple(c.get("vcell") or ())) in set(h["extras"]))}
            plain = h["erased"].resize(big.size, Image.NEAREST).load()
            bq = big.load()
            bad = any(bq[x, y] != plain[x, y] and (x // (8 * HS), y // (8 * HS)) not in ok_cells
                      for y in range(big.height) for x in range(big.width))
            if bad:
                print("   %s: hi-res wording reaches cells the pack does not replace; native wording used" % iid)
                spec = dict(spec)
                spec.pop("hi_lines")
                big = h["erased"].resize(big.size, Image.NEAREST)
                hires_text(spec, big, h["ink"], h["shade"])
        bp = big.load()
        extra_cells = set(h["extras"])
        cells = [c for c in tpl["cells"] if c["layer"] == h["layer"]]

        def art(c):
            pal = [KEY] + [rgb12(v) for v in c["palette"][1:]]
            a = np.zeros((8 * HS, 8 * HS), dtype=np.uint8)
            for y in range(8 * HS):
                for x in range(8 * HS):
                    X, Y = c["x"] * HS + x, c["y"] * HS + y
                    if X < big.width and Y < big.height:
                        a[y, x] = nearest(bp[X, Y], pal)
            if c["vflip"]:
                a = a[::-1]
            if c["hflip"]:
                a = a[:, ::-1]
            return a

        for it in [x for x in doc["items"] if x["id"] == iid or
                   (x["id"].startswith(iid + "#") and x["id"][len(iid) + 1:].isdigit())]:
            strips = []
            for t in it["tiles"]:
                if "cells" in t and it["id"] != iid:
                    cs = [c for c in cells if c["key"] == t["key"] and c.get("vcell") and
                          list(c["vcell"]) in t["cells"]]
                else:
                    cs = [c for c in cells if c["key"] == t["key"] and
                          (t["key"], tuple(c.get("vcell") or ())) not in extra_cells]
                if not cs:
                    cs = [c for c in cells if c["key"] == t["key"]]
                strips.append(art(cs[0]))
            if not strips:
                continue
            img = np.hstack(strips)
            name = "%s@%dx.png" % (it["id"].replace("#", "_"), HS)
            write_index_png(outdir / name, img)
            it["hires"] = dict(scale=HS, image=name)
            for i, t in enumerate(it["tiles"]):
                t["at"] = [i, 0]
            n += 1
    doc["format"] = "cf2-gfx/2"
    return n


def lum(c):
    return 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]


def orient(px, hflip, vflip):
    if vflip:
        px = px[::-1]
    if hflip:
        px = [row[::-1] for row in px]
    return px


def text_ink(spec, font):
    """Ink pixel set and size of the spec's lines laid out (pen at 0, 0)."""
    lines = spec["lines"]
    if spec.get("case", "upper") == "upper":
        lines = [l.upper() for l in lines]
    pitch = spec.get("pitch", font.height)
    ink = set()
    lay = []
    for i, l in enumerate(lines):
        miss = [ch for ch in l if ch not in font.g]
        if miss:
            raise SystemExit("%s: font %s has no %r" % (spec["_id"], font.name, miss))
        lay.append((l, font.width(l), i * pitch))
    return lay


def render(spec, img, ink_c, shade_c):
    """Draw spec's text into img (RGB). Returns the set of pixels written."""
    names = spec["font"] if isinstance(spec["font"], list) else [spec["font"]]
    bx0, _, bx1, _ = spec.get("box", spec["area"])
    for nm in names:
        font = FONTS[nm]
        lines = [l.upper() if spec.get("case", "upper") == "upper" else l for l in spec["lines"]]
        if max(font.width(l) for l in lines) + 1 <= bx1 - bx0:
            break
    spec["_font"] = font.name
    if "space" in spec:
        g = dict(font.g)
        g[" "] = (spec["space"], [])
        font = type(font)(g, font.height, font.name)
    lay = text_ink(spec, font)
    x0, y0, x1, y1 = spec.get("box", spec["area"])
    style = spec.get("style", "none")
    pad = 1 if style in ("shadow", "outline") else 0
    allpx = []
    for l, w, dy in lay:
        allpx += [(x, y + dy, l, w) for x, y in font.ink(l)]
    ys = [p[1] for p in allpx]
    top, bot = min(ys), max(ys)
    th = bot - top + 1 + pad
    if "y" in spec:
        oy = spec["y"] - (0 if spec.get("case") == "keep" else 0)
        oy -= min(y for x, y in font.ink("A"))
    else:
        oy = y0 + (y1 - y0 - th) // 2 - top + (1 if style == "outline" else 0)
    pts = set()
    for l, w, dy in lay:
        if spec.get("align", "c") == "l":
            ox = spec.get("x", x0)
        else:
            ox = x0 + (x1 - x0 - w - pad) // 2 + (1 if style == "outline" else 0)
        for x, y in font.ink(l):
            pts.add((ox + x, oy + dy + y))
    if spec.get("shear"):
        cy = sum(y for _, y in pts) / len(pts)
        pts = {(x + int(round((cy - y) * spec["shear"])), y) for x, y in pts}
    W, H = img.size
    p = img.load()
    written = set()
    ring = set()
    if style == "shadow":
        ring = {(x + 1, y + 1) for x, y in pts} - pts
    elif style == "outline":
        ring = {(x + dx, y + dy) for x, y in pts for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - pts
    for (x, y) in ring:
        if 0 <= x < W and 0 <= y < H:
            p[x, y] = shade_c
            written.add((x, y))
    for (x, y) in pts:
        if 0 <= x < W and 0 <= y < H:
            p[x, y] = ink_c
            written.add((x, y))
    out = [q for q in pts | ring if not (0 <= q[0] < W and 0 <= q[1] < H)]
    return written, out, (min(x for x, _ in pts), oy + top, max(x for x, _ in pts), oy + bot)


def erase(img, area, fill=None):
    """Refill the area row by row with its background; returns (lettering colours Counter)."""
    p = img.load()
    x0, y0, x1, y1 = area
    letters = Counter()
    if isinstance(fill, list) and fill and fill[0] == "col":
        X = fill[1]
        for y in range(y0, y1):
            for x in range(x0, x1):
                bg = p[X + ((x - X) % 2), y]
                if p[x, y] != bg:
                    letters[p[x, y]] += 1
                    p[x, y] = bg
        return letters
    if fill is not None:
        bg = KEY if fill == "key" else p[fill[0], fill[1]]
        for y in range(y0, y1):
            for x in range(x0, x1):
                if p[x, y] != bg:
                    letters[p[x, y]] += 1
                    p[x, y] = bg
        return letters
    for y in range(y0, y1):
        for par in (0, 1):
            xs = [x for x in range(x0, x1) if x % 2 == par]
            if not xs:
                continue
            bg = Counter(p[x, y] for x in xs).most_common(1)[0][0]
            for x in xs:
                if p[x, y] != bg:
                    letters[p[x, y]] += 1
                    p[x, y] = bg
    return letters


def nearest(c, pal):
    """Index of the palette colour nearest to c (pal[0] = KEY = transparent)."""
    if c == KEY:
        return 0
    best = min(range(1, 4), key=lambda i: sum((a - b) ** 2 for a, b in zip(c, pal[i])))
    return best


def build_item(iid, spec, tpl, group_tiles, report):
    spec = dict(spec, _id=iid)
    layer = spec.get("layer", tpl["layers"][0])
    imgs = {l: Image.open(EXP / iid / ("%s.png" % l)).convert("RGB") for l in tpl["layers"]}
    orig = {l: im.copy() for l, im in imgs.items()}
    img = imgs[layer]
    ax0, ay0, ax1, ay1 = spec["area"]
    if ax1 > img.width or ay1 > img.height:
        raise SystemExit("%s: area %s outside %dx%d" % (iid, spec["area"], img.width, img.height))
    for l2, a2 in spec.get("erase_also", {}).items():
        erase(imgs[l2[:2]], a2, "key")
    letters = erase(img, spec["area"], spec.get("fill"))
    if spec.get("edge"):
        # buttons: the lettering can run into the slanted right edge; clear up to the edge pair
        pe = img.load()
        bgc = pe[spec["fill"][0], spec["fill"][1]]
        for y in range(spec["area"][1], spec["area"][3]):
            xs = [x for x in range(img.width) if pe[x, y] != KEY]
            if xs:
                for x in range(spec["area"][2], max(xs) - 1):
                    if pe[x, y] != bgc:
                        letters[pe[x, y]] += 1
                        pe[x, y] = bgc
    for k in ("ink", "shade"):
        if isinstance(spec.get(k), list) and spec[k][0] == "px":
            spec[k] = list(orig[layer].load()[spec[k][1], spec[k][2]])
    if spec.get("fn"):
        spec["fn"](img, orig[layer])
    lettering_keys = set()
    for c in tpl["cells"]:
        po, pe = orig[c["layer"]].load(), imgs[c["layer"]].load()
        if any(po[c["x"] + x, c["y"] + y] != pe[c["x"] + x, c["y"] + y]
                                       for y in range(8) for x in range(8)
                                       if c["x"] + x < img.width and c["y"] + y < img.height):
            lettering_keys.add(c["key"])
    cols = [c for c, _ in letters.most_common()]
    cols = [c for c in cols if c != KEY]
    role = spec.get("ink_role", "most")
    if role == "dark":
        cols = sorted(cols[:2], key=lum)
    elif role == "light":
        cols = sorted(cols[:2], key=lum, reverse=True)
    if spec.get("ink"):
        ink_c = tuple(spec["ink"])
    else:
        ink_c = cols[0] if cols else (255, 255, 255)
    if spec.get("shade"):
        shade_c = tuple(spec["shade"])
    else:
        shade_c = cols[1] if len(cols) > 1 else ink_c
    erased = img.copy()
    if "parts" in spec:
        written, outside, bb = set(), [], []
        for part in spec["parts"]:
            w_, o_, b_ = render(dict(spec, **part), img, ink_c, shade_c)
            written |= w_
            outside += o_
            bb.append(b_)
        bbox = (min(b[0] for b in bb), min(b[1] for b in bb), max(b[2] for b in bb), max(b[3] for b in bb))
    elif spec.get("lines"):
        written, outside, bbox = render(spec, img, ink_c, shade_c)
    else:
        written, outside, bbox = set(), [], None
    rep = dict(font=spec.get("_font"), id=iid, ink=ink_c, shade=shade_c, bbox=bbox, problems=[])
    if outside:
        rep["problems"].append("%d text pixels outside the item" % len(outside))
    cells = tpl["cells"]
    uses = defaultdict(list)
    for c in cells:
        uses[c["key"]].append(c)
    # per cell: new indices (screen orientation)
    new_idx = {}
    for c in cells:
        pal = [KEY] + [rgb12(v) for v in c["palette"][1:]]
        o = orient(decode_tile(bytes.fromhex(c["orig"])), c["hflip"], c["vflip"])
        src = imgs[c["layer"]].load()
        t = [[0] * 8 for _ in range(8)]
        changed = False
        for y in range(8):
            for x in range(8):
                X, Y = c["x"] + x, c["y"] + y
                if 0 <= X < tpl["width"] and 0 <= Y < tpl["height"]:
                    want = src[X, Y]
                    # keep the original index where its colour is what we want (duplicates)
                    if o[y][x] and pal[o[y][x]] == want or (want == KEY and o[y][x] == 0):
                        t[y][x] = o[y][x]
                    else:
                        t[y][x] = nearest(want, pal)
                else:
                    t[y][x] = o[y][x]
                if t[y][x] != o[y][x]:
                    changed = True
        new_idx[id(c)] = (t, changed, o)
    # group: copy the tiles another item of the group already made
    for c in cells:
        if id(c) in new_idx and c["key"] in group_tiles and c["editable"]:
            gt = orient(group_tiles[c["key"]], c["hflip"], c["vflip"])
            new_idx[id(c)] = (gt, True, new_idx[id(c)][2])
    # decide per key
    extras = []          # (key, tile-oriented indices, [plane, cell])
    final = {}           # key -> tile-oriented indices
    lost = 0
    for k, cs in uses.items():
        cs = [c for c in cs if id(c) in new_idx]
        if not cs:
            continue
        versions = [orient(new_idx[id(c)][0], c["hflip"], c["vflip"]) for c in cs]
        if not any(new_idx[id(c)][1] for c in cs):
            continue
        if not cs[0]["editable"]:
            for c, v in zip(cs, versions):
                b = bytes.fromhex(c["orig"])
                if new_idx[id(c)][1] and c.get("vcell") and b.count(b[0]) == len(b):
                    # a one-colour tile at a known map cell: drawn there by position only
                    extras.append((k, v, c["vcell"]))
                    rep.setdefault("uniform_cells", 0)
                    rep["uniform_cells"] += 1
                elif new_idx[id(c)][1]:
                    lost += 1
                    rep["problems"].append("locked cell (%d,%d) changed" % (c["x"], c["y"]))
            continue
        first = versions[0]
        # choose the version with the most ink change as the main one
        if all(v == first for v in versions):
            final[k] = first
            continue
        pos = all(c.get("vcell") for c in cs)
        if pos:
            final[k] = versions[0]
            for c, v in zip(cs[1:], versions[1:]):
                if v != versions[0]:
                    extras.append((k, v, c["vcell"]))
        else:
            # a sprite / background tile repeated inside the item: one picture only.
            # Prefer the version identical to the original (keeps the item clean) unless
            # all differ; report it.
            origs = [orient(new_idx[id(c)][2], c["hflip"], c["vflip"]) for c in cs]
            same = [v for v, o in zip(versions, origs) if v == o]
            final[k] = versions[0]
            rep["problems"].append("tile %s repeated %d times in the item with different pictures "
                                   "(no map cell to key them apart)" % (k, len(cs)))
    if lost:
        rep["problems"].append("%d locked cells would have changed (ink lost)" % lost)
    # write the edited PNG(s): every cell drawn from final / its original
    d = SRC / iid
    if d.exists():
        shutil.rmtree(d)
    d.mkdir(parents=True)
    shutil.copyfile(EXP / iid / "template.json", d / "template.json")
    for l in tpl["layers"]:
        im = Image.new("RGB", (tpl["width"], tpl["height"]), KEY)
        p = im.load()
        for c in cells:
            if c["layer"] != l:
                continue
            pal = [KEY] + [rgb12(v) for v in c["palette"][1:]]
            t = final.get(c["key"]) if c["editable"] else None
            if t is None:
                t = decode_tile(bytes.fromhex(c["orig"]))
            t = orient(t, c["hflip"], c["vflip"])
            for y in range(8):
                for x in range(8):
                    X, Y = c["x"] + x, c["y"] + y
                    if 0 <= X < tpl["width"] and 0 <= Y < tpl["height"]:
                        p[X, Y] = pal[t[y][x]] if t[y][x] else KEY
        im.save(d / ("%s.png" % l))
    # preview: every cell as it will show (its own version, extras included)
    pv = Image.new("RGB", (tpl["width"], tpl["height"]), KEY)
    pp = pv.load()
    extra_at = {(k, tuple(cell)): v for k, v, cell in extras}
    for c in cells:
        if c["layer"] != layer:
            continue
        pal = [KEY] + [rgb12(v) for v in c["palette"][1:]]
        t = None
        if c.get("vcell") and (c["key"], tuple(c["vcell"])) in extra_at:
            t = extra_at[(c["key"], tuple(c["vcell"]))]
        elif c["editable"]:
            t = final.get(c["key"])
        if t is None:
            t = decode_tile(bytes.fromhex(c["orig"]))
        t = orient(t, c["hflip"], c["vflip"])
        for y in range(8):
            for x in range(8):
                X, Y = c["x"] + x, c["y"] + y
                if 0 <= X < tpl["width"] and 0 <= Y < tpl["height"]:
                    pp[X, Y] = pal[t[y][x]] if t[y][x] else KEY
    pv.save(d / "preview.png")
    # what remains of the original lettering: erased pixels that could not change
    HIRES_SRC[iid] = dict(spec=spec, erased=erased, bbox=bbox, ink=ink_c, shade=shade_c, tpl=tpl, layer=layer,
                          extras=[(k, tuple(c)) for k, v, c in extras])
    rep["extras"] = len(extras)
    rep["lettering_keys"] = sorted(lettering_keys)
    rep["changed_keys"] = len(final)
    report.append(rep)
    return final, extras


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="")
    ap.add_argument("--no-pack", action="store_true")
    ap.add_argument("--min-frac", type=float, default=0.5)
    ap.add_argument("--out", default=str(ROOT / "lang" / "gfx" / "en"))
    ap.add_argument("--hires", action=argparse.BooleanOptionalAction, default=True,
                    help="add cf2-gfx/2 hi-res art (S = 4); --no-hires for native art only")
    a = ap.parse_args()
    globals()["OUT"] = Path(a.out)
    only = set(a.only.split(",")) if a.only else None
    order = sorted(SPEC, key=lambda i: (0 if i.startswith("town.") else 1, i))
    group_tiles = defaultdict(dict)
    report, extras_all, dirs = [], {}, []
    for iid in order:
        if only and iid not in only:
            continue
        tpl = json.loads((EXP / iid / "template.json").read_text())
        g = GROUP.get(iid, iid)
        final, extras = build_item(iid, SPEC[iid], tpl, group_tiles[g], report)
        group_tiles[g].update(final)
        if extras:
            extras_all[iid] = extras
        dirs.append(str(SRC / iid))
    for r in report:
        flag = "!!" if r["problems"] else "  "
        print("%s %-26s ink %s shade %s bbox %s keys %d extras %d %s" % (
            flag, r["id"], r["ink"], r["shade"], r["bbox"], r["changed_keys"], r["extras"], "; ".join(r["problems"])))
    (WORK / "report.json").write_text(json.dumps(report, indent=1, default=str) + "\n")
    if a.no_pack:
        return 0
    if OUT.exists():
        shutil.rmtree(OUT)
    rc = subprocess.call([sys.executable, str(ROOT / "tools/gfx/pack.py"), "--out", str(OUT),
                          "--name", "English picture pack (cvs-cf2-decomp, work/gfx/en)"] + dirs)
    if rc:
        return rc
    pj = OUT / "pack.json"
    doc = json.loads(pj.read_text())
    byid = {it["id"]: it for it in doc["items"]}
    # A hash-keyed tile that two items replace differently (a button body tile several buttons
    # use, with different letters on it) shows the first active item's picture everywhere: key
    # it by position in every item whose cells of it have known map cells.
    datas = defaultdict(set)
    for it in doc["items"]:
        for t in it["tiles"]:
            datas[t["key"]].add(t["data"])
    nposk = 0
    for it in doc["items"]:
        tpl = json.loads((EXP / it["id"] / "template.json").read_text())
        for t in it["tiles"]:
            if "cells" in t or t.get("solo") or len(datas[t["key"]]) < 2:
                continue
            vc = [c.get("vcell") for c in tpl["cells"] if c["key"] == t["key"] and c["editable"]]
            if vc and all(vc):
                t["cells"] = sorted({tuple(v) for v in vc})
                t["cells"] = [list(v) for v in t["cells"]]
                nposk += 1
            else:
                print("   %s: tile %s also replaced differently by another item, no map cells" % (it["id"], t["key"]))
    print("%d tiles keyed by position (replaced differently by two items)" % nposk)

    def keyset(it):
        return {t["key"] for t in it["tiles"]} | set(it["require"])
    sets = {it["id"]: keyset(it) for it in doc["items"]}
    for it in doc["items"]:
        n = len(sets[it["id"]])
        g = GROUP.get(it["id"], it["id"])
        over = max([len(sets[it["id"]] & v) for k, v in sets.items()
                    if k != it["id"] and GROUP.get(k, k) != g] or [0])
        it["min_tiles"] = max(1, min(n, max(math.ceil(a.min_frac * n), over + 1)))
    added = 0
    for iid, ex in extras_all.items():
        base = byid.get(iid)
        if not base:
            continue
        allkeys = sorted({t["key"] for t in base["tiles"]} | set(base["require"]))
        # the base item must not claim the cells the extras draw (the first active item wins)
        for t in base["tiles"]:
            if "cells" in t:
                mine = {(k, tuple(c)) for k, v, c in ex}
                t["cells"] = [c for c in t["cells"] if (t["key"], tuple(c)) not in mine]
                if not t["cells"]:
                    raise SystemExit("%s: tile %s has no cell left" % (iid, t["key"]))
        # one extra item per (key, cell) set; several extras of different keys can share an item
        # as long as each key appears once
        packs = []
        for k, v, cell in ex:
            data = encode_tile(v).hex()
            for pk in packs:
                if k not in pk:
                    pk[k] = (data, [cell])
                    break
                if pk[k][0] == data:
                    pk[k][1].append(cell)
                    break
            else:
                packs.append({k: (data, [cell])})
        for n, pk in enumerate(packs, 1):
            tiles = [dict(key=k, data=d, cells=[list(c) for c in cs]) for k, (d, cs) in sorted(pk.items())]
            req = [k for k in allkeys if k not in pk]
            doc["items"].append(dict(id="%s#%d" % (iid, n), tiles=tiles, require=req,
                                     min_tiles=base["min_tiles"]))
            added += 1
    # title logo: the light-blue shading of the katakana ズ is drawn by sprites over the planes
    # (bot_shop frame 60: sprite slots 312, 320-323, 326-329); blank them while the logo is shown.
    tl = byid.get("title.logo")
    if tl:
        allkeys = sorted({t["key"] for t in tl["tiles"]} | set(tl["require"]))
        blank = [dict(key=k, data="0" * 32) for k in TITLE_SPRITES]
        doc["items"].append(dict(id="title.logo#spr", tiles=blank, require=allkeys, min_tiles=tl["min_tiles"]))
    # place labels: a lettering tile stored twice in the ROM (the town map label sprite set and
    # the story background's tile set, 0x0BDBFA-0x0BE8E2 and 0x100000-0x118000) and used by no
    # other group is that place's lettering only: solo, so it shows replaced from the frame it
    # is loaded (no loading lag while the label's other tiles arrive).
    from gfxlib import RomIndex, load_rom
    rix = RomIndex(load_rom(next((ROOT / "rom").glob("*.ngc"))))
    alltpl = {}
    for d in EXP.iterdir():
        if (d / "template.json").exists():
            alltpl[d.name] = json.loads((d / "template.json").read_text())
    keygroups = defaultdict(set)
    origof = {}
    for i, t in alltpl.items():
        for c in t["cells"]:
            keygroups[c["key"]].add(GROUP.get(i, i))
            origof[c["key"]] = c["orig"]
    nsolo = 0
    for it in doc["items"]:
        if it["id"] not in GROUP:
            continue
        for t in it["tiles"]:
            if t.get("solo") or "cells" in t or len(keygroups[t["key"]]) != 1:
                continue
            offs = rix.find(bytes.fromhex(origof[t["key"]]))
            if offs and all(0x0BDBFA <= o < 0x0BE8E2 or 0x100000 <= o < 0x118000 for o in offs):
                t["solo"] = True
                nsolo += 1
    print("place labels: %d more solo tiles" % nsolo)
    # Card Club background (bg 1): the wall poster "カード部" (story_duel frame 1000, plane 2 cells
    # 100-102, tiles at ROM 0x10A6DD/ED/FD, each once in the ROM) -> "CLUB" in 3x5 letters.
    rom = load_rom(next((ROOT / "rom").glob("*.ngc")))
    ptiles = [decode_tile(bytes(rom[o:o + 16])) for o in (0x10A6DD, 0x10A6ED, 0x10A6FD)]
    for y in range(1, 8):
        for x in range(4, 23):
            ptiles[x // 8][y][x % 8] = 1
    ox = 4 + (19 - TINY.width("CLUB")) // 2
    for x, y in TINY.ink("CLUB"):
        ptiles[(ox + x) // 8][2 + y][(ox + x) % 8] = 2
    from gfxlib import tile_key as _tk
    ptl = []
    for o, t in zip((0x10A6DD, 0x10A6ED, 0x10A6FD), ptiles):
        k = _tk(bytes(rom[o:o + 16]))
        ptl.append(dict(key="%016x" % k if isinstance(k, int) else k, data=encode_tile(t).hex(), solo=True))
    doc["items"].append(dict(id="bg.1#poster", tiles=ptl, require=[]))
    nh = hires_items(doc, OUT) if a.hires else 0
    rrep = []
    doc["items"] += rom_bubbles(rrep, OUT if a.hires else None)
    print("hi-res art: %d items" % nh)
    for r in rrep:
        print("   %-26s %s %d tiles %s" % (r["id"], r["rom"], r["tiles"], "; ".join(r["problems"])))
    (WORK / "report_rom.json").write_text(json.dumps(rrep, indent=1) + "\n")
    pj.write_text(json.dumps(doc, indent=1) + "\n")
    print("min_tiles %.0f%%; %d extra position-keyed items" % (100 * a.min_frac, added))
    return 0


if __name__ == "__main__":
    sys.exit(main())
