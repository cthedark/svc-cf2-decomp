#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Summarise cf2-l10n-leftover runs (tools/l10n/done_test.sh) for the done test
(docs/done-test.md): per script, the frames and screen regions still showing Japanese,
grouped by source.

  tools/l10n/leftover_report.py RUNDIR [RUNDIR ...] [--source work/l10n/ja.json] [--out FILE]

RUNDIR is a mode folder (work/done/sync: one sub-folder per script) or one script's folder.

Sources:
  text      a run of ROM font kana/kanji glyphs (same layer and row, 8 px apart) read back
            as characters (config/charmap.tbl) and found in the exported text: the keys whose
            Japanese contains it (preferring sources the renderer drew in the ROM's glyphs
            during the run, cf2-l10n-leftover's rom_text); a RAM source (the typed name
            buffer, a deck name) is named by its address
  unknown   glyph runs found in no exported string (one glyph alone, or text the game
            builds from pieces)
  picture   tiles of a Japanese or mixed picture item still drawn as in the ROM, when at
            least max(3, 25%) of the item's editable cells show at once
  (a hit on a key leftover_keys.py marks "~common", a tile of three or more items such as
  the frame of the town map place labels, never counts for an item: stray)
  stray     fewer cells of an item than that: tiles the item shares with other art (a
            background's sky, a portrait), not the item's lettering; listed, not counted
Frames are 0-based input frames.
"""
import argparse
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/l10n"))
import cf2text  # noqa: E402


def plain(ja, cm):
    try:
        toks = cf2text.parse_tags(ja, cm)
    except Exception:  # noqa: BLE001
        return ""
    return "".join(t[1] for t in toks if t[0] == "text")


class Index:
    def __init__(self, source, export):
        self.cm = cf2text.Charmap()
        self.entries = json.loads(Path(source).read_text(encoding="utf-8"))["entries"]
        self.text = {k: plain(e["ja"], self.cm) for k, e in self.entries.items()}
        self.by_cpu = {}
        for k, e in self.entries.items():
            if e.get("cpu"):
                self.by_cpu[int(e["cpu"], 16)] = k
        self.cells = defaultdict(int)  # item -> editable cells
        self.layout = {}               # item -> set of editable cell positions (None: layout unknown)
        inv = json.loads((ROOT / "tools/gfx/text_graphics.json").read_text())
        self.what = {i["id"]: i for i in inv["items"]}
        for i in inv["items"]:
            t = Path(export) / i["id"] / "template.json"
            if t.exists():
                cells = [c for c in json.loads(t.read_text())["cells"] if c["editable"]]
                self.cells[i["id"]] = len(cells)
                self.layout[i["id"]] = None if any(c["layer"] == "rom" for c in cells) else {
                    (c["x"], c["y"]) for c in cells}
        self.cache = {}

    def chars(self, glyphs):
        return "".join(self.cm.glyph_text.get(g, "?") if len(self.cm.glyph_text.get(g, "?")) == 1 else "?"
                       for g in glyphs)

    def find(self, s, prefer):
        if (s, prefer) in self.cache:
            return self.cache[(s, prefer)]
        keys = [k for k, t in self.text.items() if s in t]
        pref = [k for k in keys if k in prefer]
        out = (pref or keys)[:4], len(pref or keys)
        self.cache[(s, prefer)] = out
        return out


def runs_of(hits):
    """Glyph hits -> runs [(layer, y, x0, x1, [glyph...])]."""
    rows = defaultdict(list)
    for kind, gid, layer, x, y in hits:
        if kind == "g":
            rows[(layer, y)].append((x, gid))
    out = []
    for (layer, y), cells in rows.items():
        cells.sort()
        cur = [cells[0]]
        for c in cells[1:]:
            if c[0] - cur[-1][0] <= 16 and layer != "s":   # one blank tile may sit between characters
                cur.append(c)
            else:
                out.append((layer, y, cur[0][0], cur[-1][0] + 8, [g for _, g in cur]))
                cur = [c]
        out.append((layer, y, cur[0][0], cur[-1][0] + 8, [g for _, g in cur]))
    return out


def arranged(cells, layout):
    """How many hit cells sit where the item's own cells would be for one placement of the
    item (its exported layout); tiles of the item scattered over other art do not line up.
    Items with no known layout (ROM-only): all distinct hit cells."""
    pos = {(x, y) for x, y, _, _ in cells}
    if not layout:
        return len(pos)
    offsets = Counter((hx - cx, hy - cy) for hx, hy in pos for cx, cy in layout)
    best = max(offsets.values()) if offsets else 0
    return best


def analyse(d, ix):
    items = d["items"]
    prefer_keys = set()
    ram = []
    for r in d["rom_text"]:
        src = int(r["src"], 16)
        if src >= 0x200000:
            k = ix.by_cpu.get(src)
            if k:
                prefer_keys.add(k)
        else:
            ram.append(r)
    prefer = frozenset(prefer_keys)
    # RAM sources drawn in the ROM's glyphs (a name typed without the pack, kept in the
    # save): their one-byte glyphs as characters, to name glyph runs that show them
    ram_text = {}
    for r in ram:
        b = bytes.fromhex(r["bytes"])
        t = ""
        for x in b:
            if x == 0:
                break
            ch = ix.cm.glyph_text.get(x, "?")
            t += ch if len(ch) == 1 else "?"
        if len(t.replace("?", "")) >= 1:
            ram_text[int(r["src"], 16)] = t
    groups = {}   # label -> dict(kind, frames, first, png, box, what)
    real_frames = stray_frames = saved_frames = 0

    def add(label, kind, seg, box, what):
        g = groups.setdefault(label, dict(kind=kind, frames=0, first=seg["first"], last=seg["last"], png="",
                                          box=list(box), what=what, segments=0))
        if g.get("_seg") is not seg:   # a segment counts once per group, however many runs it has
            g["_seg"] = seg
            g["frames"] += seg["frames"]
            g["segments"] += 1
        g["last"] = max(g["last"], seg["last"])
        if not g["png"] and seg["png"]:
            g["png"] = seg["png"]
        b = g["box"]
        g["box"] = [min(b[0], box[0]), min(b[1], box[1]), max(b[2], box[2]), max(b[3], box[3])]

    for seg in d["segments"]:
        real = False
        stray = False
        saved = False
        for layer, y, x0, x1, gl in runs_of(seg["hits"]):
            s = ix.chars(gl)
            in_ram = [src for src, t in ram_text.items() if s and s in t]
            keys, n = ix.find(s, prefer) if len(s.replace("?", "")) >= 2 and not in_ram else ([], 0)
            if in_ram:
                add("RAM string 0x%06X %s" % (in_ram[0], ram_text[in_ram[0]]), "ram", seg, (x0, y, x1, y + 8), s)
                saved = True
                continue
            elif keys:
                label = "text " + ", ".join(keys) + (" (+%d more)" % (n - len(keys)) if n > len(keys) else "")
                add(label, "text", seg, (x0, y, x1, y + 8), s)
            else:
                add("unknown glyphs " + s, "unknown", seg, (x0, y, x1, y + 8), s)
            real = True
        per = defaultdict(list)
        common = defaultdict(int)
        for kind, gid, layer, x, y in seg["hits"]:
            if kind == "p":
                if items[gid].endswith("~common"):  # art several items share (a label frame)
                    common[items[gid].split("~")[0]] += 1
                    continue
                per[items[gid].split("~")[0]].append((x, y, layer, items[gid].endswith("~shared")))
        for item in common:
            if item not in per:
                stray = True
        for item, cells in per.items():
            n = arranged(cells, ix.layout.get(item))
            total = max(1, ix.cells.get(item, 1))
            box = (min(c[0] for c in cells), min(c[1] for c in cells), max(c[0] for c in cells) + 8,
                   max(c[1] for c in cells) + 8)
            if n >= max(3, 0.25 * total) or (total <= 3 and n == total):
                add("picture " + item, "picture", seg, box, ix.what.get(item, {}).get("what", ""))
                real = True
            else:
                add("stray " + item, "stray", seg, box, "%d of %d cells" % (n, total))
                stray = True
        if real:
            real_frames += seg["frames"]
        elif saved:
            saved_frames += seg["frames"]
        elif stray:
            stray_frames += seg["frames"]
    for r in ram:
        b = bytes.fromhex(r["bytes"])
        groups.setdefault("RAM source 0x%s" % r["src"][2:], dict(
            kind="ram", frames=0, first=r["first_frame"], last=r["first_frame"], png="", box=[0, 0, 0, 0],
            what="drawn %d times in the ROM's glyphs; first bytes %s" % (r["draws"], b[:12].hex()), segments=0))
    for g in groups.values():
        g.pop("_seg", None)
    return dict(script=d["script"], bot=d["bot"], language=d["language"], frames=d["frames"], every=d["every"],
                checked=d["checked"], frames_with_japanese=real_frames * d["every"], stray_frames=stray_frames * d["every"],
                saved_name_frames=saved_frames * d["every"],
                pack_items_shown=d["pack_items_shown"], groups=groups)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("dirs", nargs="+")
    ap.add_argument("--source", default=str(ROOT / "work/l10n/ja.json"))
    ap.add_argument("--export", default=str(ROOT / "work/done/export"))
    ap.add_argument("--out")
    a = ap.parse_args()
    ix = Index(a.source, a.export)
    runs = []
    for d in a.dirs:
        p = Path(d)
        files = [p / "leftover.json"] if (p / "leftover.json").exists() else sorted(p.glob("*/leftover.json"))
        for f in files:
            r = analyse(json.loads(f.read_text()), ix)
            r["dir"] = str(f.parent)
            runs.append(r)
    lines = []
    for r in runs:
        name = Path(r["dir"]).name
        lines.append("## %s (%s, %d frames, every %d)" % (name, r["language"], r["frames"], r["every"]))
        lines.append("frames with Japanese: %d of %d; only a RAM string (typed name): %d more; stray-tile frames: %d; "
                     "pack items shown: %d" % (r["frames_with_japanese"], r["frames"], r["saved_name_frames"],
                                              r["stray_frames"], len(r["pack_items_shown"])))
        for label, g in sorted(r["groups"].items(), key=lambda kv: (kv[1]["kind"] == "stray", -kv[1]["frames"])):
            lines.append("  %-8s %-60s frames %6d (%d-%d) box %s %s  %s" % (
                g["kind"], label[:60], g["frames"] * r["every"], g["first"], g["last"], g["box"], g["png"],
                g["what"][:60]))
    text = "\n".join(lines) + "\n"
    if a.out:
        Path(a.out).write_text(text)
        Path(a.out).with_suffix(".json").write_text(json.dumps(runs, ensure_ascii=False, indent=1) + "\n")
    sys.stdout.write(text)


if __name__ == "__main__":
    main()
