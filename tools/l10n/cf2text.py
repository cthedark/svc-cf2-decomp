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
  ("part",)                        target only, ram.* keys: the piece the game
                                   puts into a string it builds in RAM {part}
"""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def pack_path(target, folder):
    """How a language file in FOLDER names TARGET (a font or a picture pack): relative
    to FOLDER with "/", so packs work on every platform. On Windows, when the two are
    on different drives there is no relative path: TARGET's absolute path then (the
    game accepts both)."""
    try:
        return Path(os.path.relpath(str(target), str(folder))).as_posix()
    except ValueError:
        return Path(target).resolve().as_posix()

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
STRUCTURAL = ("speaker", "choice2", "choice3", "yesno", "menu", "item", "ins", "code", "part")


ICON_FIRST, ICON_LAST = 0x1E5, 0x20C  # icons and picture glyphs in the ROM font

# How the loader encodes a translation's characters: two-byte codes 03 xx-06 xx (the
# ROM font ends at 0x2EF), looked up by address, so a pack has no glyph budget;
# {col:n} = 07 n, {part} = 07 FF (src/game/l10n_tags.h).
CHAR_GLYPH_FIRST, COL_GLYPH, PART_GLYPH, MAX_COL = 0x300, 0x700, 0x7FF, 0xFE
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
        elif k == "part":
            out.append("{part}")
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
            elif body == "part":
                toks.append(("part",))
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



# --- pack fonts and line layout (the same rules as src/game/l10n_layout.cpp) -----------------


class Glyph:
    __slots__ = ("advance", "left", "rows")

    def __init__(self, advance, left, rows):
        self.advance = advance  # pen movement, pixels (0 = a combining mark)
        self.left = left        # bitmap's left edge relative to the pen
        self.rows = rows        # 8 ints, 16 bits each, bit 15 = leftmost pixel


class Font:
    """A .hex8 font (docs/l10n.md, Fonts): CODEPOINT:ADVANCE:ROWS (8-px rows) or
    CODEPOINT:ADVANCE:LEFT:ROWS (16-px rows)."""

    def __init__(self, path=None, text=None):
        self.glyphs = {}
        self.name = ""
        self.path = path
        if text is None:
            text = Path(path).read_text(encoding="utf-8")
        for n, line in enumerate(text.splitlines(), 1):
            if not line:
                continue
            if line.startswith("#"):
                if line.startswith("# name: "):
                    self.name = line[8:]
                continue
            f = line.split(":")
            try:
                if len(f) == 3:
                    cp, adv, rows, left = f[0], f[1], f[2], "0"
                    if len(rows) != 16:
                        raise ValueError
                    rv = [int(rows[2 * i:2 * i + 2], 16) << 8 for i in range(8)]
                elif len(f) == 4:
                    cp, adv, left, rows = f
                    if len(rows) != 32:
                        raise ValueError
                    rv = [int(rows[4 * i:4 * i + 4], 16) for i in range(8)]
                else:
                    raise ValueError
                adv, left = int(adv), int(left)
                if not (0 <= adv <= 16 and -8 <= left <= 8):
                    raise ValueError
            except ValueError:
                raise ValueError("%s line %d: bad glyph" % (path, n))
            self.glyphs[chr(int(cp, 16))] = Glyph(adv, left, rv)


class Chain:
    """A font fallback chain: a character comes from the first font that has it."""

    def __init__(self, fonts):
        self.fonts = list(fonts)

    def find(self, ch):
        for f in self.fonts:
            g = f.glyphs.get(ch)
            if g is not None:
                return g
        return None

    def glyph(self, ch):
        g = self.find(ch)
        if g is None:
            g = self.find("?")
        return g if g is not None else Glyph(8, 0, [0] * 8)


# Break classes (kept in step with src/game/l10n_layout.cpp).
NO_BREAK_BEFORE = set("、。，．・：；？！ー」』）〕］｝〉》】〙〗ゝゞヽヾ々…‥"
                      "ぁぃぅぇぉっゃゅょゎゕゖァィゥェォッャュョヮヵヶ"
                      ")]},.!?:;")
NO_BREAK_AFTER = set("「『（〔［｛〈《【〘〖([{")


def is_cjk(ch):
    c = ord(ch)
    return (0x2E80 <= c <= 0x2FFF or 0x3000 <= c <= 0x30FF or 0x3100 <= c <= 0x312F or 0x3190 <= c <= 0x31FF or
            0x3400 <= c <= 0x4DBF or 0x4E00 <= c <= 0x9FFF or 0xF900 <= c <= 0xFAFF or 0xFF00 <= c <= 0xFFEF or
            0x20000 <= c <= 0x2FFFF)


# A piece of a line: (kind, value) with kind "char" (a character), "space", "zwsp",
# "tiles" (a {g:} or an insert: value = tiles) or "col" (value = the column).
def nominal_insert_tiles(code):
    """Tiles assumed for an insert whose real width is not known (as the loader does)."""
    return {0x18: 5, 0x19: 8}.get(code, 8)


def lines_of(toks, insert_tiles=None, part_tiles=8):
    """Pieces of each line of a translation (split at {br} and at menu items)."""
    lines = [[]]
    for t in toks:
        k = t[0]
        if k == "text":
            for ch in t[1]:
                lines[-1].append(("space", ch) if ch == " " else ("zwsp", ch) if ch == "\u200b" else ("char", ch))
        elif k == "g":
            lines[-1].append(("tiles", 1))
        elif k == "ins":
            n = insert_tiles if insert_tiles is not None else nominal_insert_tiles(t[1])
            lines[-1].append(("tiles", n))
        elif k == "part":
            lines[-1].append(("tiles", part_tiles))
        elif k == "col":
            lines[-1].append(("col", t[1]))
        elif k == "br" or (k == "item" and (lines[-1] or len(lines) > 1)):
            lines.append([])
    return lines


def _tiles(px):
    return (px + 7) // 8


def _place(p, x, chain):
    k = p[0]
    if k in ("char", "space"):
        return x + chain.glyph(p[1]).advance
    if k == "zwsp":
        return x
    if k == "tiles":
        return 8 * _tiles(x) + 8 * p[1]
    return max(8 * _tiles(x), 8 * p[1])  # col


def _mark(p, chain):
    return p[0] == "char" and chain.glyph(p[1]).advance == 0


def break_between(a, b, chain):
    if _mark(b, chain):
        return False
    ca = a[0] == "char" and is_cjk(a[1])
    cb = b[0] == "char" and is_cjk(b[1])
    if not (ca or cb):
        return False
    if b[0] == "char" and b[1] in NO_BREAK_BEFORE:
        return False
    if a[0] == "char" and a[1] in NO_BREAK_AFTER:
        return False
    return True


def fit(line, chain, room, mode="wrap", start=0):
    """Lay out one line of pieces. Returns (rows, clipped, overlong): rows is a list of
    (begin, end, tiles); pieces [begin, end) are drawn on a row, spaces dropped at a break
    belong to none. The same algorithm as l10n::fit() in src/game/l10n_layout.cpp."""
    rows = []
    n = len(line)
    x = 8 * start
    content = start > 0
    row_begin = 0
    last_end = 0
    clipped = overlong = False
    i = 0

    def word_end(f):
        k = f + 1
        while k < n:
            p = line[k]
            if p[0] in ("space", "zwsp", "col") or break_between(line[k - 1], p, chain):
                break
            k += 1
        return k

    while i < n:
        sx = x
        while i < n and line[i][0] in ("space", "zwsp"):
            sx = _place(line[i], sx, chain)
            i += 1
        if i == n:
            break
        if line[i][0] == "col":
            nx = _place(line[i], x, chain)
            if mode == "clip" and _tiles(nx) > room:
                rows.append((row_begin, last_end, _tiles(x)))
                return rows, True, False
            x = nx
            content = True
            i += 1
            last_end = i
            continue
        j = word_end(i)
        if mode == "clip":
            cx = sx
            for k in range(i, j):
                nx = _place(line[k], cx, chain)
                if _tiles(nx) > room:
                    rows.append((row_begin, last_end if k == i else k, _tiles(x if k == i else cx)))
                    return rows, True, False
                cx = nx
            x = cx
            content = True
            last_end = i = j
            continue
        wx = sx
        for k in range(i, j):
            wx = _place(line[k], wx, chain)
        if _tiles(wx) <= room:
            x, content = wx, True
            last_end = i = j
            continue
        if content:
            rows.append((row_begin, last_end, _tiles(x)))
            row_begin = i
            x = sx = 0
            content = False
            wx = 0
            for k in range(i, j):
                wx = _place(line[k], wx, chain)
            if _tiles(wx) <= room:
                x, content = wx, True
                last_end = i = j
                continue
        x = sx
        for k in range(i, j):
            nx = _place(line[k], x, chain)
            if _tiles(nx) > room and content and not _mark(line[k], chain):
                rows.append((row_begin, k, _tiles(x)))
                row_begin = k
                x = 0
                nx = _place(line[k], 0, chain)
            if _tiles(nx) > room:
                overlong = True
            x = nx
            content = True
        last_end = i = j
    rows.append((row_begin, max(last_end, row_begin), _tiles(x)))
    return rows, clipped, overlong


def measure(line, chain):
    """Tiles a line takes on one row with no limit."""
    rows, _, _ = fit(line, chain, 1 << 20, "clip")
    return rows[-1][2] if rows else 0


def analyse(toks, chain, room=None, mode="wrap", fixed=None, insert_tiles=None):
    """What a translation needs on screen, the way the game will draw it:
      lines    per hard line (split at {br}): (row tiles, open, clipped): the tiles of each row
               the line wraps to in `room` tiles (one row without a room; mode "clip": one row,
               clipped = some of it does not fit), open = it has an insert (its real width is
               known only in the game; the nominal width is used)
      items    per menu item label: (x, y, tiles, open)
      tiles    tiles of the last line (fixed-width labels)
      chars    set of distinct characters
      missing  characters no font of the chain has
      errors   {col} problems, fixed-width overflow
    """
    res = {"lines": [], "items": [], "chars": set(), "missing": set(), "errors": [], "tiles": 0}
    # split into lines, keeping which belong to menu items
    cur, opened, item = [], False, None
    groups = []
    for t in toks:
        k = t[0]
        if k == "br":
            groups.append((item, cur, opened))
            cur, opened = [], False
        elif k == "item":
            if item is not None or cur or opened:
                groups.append((item, cur, opened))
            item = (t[1], t[2])
            cur, opened = [], False
        else:
            cur.append(t)
            if k in ("ins", "part"):
                opened = True
    groups.append((item, cur, opened))
    for it, gtoks, opened in groups:
        line = lines_of(gtoks, insert_tiles)[0]
        # {col} checks, as the loader makes them
        for n, t in enumerate(gtoks):
            if t[0] != "col":
                continue
            if t[1] > MAX_COL:
                res["errors"].append("{col:%d}: at most %d" % (t[1], MAX_COL))
            elif any(q[0] in ("ins", "part") for q in gtoks[:n]):
                res["errors"].append("{col:%d} after an insert of unknown width" % t[1])
            else:
                used = measure(lines_of(gtoks[:n], insert_tiles)[0], chain)
                if used > t[1]:
                    res["errors"].append("{col:%d}: the line is already %d tiles" % (t[1], used))
        for p in line:
            if p[0] in ("char", "space", "zwsp"):
                res["chars"].add(p[1])
            if p[0] == "char":
                if chain.find(p[1]) is None:
                    res["missing"].add(p[1])
        if it is not None:
            res["items"].append((it[0], it[1], measure(line, chain), opened))
            continue
        if room:
            rows, clipped, _ = fit(line, chain, room, mode)
            res["lines"].append(([r[2] for r in rows], opened, clipped))
        else:
            res["lines"].append(([measure(line, chain)], opened, False))
    last = lines_of(toks, insert_tiles)[-1]
    res["tiles"] = measure(last, chain)
    if fixed is not None and res["tiles"] > fixed:
        res["errors"].append("%d tiles, the label has exactly %d" % (res["tiles"], fixed))
    return res
