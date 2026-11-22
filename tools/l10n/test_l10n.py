#!/usr/bin/env python3
"""ROM-free tests of the Python side of the translation tools (run by ctest as l10n_python).

- the tag codec: parse/format/encode round trips on made-up strings, and the error cases
- the layout rule on the cases shared with the C++ loader test (testdata/layout_vectors.json)
- the validator (check.py) on a made-up source and language file
- tables kept in two places: glyph names (l10n_tags.cpp vs config/charmap.tbl) and the
  fixed strings in the program (export.py vs l10n.cpp)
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
        # our own byte strings using every token kind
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


class Layout(unittest.TestCase):
    def test_shared_cases(self):
        font = cf2text.Font(DATA / "test.hex8")
        cm = cf2text.Charmap()
        d = json.loads((DATA / "layout_vectors.json").read_text(encoding="utf-8"))
        for c in d["cases"]:
            toks = cf2text.parse_tags(c["text"], cm)
            lay = cf2text.layout(toks, font, fixed=c.get("fixed"))
            if c.get("fixed"):
                lay["tiles"] = max(lay["tiles"], c["fixed"])
            self.assertEqual(lay["tiles"], c["tiles"], c["text"])
            self.assertEqual(len(lay["cells"]), c["cells"], c["text"])
            if c["lines"] and not c.get("fixed"):
                self.assertEqual([n for n, _ in lay["lines"]], c["lines"], c["text"])
            if "items" in c:
                self.assertEqual([[x, y, n] for x, y, n, _ in lay["items"]], c["items"])
            self.assertEqual("".join(sorted(lay["missing"])), c.get("missing", ""))
        for c in d["encode_errors"]:
            toks = cf2text.parse_tags(c["text"], cm)
            lay = cf2text.layout(toks, font, fixed=c.get("fixed"))
            plain_bad = c.get("plain") and any(t[0] not in ("text", "g", "col") for t in toks)
            self.assertTrue(lay["errors"] or plain_bad, c["why"])


class Validator(unittest.TestCase):
    def run_check(self, strings):
        src = {"format": "cf2-l10n-source/1", "entries": {
            "text.1": {"kind": "story", "ja": "{speaker:2}AB{br}CD", "layout": {"source": "probe", "dialogue": True, "line": 4}},
            "text.2": {"kind": "system", "ja": "A{name:player}B{yesno}"},
            "card.1.name": {"kind": "card_name", "ja": "AB", "layout": {"source": "probe", "tiles": 2}},
            "code.206199": {"kind": "prompt_label", "ja": "AB", "fixed": 3},
        }}
        with tempfile.TemporaryDirectory() as d:
            sp = Path(d) / "ja.json"
            sp.write_text(json.dumps(src), encoding="utf-8")
            lp = Path(d) / "xx.json"
            lp.write_text(json.dumps({"format": "cf2-l10n/1", "language": "xx", "font": str(DATA / "test.hex8"),
                                      "strings": strings}), encoding="utf-8")
            r = subprocess.run([sys.executable, str(HERE / "check.py"), str(lp), "--source", str(sp)],
                               capture_output=True, text=True)
            return r.returncode, r.stdout

    def test_good(self):
        code, out = self.run_check({"text.1": "{speaker:2}ABAB{br}AB", "text.2": "{name:player}{yesno}",
                                    "card.1.name": "ABAB", "code.206199": "A{col:2}B"})
        self.assertEqual(code, 0, out)
        self.assertIn("4 translated", out)

    def test_bad(self):
        code, out = self.run_check({"text.1": "{speaker:3}ABABABABAB", "text.2": "{yesno}", "card.1.name": "A{yesno}",
                                    "code.206199": "ABABAB{col:1}", "text.99": "A"})
        self.assertEqual(code, 1)
        self.assertIn("text.99: unknown key", out)
        self.assertIn("text.1: structural tags differ", out)
        self.assertIn("text.1: line 1 is 5 tiles, the room is 4", out)
        self.assertIn("text.2: structural tags differ", out)
        self.assertIn("card.1.name: {yesno} is not allowed", out)
        self.assertIn("code.206199: {col:1}", out)


class SharedTables(unittest.TestCase):
    def test_glyph_names_match_charmap(self):
        src = (ROOT / "src/game/l10n_tags.cpp").read_text(encoding="utf-8")
        table = src[src.index("kGlyphNames[]"):src.index("};", src.index("kGlyphNames[]"))]
        pairs = re.findall(r'\{ "((?:[^"\\]|\\x[0-9A-Fa-f]{2})*)", 0x([0-9A-F]+) \}', table)
        names = {bytes(n, "latin-1").decode("unicode_escape").encode("latin-1").decode("utf-8"): int(g, 16)
                 for n, g in pairs}
        self.assertEqual(names, cf2text.Charmap().name_glyph)

    def test_code_strings_match(self):
        sys.path.insert(0, str(HERE))
        import export
        want = {(o + 0x200000, n) for o, n, _, _ in export.CODE_STRINGS if n}
        src = (ROOT / "src/game/l10n.cpp").read_text(encoding="utf-8")
        table = src[src.index("kCodeStrings = {"):src.index("};", src.index("kCodeStrings = {"))]
        got = {(int(a, 16), int(n)) for a, n in re.findall(r"\{ 0x([0-9A-F]+), (\d+) \}", table)}
        self.assertEqual(got, want)


if __name__ == "__main__":
    unittest.main(verbosity=1)
