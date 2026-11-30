#!/usr/bin/env python3
"""ROM-free tests of the Python side of the language-pack tools (run by ctest as l10n_python).

- the tag codec: parse/format/encode round trips on made-up strings, and the error cases
- line layout on the cases shared with the C++ test (testdata/fit_vectors.json) and the
  tiles/characters of the encoding cases (testdata/layout_vectors.json)
- font conversion: a made-up BDF -> .hex8, proportional and CF2 Mono 8 style
- the validator (check.py) on a made-up source and language file
- the pseudo-locale generator on a made-up source
- tables kept in two places: glyph names (l10n_tags.cpp vs config/charmap.tbl), the fixed
  strings in the program and the RAM formats (export.py vs l10n.cpp), the line-break
  classes (cf2text.py vs l10n_layout.cpp)
"""
import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import cf2text  # noqa: E402

ROOT = HERE.parents[1]
DATA = HERE / "testdata"


class Codec(unittest.TestCase):
    def setUp(self):
        self.cm = cf2text.Charmap()

    def test_roundtrip_made_up_bytes(self):
        cases = [
            bytes([0x08, 0x02, 0x41, 0x42, 0x0B, 0x60, 0x01, 0x05, 0x10, 0x0C, 0x00]),
            bytes([0x0E, 0x02, 0x00, 0x01, 0x0B, 1, 0, 0, 1, 0, 0, 0x60, 0x0B, 5, 0, 1, 0, 0, 0, 0x61, 0x12, 0x0B, 0x00]),
            bytes([0x18, 0x19, 0x1A, 0x09, 0x41, 0x0B, 0x42, 0x0B, 0x00]),
            bytes([0x01, 0xE5, 0x20, 0x0F, 0x02, 0x00, 0x00]),
        ]
        for raw in cases:
            toks, end = cf2text.decode(raw, 0, self.cm)
            self.assertEqual(end, len(raw) - 1)
            text = cf2text.format_tags(toks, self.cm)
            again = cf2text.parse_tags(text, self.cm)
            self.assertEqual(cf2text.encode_rom(again, self.cm), raw, text)

    def test_icons_are_tags(self):
        toks, _ = cf2text.decode(bytes([0x01, 0xE5, 0x00]), 0, self.cm)
        self.assertTrue(cf2text.format_tags(toks, self.cm).startswith("{g:"))

    def test_part(self):
        toks = cf2text.parse_tags("{part} deck", self.cm)
        self.assertEqual(toks[0], ("part",))
        self.assertEqual(cf2text.format_tags(toks, self.cm), "{part} deck")

    def test_errors(self):
        d = json.loads((DATA / "layout_vectors.json").read_text(encoding="utf-8"))
        for c in d["errors"]:
            with self.assertRaises(cf2text.TagError, msg=c["why"]):
                cf2text.parse_tags(c["text"], self.cm)

    def test_structure_ignores_item_x(self):
        a = cf2text.parse_tags("{menu:2,0,1}{item:1,0,0,1,0,0}A{item:5,0,1,0,0,0}B", self.cm)
        b = cf2text.parse_tags("{menu:2,0,1}{item:2,0,0,1,0,0}xx{item:9,0,1,0,0,0}y", self.cm)
        c = cf2text.parse_tags("{menu:2,0,1}{item:2,1,0,1,0,0}xx{item:9,0,1,0,0,0}y", self.cm)
        self.assertEqual(cf2text.structure(a), cf2text.structure(b))
        self.assertNotEqual(cf2text.structure(a), cf2text.structure(c))


def row_text(line, b, e):
    out = []
    for p in line[b:e]:
        out.append("#" if p[0] == "tiles" else "|" if p[0] == "col" else "" if p[0] == "zwsp" else p[1])
    return "".join(out)


class Layout(unittest.TestCase):
    def test_fit_cases(self):
        chain = cf2text.Chain([cf2text.Font(DATA / "test2.hex8")])
        cm = cf2text.Charmap()
        d = json.loads((DATA / "fit_vectors.json").read_text(encoding="utf-8"))
        self.assertGreaterEqual(len(d["cases"]), 20)
        for c in d["cases"]:
            toks = cf2text.parse_tags(c["text"], cm)
            line = cf2text.lines_of(toks, c.get("inserts"))[0]
            rows, clipped, _ = cf2text.fit(line, chain, c["room"], c.get("mode", "wrap"), c.get("start", 0))
            got = [[row_text(line, b, e), t] for b, e, t in rows]
            self.assertEqual(got, c["rows"], c["text"])
            self.assertEqual(clipped, c.get("clipped", False), c["text"])

    def test_encode_cases(self):
        chain = cf2text.Chain([cf2text.Font(DATA / "test.hex8")])
        cm = cf2text.Charmap()
        d = json.loads((DATA / "layout_vectors.json").read_text(encoding="utf-8"))
        for c in d["cases"]:
            toks = cf2text.parse_tags(c["text"], cm)
            lay = cf2text.analyse(toks, chain, fixed=c.get("fixed"))
            self.assertEqual(lay["tiles"], c["tiles"], c["text"])
            self.assertEqual(len(lay["chars"]), c["chars"], c["text"])
            self.assertEqual("".join(sorted(lay["missing"])), c.get("missing", ""), c["text"])
        for c in d["encode_errors"]:
            toks = cf2text.parse_tags(c["text"], cm)
            lay = cf2text.analyse(toks, chain, fixed=c.get("fixed"))
            plain_bad = c.get("plain") and any(t[0] not in ("text", "g", "col") for t in toks)
            part_bad = not c.get("ram") and any(t[0] == "part" for t in toks)
            self.assertTrue(lay["errors"] or plain_bad or part_bad, c["why"])

    def test_old_pair_rule_still_holds_for_mono(self):
        # CF2 Mono 8 (advances 4 and 8): proportional packing gives the old pairs
        chain = cf2text.Chain([cf2text.Font(DATA / "test.hex8")])
        line = cf2text.lines_of(cf2text.parse_tags("ABa가", cf2text.Charmap()))[0]
        self.assertEqual(cf2text.measure(line, chain), 3)


BDF = """STARTFONT 2.1
FONT -test-
SIZE 8 75 75
FONTBOUNDINGBOX 8 9 0 -1
CHARS 4
STARTCHAR A
ENCODING 65
DWIDTH 5 0
BBX 4 7 0 0
BITMAP
60
90
90
F0
90
90
90
ENDCHAR
STARTCHAR i
ENCODING 105
DWIDTH 2 0
BBX 1 6 0 0
BITMAP
80
00
80
80
80
80
ENDCHAR
STARTCHAR W
ENCODING 87
DWIDTH 10 0
BBX 9 7 0 0
BITMAP
8080
8080
8880
8880
5500
5500
2200
ENDCHAR
STARTCHAR tall
ENCODING 66
DWIDTH 5 0
BBX 4 9 0 0
BITMAP
F0
F0
F0
F0
F0
F0
F0
F0
F0
ENDCHAR
ENDFONT
"""


class FontConvert(unittest.TestCase):
    def test_bdf(self):
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "t.bdf"
            src.write_text(BDF)
            out = Path(d) / "t.hex8"
            r = subprocess.run([sys.executable, str(HERE / "font.py"), str(src), str(out), "--name", "T",
                                "--ranges", "0041-0042,0057,0069"], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            f = cf2text.Font(out)
            self.assertEqual(f.name, "T")
            self.assertEqual(f.glyphs["A"].advance, 5)
            self.assertEqual(f.glyphs["A"].rows[0], 0x6000)  # top row of A on row 0 (baseline 6)
            self.assertEqual(f.glyphs["i"].advance, 2)
            self.assertEqual(f.glyphs["W"].advance, 10)        # wider than a tile: 16-px rows
            self.assertEqual(f.glyphs["W"].rows[6], 0x2200)
            self.assertNotIn("B", f.glyphs)                    # 9 rows do not fit
            self.assertIn("U+0042", r.stdout)
            r = subprocess.run([sys.executable, str(HERE / "font.py"), str(src), str(out), "--name", "T", "--mono",
                                "--ranges", "0041,0069"], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            f = cf2text.Font(out)
            self.assertEqual(f.glyphs["A"].advance, 8)  # the mono rule: wider than 4 -> full width
            self.assertEqual(f.glyphs["i"].advance, 4)


class Validator(unittest.TestCase):
    def run_check(self, strings, font=None):
        src = {"format": "cf2-l10n-source/1", "entries": {
            "text.1": {"kind": "story", "ja": "{speaker:2}AB{br}CD", "layout": {"source": "probe", "dialogue": True, "line": 4}},
            "text.2": {"kind": "system", "ja": "A{name:player}B{yesno}"},
            "text.3": {"kind": "card_text", "ja": "AB", "layout": {"source": "probe", "line": 2, "tiles": 4}},
            "card.1.name": {"kind": "card_name", "ja": "AB", "layout": {"source": "probe", "tiles": 2}},
            "code.206199": {"kind": "prompt_label", "ja": "AB", "fixed": 3},
            "ram.1": {"kind": "ram_format", "ja": "{part}AB", "layout": {"source": "probe", "line": 4, "tiles": 4}},
        }}
        with tempfile.TemporaryDirectory() as d:
            sp = Path(d) / "ja.json"
            sp.write_text(json.dumps(src), encoding="utf-8")
            lp = Path(d) / "xx.json"
            lp.write_text(json.dumps({"format": "cf2-l10n/1", "language": "xx",
                                      "fonts": [str(DATA / (font or "test.hex8"))], "strings": strings}),
                          encoding="utf-8")
            r = subprocess.run([sys.executable, str(HERE / "check.py"), str(lp), "--source", str(sp)],
                               capture_output=True, text=True)
            return r.returncode, r.stdout + r.stderr

    def test_good(self):
        # the dialogue line wraps (rows of 4 tiles): fine, the box pages
        code, out = self.run_check({"text.1": "{speaker:2}ABAB ABABAB{br}AB", "text.2": "{name:player}{yesno}",
                                    "text.3": "ABAB ABAB", "card.1.name": "ABAB", "code.206199": "A{col:2}B",
                                    "ram.1": "{part}A"})
        self.assertEqual(code, 0, out)
        self.assertIn("6 translated", out)

    def test_bad(self):
        code, out = self.run_check({"text.1": "{speaker:3}ABAB", "text.2": "{yesno}", "card.1.name": "A{yesno}",
                                    "text.3": "ABAB ABAB ABAB", "code.206199": "ABABAB{col:1}", "text.99": "A",
                                    "ram.1": "AB"})
        self.assertEqual(code, 1)
        self.assertIn("text.99: unknown key", out)
        self.assertIn("text.1: structural tags differ", out)
        self.assertIn("text.2: structural tags differ", out)
        self.assertIn("card.1.name: {yesno} is not allowed", out)
        self.assertIn("code.206199: {col:1}", out)
        self.assertIn("text.3: 3 rows of 2 tiles, the area has 2 rows", out)
        self.assertIn("ram.1: {part} must appear exactly once", out)

    def test_clipped_name(self):
        code, out = self.run_check({"card.1.name": "ABABABAB"})
        self.assertEqual(code, 1)
        self.assertIn("card.1.name: line 1 does not fit its 2 tiles", out)


class Pseudo(unittest.TestCase):
    def test_pseudo(self):
        src = {"format": "cf2-l10n-source/1", "entries": {
            "text.1": {"kind": "story", "ja": "{speaker:2}あいうえお{br}{name:player}かきく"},
            "text.2": {"kind": "battle", "ja": "\u3000あい\u3000\u3000うえ"},
            "card.1.name": {"kind": "card_name", "ja": "テリー"},
            "code.206199": {"kind": "prompt_label", "ja": "\u3000はい", "fixed": 13},
            "code.247A56": {"kind": "name_entry", "ja": "あいう"},
        }}
        cm = cf2text.Charmap()
        chain = cf2text.Chain([cf2text.Font(ROOT / "third_party/cf2mono8/cf2mono8.hex8")])
        with tempfile.TemporaryDirectory() as d:
            sp = Path(d) / "ja.json"
            sp.write_text(json.dumps(src, ensure_ascii=False), encoding="utf-8")
            for sync in (False, True):
                out = Path(d) / "p.json"
                args = [sys.executable, str(HERE / "pseudo.py"), "--source", str(sp), "--out", str(out)]
                r = subprocess.run(args + (["--sync"] if sync else []), capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stderr)
                doc = json.loads(out.read_text(encoding="utf-8"))
                s = doc["strings"]
                self.assertNotIn("code.247A56", s)
                for k in ("text.1", "text.2", "card.1.name"):
                    toks = cf2text.parse_tags(s[k], cm)
                    want = cf2text.structure(cf2text.parse_tags(src["entries"][k]["ja"], cm))
                    self.assertEqual(cf2text.structure(toks), want, k)
                    self.assertTrue(s[k].replace("{speaker:2}", "").startswith(("[", "\u3000")), s[k])
                    self.assertFalse(any(0x3040 <= ord(c) <= 0x30FF for c in s[k]), s[k])
                if sync:  # every run exactly as wide as the Japanese
                    toks = cf2text.parse_tags(s["text.2"], cm)
                    self.assertEqual(cf2text.measure(cf2text.lines_of(toks)[0], chain), 7)
                    self.assertNotIn("numbers", doc)
                else:
                    self.assertIn("numbers", doc)
                    toks = cf2text.parse_tags(s["text.1"], cm)
                    first = cf2text.lines_of(toks)[0]
                    self.assertGreaterEqual(cf2text.measure(first, chain), 6)  # 5 tiles x 1.4 = 7


class PackPath(unittest.TestCase):
    def test_relative_with_slashes(self):
        self.assertEqual(cf2text.pack_path(ROOT / "third_party/cf2mono8/cf2mono8.hex8", ROOT / "work/l10n"),
                         "../../third_party/cf2mono8/cf2mono8.hex8")

    def test_other_drive_falls_back_to_absolute(self):
        # Windows: relpath raises ValueError across drives (CI: repo on D:, temp on C:).
        def no_relpath(*_):
            raise ValueError("path is on mount 'D:', start on mount 'C:'")
        real = cf2text.os.path.relpath
        cf2text.os.path.relpath = no_relpath
        try:
            font = ROOT / "third_party/cf2mono8/cf2mono8.hex8"
            got = cf2text.pack_path(font, Path(tempfile.gettempdir()))
        finally:
            cf2text.os.path.relpath = real
        self.assertEqual(got, font.resolve().as_posix())
        self.assertTrue(Path(got).is_absolute())


class SharedTables(unittest.TestCase):
    def test_glyph_names_match_charmap(self):
        src = (ROOT / "src/game/l10n_tags.cpp").read_text(encoding="utf-8")
        table = src[src.index("kGlyphNames[]"):src.index("};", src.index("kGlyphNames[]"))]
        pairs = re.findall(r'\{ "((?:[^"\\]|\\x[0-9A-Fa-f]{2})*)", 0x([0-9A-F]+) \}', table)
        names = {bytes(n, "latin-1").decode("unicode_escape").encode("latin-1").decode("utf-8"): int(g, 16)
                 for n, g in pairs}
        self.assertEqual(names, cf2text.Charmap().name_glyph)

    def test_code_strings_match(self):
        import export
        want = {(o + 0x200000, n) for o, n, _, _ in export.CODE_STRINGS if n}
        src = (ROOT / "src/game/l10n.cpp").read_text(encoding="utf-8")
        table = src[src.index("kCodeStrings = {"):src.index("};", src.index("kCodeStrings = {"))]
        got = {(int(a, 16), int(n)) for a, n in re.findall(r"\{ 0x([0-9A-F]+), (\d+) \}", table)}
        self.assertEqual(got, want)

    def test_ram_formats_match(self):
        import export
        want = {(k, s.hex().upper()) for k, s, _, _ in export.RAM_FORMATS}
        src = (ROOT / "src/game/l10n.cpp").read_text(encoding="utf-8")
        table = src[src.index("kRamFormats = {"):src.index("};", src.index("kRamFormats = {"))]
        got = {(k, "".join(b[2:] for b in re.findall(r"0x[0-9A-F]{2}", bs)))
               for k, bs in re.findall(r'\{ "(ram\.[0-9A-F]+)", \{ ([^}]*) \}', table)}
        self.assertEqual(got, want)

    def test_break_classes_match(self):
        src = (ROOT / "src/game/l10n_layout.cpp").read_text(encoding="utf-8")

        def cset(name):
            body = src[src.index(name):src.index('";\n', src.index(name)) + 1]
            return set("".join(re.findall(r'U"([^"]*)"', body)))
        self.assertEqual(cset("kNoBreakBefore[]"), cf2text.NO_BREAK_BEFORE)
        self.assertEqual(cset("kNoBreakAfter[]"), cf2text.NO_BREAK_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=1)
