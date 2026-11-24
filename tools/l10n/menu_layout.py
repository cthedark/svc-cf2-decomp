#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A language pack's "layout" object: validation against the schema the game
uses (tools/l10n/layout_schema.json, written from src/game/layout.cpp) and the
menu layout rules of src/game/menu.cpp (docs/l10n.md, "Layout"), so check.py
predicts what the game does. tools/l10n/test_layout.py runs the cases the C++
tests run (testdata/menu_vectors.json, testdata/layout_cases.json).

Menus are dicts {"count", "cursor", "c", "items": [{"x", "y", "up", "down",
"left", "right", "width"}]}.
"""
import json
import re
from pathlib import Path

SCHEMA_PATH = Path(__file__).resolve().parent / "layout_schema.json"


def load_schema(path=SCHEMA_PATH):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def _is_int(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool) and float(v).is_integer()


def _read_menu(key, v, schema):
    """layout::Table::read_menu: returns (error, override dict)."""
    ms = schema["menu"]
    m = re.fullmatch(r"menu\.(\d{1,4})", key)
    if not m:
        return f"{key}: a menu key is menu.<text id>", None
    if int(m.group(1)) > ms["id_max"]:
        return f"{key}: text id must be 0-{ms['id_max']}", None
    out = {"auto": False, "links_auto": False, "items": []}
    if isinstance(v, str):
        if v != "auto":
            return f'{key}: must be "auto" or an object', None
        out["auto"] = True
        return None, out
    if not isinstance(v, dict):
        return f'{key}: must be "auto" or an object', None
    for name, mv in v.items():
        if name == "auto":
            if not isinstance(mv, bool):
                return f'{key}: "auto" must be true or false', None
            out["auto"] = mv
        elif name == "links":
            if mv not in ms["links"]:
                return f'{key}: "links" must be "auto" or "record"', None
            out["links_auto"] = mv == "auto"
        elif name == "items":
            if not isinstance(mv, list) or len(mv) > 255:
                return f'{key}: "items" must be a list of item objects', None
            for item in mv:
                if not isinstance(item, dict):
                    return f"{key}: every item must be an object", None
                io = {}
                for iname, iv in item.items():
                    if iname not in ms["item"]:
                        return f"{key}: unknown item field '{iname}'", None
                    lo, hi = ms["item"][iname]
                    if not _is_int(iv) or not lo <= iv <= hi:
                        return f"{key}: item {iname} must be an integer {lo}-{hi}", None
                    io[iname] = int(iv)
                out["items"].append(io)
        else:
            return f"{key}: unknown member '{name}' (auto, links, items)", None
    return None, out


def validate_layout(obj, schema=None):
    """layout::Table::load: (error or None, values {key: int}, menus {id: override})."""
    schema = schema or load_schema()
    if not isinstance(obj, dict):
        return "layout: must be an object of field names and integers", {}, {}
    fields = {f["key"]: f for f in schema["fields"]}
    values = {k: f["rom"] for k, f in fields.items()}
    menus = {}
    for key, v in obj.items():
        if key.startswith("menu.") and key != "menu.auto":
            err, o = _read_menu(key, v, schema)
            if err:
                return "layout: " + err, {}, {}
            menus[int(key[5:])] = o
            continue
        if not _is_int(v):
            return f"layout: {key} must be an integer", {}, {}
        f = fields.get(key)
        if not f:
            return f"layout: unknown field '{key}'", {}, {}
        if not f["min"] <= v <= f["max"]:
            return f"layout: {key} = {int(v)} is outside {f['min']}-{f['max']}", {}, {}
        values[key] = int(v)
    for c in schema["constraints"]:
        if not _holds(c, values):
            return "layout: " + c["message"], {}, {}
    return None, values, menus


def _holds(c, values):
    def x0(s):
        return values[s["x"]]

    def x1(s):
        return values[s["x"]] + (values[s["w"]] if "w" in s else s.get("tiles", 0))

    sp = c["spans"]
    if c["kind"] == "less":
        return x0(sp[0]) < x0(sp[1])
    if c["kind"] == "within":
        return all(x1(s) <= c["max"] for s in sp)
    if c["kind"] == "disjoint":
        return not any(x0(a) < x1(b) and x0(b) < x1(a) for i, a in enumerate(sp) for b in sp[i + 1:])
    raise ValueError("unknown constraint " + c["kind"])


# --- lists with fixed columns (layout::ColumnList, l10n.cpp columnize) ----------

def column_list(text_id, schema=None, values=None):
    """The column list of `text_id`, its columns from the pack's layout `values`
    (layout::on_table: the fields named in "col_keys"), or None."""
    schema = schema or load_schema()
    for c in schema.get("column_lists", []):
        if c["first_id"] <= text_id <= c["last_id"]:
            c = dict(c)
            if values and "col_keys" in c:
                c["col"] = [values.get(k, v) for k, v in zip(c["col_keys"], c["col"])]
            return c
    return None


def column_cells(toks, cl, chain):
    """The entries of each row of a column-list translation as the loader cuts them:
    [(row, entry, tiles before the cut, room)] (cf2text tokens)."""
    import cf2text

    def blank(ch):
        return ch in " \u3000"

    def tiles(cell):
        lines = cf2text.lines_of(cell)
        return cf2text.measure(lines[0], chain) if lines else 0

    rows, row = [], []
    for t in toks:
        if t[0] == "br":
            rows.append(row)
            row = []
        else:
            row.append(t)
    rows.append(row)
    out = []
    for r, row in enumerate(rows):
        row = list(row)
        indent = 0  # half tiles
        while row and row[0][0] == "text" and (not row[0][1] or blank(row[0][1][0])):
            if row[0][1]:
                indent += 2 if row[0][1][0] == "\u3000" else 1
                row[0] = ("text", row[0][1][1:])
            if not row[0][1]:
                row.pop(0)
        cells, split = [[]], False
        for t in row:
            if split:
                cells[-1].append(t)
            elif t[0] == "col":
                cells.append([])
                split = True
            elif t[0] == "text" and "\u3000" in t[1]:
                at = t[1].index("\u3000")
                b = at
                while b < len(t[1]) and blank(t[1][b]):
                    b += 1
                if t[1][:at]:
                    cells[-1].append(("text", t[1][:at]))
                cells.append([("text", t[1][b:])] if t[1][b:] else [])
                split = True
            else:
                cells[-1].append(t)
        if len(cells) == 1 and indent >= 2 * (cl["col"][1] - 1):
            cells.insert(0, [])
        for k, cell in enumerate(cells[:2]):
            if cell and cell[0][0] == "text":
                cell[0] = ("text", cell[0][1].lstrip(" \u3000"))
            if cell and cell[-1][0] == "text":
                cell[-1] = ("text", cell[-1][1].rstrip(" \u3000"))
            room = (cl["col"][1] - 1 if k == 0 else cl["row_tiles"]) - cl["col"][k]
            out.append((r, k, tiles(cell), room))
    return out


# --- menus (src/game/menu.cpp) -------------------------------------------------

WINDOW_COLS = 18
ROWS = 3


def reachable(m):
    n = len(m["items"])
    seen = [False] * n
    if not 0 <= m["cursor"] < n:
        return seen
    todo = [m["cursor"]]
    seen[m["cursor"]] = True
    while todo:
        it = m["items"][todo.pop()]
        for to in (it["up"], it["down"], it["left"], it["right"]):
            if 0 <= to < n and not seen[to]:
                seen[to] = True
                todo.append(to)
    return seen


def room(m, i, cols=WINDOW_COLS):
    it = m["items"][i]
    end = cols
    for j, o in enumerate(m["items"]):
        if j != i and o["y"] == it["y"] and o["x"] > it["x"]:
            end = min(end, o["x"] - 1)
    return max(0, end - it["x"])


def auto_layout(m, tiles, cols=WINDOW_COLS):
    live = reachable(m)
    n = len(m["items"])
    if not any(live):
        return False
    label = lambda i: tiles[i] if i < len(tiles) else 0
    fits = all(not live[i] or label(i) <= room(m, i, cols) for i in range(n))
    widths = [room(m, i, cols) for i in range(n)]
    for i in range(n):
        m["items"][i]["width"] = widths[i]
    if fits:
        return True
    xs = sorted({m["items"][i]["x"] for i in range(n) if live[i]})
    k = len(xs)
    col = lambda it: xs.index(it["x"]) if it["x"] in xs else 0
    widest = [0] * k
    for i in range(n):
        if live[i]:
            j = col(m["items"][i])
            widest[j] = max(widest[j], label(i))
    need = sum(1 + w for w in widest)
    if need <= cols:
        spare = cols - need
        each = spare // k
        cell = [1 + widest[j] + each + (spare - each * k if j == k - 1 else 0) for j in range(k)]
    else:
        w = list(widest)
        total = need
        while total > cols:
            j = w.index(max(w))
            if w[j] == 0:
                break
            w[j] -= 1
            total -= 1
        cell = [1 + v for v in w]
    start = [0] * k
    for j in range(1, k):
        start[j] = start[j - 1] + cell[j - 1]
    for i in range(n):
        if live[i]:
            m["items"][i]["x"] = start[col(m["items"][i])] + 1
    # each label may then use its row up to the next item
    for i in range(n):
        if live[i]:
            m["items"][i]["width"] = room(m, i, cols)
    return True


def derive_links(m):
    live = reachable(m)
    items = m["items"]
    rows = {}
    for i, it in enumerate(items):
        if live[i]:
            rows.setdefault(it["y"], []).append(i)
    for v in rows.values():
        v.sort(key=lambda i: items[i]["x"])  # stable, as std::sort over distinct x
    ys = sorted(rows)

    def nearest(row, x):
        best = row[0]
        for j in row:
            if abs(items[j]["x"] - x) < abs(items[best]["x"] - x):
                best = j
        return best

    out = [dict(it) for it in items]
    for r, y in enumerate(ys):
        row = rows[y]
        above = rows[ys[(r - 1) % len(ys)]]
        below = rows[ys[(r + 1) % len(ys)]]
        for c, i in enumerate(row):
            it = out[i]
            it["left"] = row[(c - 1) % len(row)]
            it["right"] = row[(c + 1) % len(row)]
            it["up"] = nearest(above, it["x"])
            it["down"] = nearest(below, it["x"])
    m["items"] = out


def check(m, cols=WINDOW_COLS):
    """Error message or None (menu::check)."""
    live = reachable(m)
    items = m["items"]
    n = len(items)
    for i, it in enumerate(items):
        if live[i] and any(not 0 <= to < n for to in (it["up"], it["down"], it["left"], it["right"])):
            return f"item {i} links to an item the menu does not have"
        if not 0 <= it["y"] < ROWS:
            return f"item {i}: y must be 0-2"
        if live[i] and it["x"] < 1:
            return f"item {i}: x must be at least 1 (the cursor is drawn at x - 1)"
        if it["x"] + it["width"] > cols:
            return f"item {i} runs past the end of its row ({cols} tiles)"
    for i in range(n):
        for j in range(i + 1, n):
            a, b = items[i], items[j]
            if a["y"] != b["y"]:
                continue
            a0, a1 = a["x"] - (1 if live[i] else 0), a["x"] + a["width"]
            b0, b1 = b["x"] - (1 if live[j] else 0), b["x"] + b["width"]
            if a0 < b1 and b0 < a1:
                return f"items {i} and {j} overlap on row {a['y']}"
    return None


def apply(m, o, tiles, cols=WINDOW_COLS):
    """menu::apply: (error or None, laid-out copy)."""
    t = {k: v for k, v in m.items()}
    t["items"] = [dict(it) for it in m["items"]]
    if len(o["items"]) > len(t["items"]):
        return f"gives {len(o['items'])} items, the menu has {len(t['items'])}", None
    for io, it in zip(o["items"], t["items"]):
        for k in ("x", "y", "up", "down", "left", "right"):
            if k in io:
                it[k] = io[k]
    if o["links_auto"]:
        derive_links(t)
    if o["auto"]:
        auto_layout(t, tiles, cols)
    else:
        for i, it in enumerate(t["items"]):
            given = o["items"][i].get("width", -1) if i < len(o["items"]) else -1
            it["width"] = given if given >= 0 else room(t, i, cols)
    err = check(t, cols)
    return (err, None) if err else (None, t)


def lay_out(m, override, auto_all, tiles, cols=WINDOW_COLS):
    """What the loader does for one translated menu (Language::lay_out_menus):
    (error or None, laid-out menu, or None when the layout leaves it alone)."""
    if override is None and not auto_all:
        return None, None
    if override is not None:
        return apply(m, override, tiles, cols)
    t = {k: v for k, v in m.items()}
    t["items"] = [dict(it) for it in m["items"]]
    if not auto_layout(t, tiles, cols):
        return "no item the cursor can reach", None
    err = check(t, cols)
    return (err, None) if err else (None, t)
