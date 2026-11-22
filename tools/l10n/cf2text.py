"""Card Fighters 2 text <-> tagged text, shared by export.py and check.py.

The game's text encoding is in docs/formats.md (Text); the tag syntax is in
docs/l10n.md. A string is decoded to a list of tokens, and tokens are written as
tagged text. Both directions are exact: format(decode(bytes)) parses back to the
same tokens and encode_rom(tokens) gives the same bytes (export.py checks this
for every string it writes).

Tokens (tuples):
  ("text", str)                    characters drawn one glyph each (source) or laid out by the font (target)
  ("g", glyph)                     one ROM font glyph by number: {g:name} or {g:0x1E5}
  ("br",)                          0B line break                       {br}
  ("speaker", n)                   08 n: a dialogue line by speaker n  {speaker:n}
  ("choice2",) / ("choice3",)      09 / 0A                             {choice2} {choice3}
  ("yesno", default_no)            0C / 0D                             {yesno} {yesno:no}
  ("menu", count, cursor, c)       0E count cursor c 0B                {menu:count,cursor,c}
  ("item", x, y, u, d, l, r)       a menu item; its label runs to the next item or the end
                                                                       {item:x,y,up,down,left,right}
  ("ins", code)                    10-19 insert codes                  {name:player} {num} ...
  ("code", byte)                   any other byte below 0x20           {code:1A}
  ("col", n)                       target only: pad to tile column n   {col:n}
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

END, NEWLINE, SPEAKER, CHOICE2, CHOICE3, YES_NO, YES_NO_NO, MENU = 0x00, 0x0B, 0x08, 0x09, 0x0A, 0x0C, 0x0D, 0x0E

INSERT_TAGS = {
    0x10: "name:player",
    0x11: "name:opponent",
    0x12: "card:name",
    0x13: "card:ability",
    0x14: "text:ram",
    0x15: "text:id",
    0x16: "text:3300",
    0x17: "text:3400",
    0x18: "num",
    0x19: "num:24",
}
TAG_INSERTS = {v: k for k, v in INSERT_TAGS.items()}

# How many arguments (from the caller's argument list, not the string) each insert takes.
INSERT_ARGS = {0x10: 0, 0x11: 0, 0x12: 1, 0x13: 1, 0x14: 1, 0x15: 1, 0x16: 1, 0x17: 1, 0x18: 1, 0x19: 2}

# Tags that carry structure: a translation must keep exactly these (check.py).
STRUCTURAL = ("speaker", "choice2", "choice3", "yesno", "menu", "item", "ins", "code")


ICON_FIRST, ICON_LAST = 0x1E5, 0x20C  # icons and picture glyphs in the ROM font

# Glyphs a translation's font cells get: two-byte codes 03 xx-07 xx (the ROM font
# ends at 0x2EF). docs/l10n.md, "Glyph numbers".
LANG_GLYPH_FIRST, LANG_GLYPH_COUNT = 0x300, 0x500
BLANK_GLYPH = 0x40  # the ROM font's opaque blank, used for empty cells


class TagError(ValueError):
    pass


class Charmap:
    """config/charmap.tbl: glyph number <-> text for glyphs 0x20-0xFF and 01/02 xx."""

    def __init__(self, path=None):
        path = Path(path) if path else ROOT / "config" / "charmap.tbl"
        self.glyph_text = {}
        for line in path.read_text(encoding="utf-8").splitlines():
            if not line or line[0] in "#/*" or "=" not in line:
                continue
            k, v = line.split("=", 1)
            if len(k) == 2:
                g = int(k, 16)
                if g < 0x20:
                    continue  # control codes
            elif len(k) == 4:
                g = int(k[:2], 16) << 8 | int(k[2:], 16)
            else:
                continue
            self.glyph_text[g] = v
        self.char_glyph = {}
        self.name_glyph = {}
        for g, v in self.glyph_text.items():
            if len(v) == 1:
                self.char_glyph[v] = g
            else:
                name = v[1:-1] if v.startswith("<") and v.endswith(">") else v
                self.name_glyph[name] = g

    def glyph_token(self, g):
        """How glyph g is written: a character, or a {g:} tag. Icons and pictures
        (0x1E5-0x20C: ★ ■ ● ▲, HP, SP, ...) are always tags, so a translation copies
        the tag and keeps the game's own icon instead of a font's look-alike."""
        v = self.glyph_text.get(g)
        if v is not None and len(v) == 1 and v not in "{}" and not ICON_FIRST <= g <= ICON_LAST:
            return v
        if v is not None:
            name = v[1:-1] if v.startswith("<") and v.endswith(">") else v
            if self.name_glyph.get(name) == g and not name.startswith("0x") and "}" not in name and "," not in name:
                return "{g:" + name + "}"
        return "{g:0x%03X}" % g


# --- decoding ROM bytes ----------------------------------------------------------------------


def decode(data, off, charmap):
    """Decode the string at data[off]. Returns (tokens, end) where end is the offset of the 00.
    Raises TagError on bytes that do not form a string (running off the data)."""
    toks = []
    text = []

    def flush():
        if text:
            toks.append(("text", "".join(text)))
            text.clear()

    def glyph(g):
        t = charmap.glyph_token(g)
        if len(t) == 1:
            text.append(t)
        else:
            flush()
            toks.append(("g", g))

    o = off
    n = len(data)
    in_menu = 0  # items still to read in a menu record
    while True:
        if o >= n:
            raise TagError("string runs off the data at 0x%06X" % off)
        b = data[o]
        if b == END:
            flush()
            if in_menu:
                raise TagError("menu ends early")
            return toks, o
        if in_menu and (b == NEWLINE):
            # the end of an item label
            o += 1
            in_menu -= 1
            flush()
            if in_menu:
                item = tuple(data[o:o + 6])
                if len(item) < 6:
                    raise TagError("short menu item")
                toks.append(("item",) + item)
                o += 6
            elif data[o] != END:
                raise TagError("bytes after the menu record")
            continue
        if b >= 0x20 or b == 0x0F:
            glyph(b)
            o += 1
        elif 0x01 <= b <= 0x07:
            glyph(b << 8 | data[o + 1])
            o += 2
        elif b == NEWLINE:
            flush()
            toks.append(("br",))
            o += 1
        elif b == SPEAKER:
            flush()
            toks.append(("speaker", data[o + 1]))
            o += 2
        elif b == CHOICE2:
            flush(); toks.append(("choice2",)); o += 1
        elif b == CHOICE3:
            flush(); toks.append(("choice3",)); o += 1
        elif b in (YES_NO, YES_NO_NO):
            flush(); toks.append(("yesno", b == YES_NO_NO)); o += 1
        elif b == MENU and not in_menu:
            flush()
            count, cursor, c, nl = data[o + 1:o + 5]
            if nl != NEWLINE or count == 0:
                raise TagError("not a menu header")
            toks.append(("menu", count, cursor, c))
            o += 5
            item = tuple(data[o:o + 6])
            toks.append(("item",) + item)
            o += 6
            in_menu = count
        elif b in INSERT_TAGS:
            flush(); toks.append(("ins", b)); o += 1
        else:
            flush(); toks.append(("code", b)); o += 1


def decode_plain(data, off, charmap, length=None, glyphs=None):
    """A fixed field or a plain string: every byte is a glyph (01-07 xx two-byte), 00 ends it.
    Used for card names (16-byte fields, `length` bytes at most) and the labels in the
    program (`glyphs` glyphs at most)."""
    toks, text = [], []
    o = off
    stop = off + length if length else len(data)
    drawn = 0
    while o < stop and data[o] != END and (glyphs is None or drawn < glyphs):
        drawn += 1
        b = data[o]
        if 0x01 <= b <= 0x07:
            g = b << 8 | data[o + 1]
            o += 2
        elif b == 0x10:  # the name drawer inserts the player's name for 10
            if text:
                toks.append(("text", "".join(text)))
                text = []
            toks.append(("ins", 0x10))
            o += 1
            continue
        else:
            g = b
            o += 1
        t = charmap.glyph_token(g)
        if len(t) == 1:
            text.append(t)
        else:
            if text:
                toks.append(("text", "".join(text)))
                text = []
            toks.append(("g", g))
    if text:
        toks.append(("text", "".join(text)))
    return toks, o


# --- tagged text ---------------------------------------------------------------------------------


def _esc(s):
    return s.replace("{", "{{").replace("}", "}}")


def format_tags(toks, charmap=None):
    out = []
    for t in toks:
        k = t[0]
        if k == "text":
            out.append(_esc(t[1]))
        elif k == "g":
            out.append(charmap.glyph_token(t[1]) if charmap else "{g:0x%03X}" % t[1])
        elif k == "br":
            out.append("{br}")
        elif k == "speaker":
            out.append("{speaker:%d}" % t[1])
        elif k in ("choice2", "choice3"):
            out.append("{%s}" % k)
        elif k == "yesno":
            out.append("{yesno:no}" if t[1] else "{yesno}")
        elif k == "menu":
            out.append("{menu:%d,%d,%d}" % t[1:])
        elif k == "item":
            out.append("{item:%d,%d,%d,%d,%d,%d}" % t[1:])
        elif k == "ins":
            out.append("{%s}" % INSERT_TAGS[t[1]])
        elif k == "code":
            out.append("{code:%02X}" % t[1])
        elif k == "col":
            out.append("{col:%d}" % t[1])
        else:
            raise TagError("unknown token %r" % (t,))
    return "".join(out)


def _ints(arg, n, tag):
    try:
        v = [int(x, 0) for x in arg.split(",")]
    except ValueError:
        raise TagError("{%s}: numbers expected" % tag)
    if len(v) != n or any(not 0 <= x <= 255 for x in v):
        raise TagError("{%s}: %d numbers 0-255 expected" % (tag, n))
    return v


def parse_tags(s, charmap=None):
    """Tagged text -> tokens. A real newline is the same as {br}. {{ and }} are literal braces."""
    toks, text = [], []

    def flush():
        if text:
            toks.append(("text", "".join(text)))
            text.clear()

    i, n = 0, len(s)
    while i < n:
        ch = s[i]
        if ch == "{":
            if s.startswith("{{", i):
                text.append("{")
                i += 2
                continue
            j = s.find("}", i)
            if j < 0:
                raise TagError("unclosed tag at %d" % i)
            body = s[i + 1:j]
            i = j + 1
            name, _, arg = body.partition(":")
            flush()
            if body in TAG_INSERTS:
                toks.append(("ins", TAG_INSERTS[body]))
            elif body == "br":
                toks.append(("br",))
            elif body in ("choice2", "choice3"):
                toks.append((body,))
            elif body == "yesno":
                toks.append(("yesno", False))
            elif body == "yesno:no":
                toks.append(("yesno", True))
            elif name == "speaker":
                toks.append(("speaker", _ints(arg, 1, name)[0]))
            elif name == "menu":
                v = _ints(arg, 3, name)
                if v[0] == 0:
                    raise TagError("{menu}: count must be 1-255")
                toks.append(("menu",) + tuple(v))
            elif name == "item":
                toks.append(("item",) + tuple(_ints(arg, 6, name)))
            elif name == "code":
                try:
                    v = int(arg, 16)
                except ValueError:
                    raise TagError("{code:XX}: hex byte expected")
                if not (0x01 <= v < 0x20) or v in (0x0B,) or 0x01 <= v <= 0x07:
                    raise TagError("{code:%s}: not a plain control code" % arg)
                toks.append(("code", v))
            elif name == "col":
                toks.append(("col", _ints(arg, 1, name)[0]))
            elif name == "g":
                if arg.lower().startswith("0x"):
                    try:
                        g = int(arg, 16)
                    except ValueError:
                        raise TagError("{g:%s}: bad glyph number" % arg)
                elif charmap and arg in charmap.name_glyph:
                    g = charmap.name_glyph[arg]
                else:
                    raise TagError("{g:%s}: unknown glyph name" % arg)
                if not (0x0F <= g <= 0x2EF) or (0x10 <= g < 0x20):
                    raise TagError("{g:%s}: not a ROM font glyph usable in text" % arg)
                toks.append(("g", g))
            else:
                raise TagError("unknown tag {%s}" % body)
        elif ch == "}":
            if s.startswith("}}", i):
                text.append("}")
                i += 2
                continue
            raise TagError("lone } at %d" % i)
        elif ch == "\n":
            flush()
            toks.append(("br",))
            i += 1
        elif ch == "\r":
            i += 1
        else:
            text.append(ch)
            i += 1
    flush()
    return toks


def structure(toks):
    """The structural tags of a token list, in order (what a translation must keep)."""
    out = []
    for t in toks:
        if t[0] == "item":
            out.append(("item",) + t[2:])  # x may change: translators may move a label
        elif t[0] in STRUCTURAL:
            out.append(t)
    return out


def encode_rom(toks, charmap):
    """Source tokens -> ROM bytes (characters through the charmap), with the final 00."""
    out = bytearray()
    in_menu = False
    first_item = False

    def glyph(g):
        if g >= 0x100:
            out.extend((g >> 8, g & 0xFF))
        else:
            out.append(g)

    for t in toks:
        k = t[0]
        if k == "text":
            for ch in t[1]:
                if ch not in charmap.char_glyph:
                    raise TagError("character %r has no ROM glyph" % ch)
                glyph(charmap.char_glyph[ch])
        elif k == "g":
            glyph(t[1])
        elif k == "br":
            out.append(NEWLINE)
        elif k == "speaker":
            out.extend((SPEAKER, t[1]))
        elif k == "choice2":
            out.append(CHOICE2)
        elif k == "choice3":
            out.append(CHOICE3)
        elif k == "yesno":
            out.append(YES_NO_NO if t[1] else YES_NO)
        elif k == "menu":
            out.extend((MENU, t[1], t[2], t[3], NEWLINE))
            in_menu, first_item = True, True
        elif k == "item":
            if not in_menu:
                raise TagError("{item} outside a menu")
            if not first_item:
                out.append(NEWLINE)
            first_item = False
            out.extend(t[1:])
        elif k == "ins":
            out.append(t[1])
        elif k == "code":
            out.append(t[1])
        elif k == "col":
            raise TagError("{col} is for translations only")
    if in_menu:
        out.append(NEWLINE)
    out.append(END)
    return bytes(out)


def encode_plain(toks, charmap):
    """Tokens of a plain field (card name, yes/no label) -> ROM bytes without the 00."""
    out = bytearray()
    for t in toks:
        if t[0] == "text":
            for ch in t[1]:
                g = charmap.char_glyph[ch]
                out.extend((g >> 8, g & 0xFF) if g >= 0x100 else (g,))
        elif t[0] == "g":
            g = t[1]
            out.extend((g >> 8, g & 0xFF) if g >= 0x100 else (g,))
        elif t[0] == "ins" and t[1] == 0x10:
            out.append(0x10)
        else:
            raise TagError("only text, glyphs and {name:player} in a plain field")
    return bytes(out)


# --- tiles: what a string occupies on screen ------------------------------------------------------


def source_lines(toks):
    """Tiles per line of a ROM string (one glyph = one tile), split at {br}; menu items are
    reported separately as (x, y, tiles). Inserts count as unknown (None makes the line open)."""
    lines, items = [], []
    cur, opened = 0, False
    item = None
    for t in toks:
        k = t[0]
        if k == "text":
            cur += len(t[1])
        elif k == "g":
            cur += 1
        elif k == "br":
            lines.append((cur, opened))
            cur, opened = 0, False
        elif k == "ins":
            opened = True
        elif k == "item":
            if item is not None:
                items.append((item[0], item[1], cur, opened))
            elif cur or opened:
                lines.append((cur, opened))
            item = (t[1], t[2])
            cur, opened = 0, False
        elif k in ("choice2", "choice3", "yesno", "menu", "speaker", "code"):
            pass
    if item is not None:
        items.append((item[0], item[1], cur, opened))
    else:
        lines.append((cur, opened))
    return lines, items


# --- translation fonts and layout (the same rules as src/game/l10n_tags.cpp) -------------------


class Font:
    """A .hex8 font (docs/l10n.md): {code point: (advance, rows)}; advance 4 = half width."""

    def __init__(self, path):
        self.glyphs = {}
        self.name = ""
        for n, line in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
            if not line:
                continue
            if line.startswith("#"):
                if line.startswith("# name: "):
                    self.name = line[8:]
                continue
            cp, adv, rows = line.split(":")
            if adv not in ("4", "8") or len(rows) != 16:
                raise ValueError("%s line %d: bad glyph" % (path, n))
            self.glyphs[chr(int(cp, 16))] = (int(adv), bytes.fromhex(rows))


def layout(toks, font, fixed=None):
    """Lay out translation tokens the way the loader does: full-width glyphs take a tile,
    half-width glyphs pair up two per tile. Returns a dict:
      lines   [(tiles, open)] per line outside menus (open = has an insert of unknown width)
      items   [(x, y, tiles, open)] per menu item label
      tiles   tiles of the whole string (for fixed-width labels)
      cells   set of distinct font cells (each needs one glyph number)
      missing characters the font does not have
      errors  messages for {col} problems and fixed-width overflow
    """
    res = {"lines": [], "items": [], "cells": set(), "missing": set(), "errors": [], "tiles": 0}
    state = {"cur": 0, "open": False, "pending": None, "item": None}

    def width(ch):
        g = font.glyphs.get(ch)
        if g is None:
            res["missing"].add(ch)
            g = font.glyphs.get("?", (8, bytes(8)))
        return g

    def cell(key, rows):
        if any(rows):
            res["cells"].add(key)
        state["cur"] += 1
        res["tiles"] += 1

    def flush():
        p = state["pending"]
        if p is not None:
            cell(("h", p, ""), width(p)[1])
            state["pending"] = None

    def end_line():
        flush()
        if state["item"] is not None:
            x, y = state["item"]
            res["items"].append((x, y, state["cur"], state["open"]))
        else:
            res["lines"].append((state["cur"], state["open"]))
        state["cur"], state["open"] = 0, False

    for t in toks:
        k = t[0]
        if k == "text":
            for ch in t[1]:
                adv, rows = width(ch)
                if adv == 4:
                    if state["pending"] is None:
                        state["pending"] = ch
                    else:
                        left = state["pending"]
                        state["pending"] = None
                        lrows = width(left)[1]
                        cell(("h", left, ch), bytes(a | (b >> 4) for a, b in zip(lrows, rows)))
                else:
                    flush()
                    cell(("f", ch), rows)
            continue
        flush()
        if k == "g":
            state["cur"] += 1
            res["tiles"] += 1
        elif k == "col":
            if state["open"]:
                res["errors"].append("{col:%d} after an insert of unknown width" % t[1])
            elif state["cur"] > t[1]:
                res["errors"].append("{col:%d}: the line is already %d tiles" % (t[1], state["cur"]))
            else:
                pad = t[1] - state["cur"]
                state["cur"] += pad
                res["tiles"] += pad
        elif k == "br":
            end_line()
        elif k == "ins":
            state["open"] = True
        elif k == "item":
            if state["item"] is not None or state["cur"] or state["open"]:
                end_line()
            state["item"] = (t[1], t[2])
    end_line()
    if fixed is not None and res["tiles"] > fixed:
        res["errors"].append("%d tiles, the label has exactly %d" % (res["tiles"], fixed))
    return res
