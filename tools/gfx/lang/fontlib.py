"""Pixel fonts for the English picture pack: the project's OFL fonts (third_party/cf2mono8,
third_party/cf2hi16) and small glyph tables of our own."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


class Font:
    """glyphs: char -> (advance, [(x, y), ...] ink pixels relative to the pen at the cell top)."""

    def __init__(self, glyphs, height, name):
        self.g, self.height, self.name = glyphs, height, name

    def width(self, text, spacing=0):
        if not text:
            return 0
        return sum(self.g[ch][0] + spacing for ch in text) - spacing - self.trail(text[-1])

    def trail(self, ch):
        adv, px = self.g[ch]
        if not px:
            return 0
        return adv - 1 - max(x for x, _ in px)

    def ink(self, text, spacing=0):
        """Ink pixels of text, pen at (0, 0)."""
        out, x = [], 0
        for ch in text:
            adv, px = self.g[ch]
            out += [(x + gx, gy) for gx, gy in px]
            x += adv + spacing
        return out

    def vbounds(self, text):
        ys = [y for _, y in self.ink(text)]
        return (min(ys), max(ys)) if ys else (0, 0)


def load_hex8(path=ROOT / "third_party/cf2mono8/cf2mono8.hex8"):
    g = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if line.startswith("#") or not line.strip():
            continue
        cp, adv, rows = line.split(":")
        adv = int(adv)
        w = 16 if len(rows) > 16 else 8
        n = len(rows) // 8 if w == 8 else len(rows) // 8
        px = []
        step = len(rows) // 8
        for r in range(8):
            v = int(rows[r * step:(r + 1) * step], 16)
            bits = step * 4
            for x in range(bits):
                if v >> (bits - 1 - x) & 1:
                    px.append((x, r))
        g[chr(int(cp, 16))] = (adv, px)
    return Font(g, 8, "cf2mono8")


def load_hexhi(path=ROOT / "third_party/cf2hi16/cf2hi16.hexhi"):
    g = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if line.startswith("#") or not line.strip():
            continue
        cp, adv, left, top, width, rows = line.split(":")
        adv, left, top, width = int(adv), int(left), int(top), int(width)
        px = []
        if width:
            nd = ((width + 7) // 8) * 2
            for r in range(len(rows) // nd):
                v = int(rows[r * nd:(r + 1) * nd], 16)
                bits = nd * 4
                for x in range(width):
                    if v >> (bits - 1 - x) & 1:
                        px.append((left + x, top + r))
        g[chr(int(cp, 16))] = (adv, px)
    return Font(g, 16, "cf2hi16")


def from_table(table, height, name, spacing=1):
    """table: char -> list of strings ('#' = ink)."""
    g = {}
    for ch, rows in table.items():
        w = max((len(r) for r in rows), default=0)
        px = [(x, y) for y, r in enumerate(rows) for x, c in enumerate(r) if c == "#"]
        g[ch] = (w + spacing, px)
    return Font(g, height, name)
