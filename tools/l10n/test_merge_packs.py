#!/usr/bin/env python3
"""ROM-free tests of tools/l10n/merge_packs.py on made-up packs and a made-up source."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import merge_packs  # noqa: E402

DATA = HERE / "testdata"

SOURCE = {"format": "cf2-l10n-source/1", "entries": {
    "text.1": {"kind": "story", "ja": "{speaker:2}AB{br}CD", "layout": {"source": "probe", "dialogue": True, "line": 4}},
    "text.2": {"kind": "system", "ja": "AB"},
    "text.3": {"kind": "system", "ja": ""},
    "card.1.name": {"kind": "card_name", "ja": "AB", "layout": {"source": "probe", "tiles": 2}},
    "card.2.name": {"kind": "card_name", "ja": "CD", "layout": {"source": "probe", "tiles": 2}},
}}


def pack(strings, **extra):
    d = {"format": "cf2-l10n/1", "language": "xx", "name": "Made-up", "strings": strings}
    d.update(extra)
    return d


class Merge(unittest.TestCase):
    def test_later_part_overrides_with_warning(self):
        warns = []
        out = merge_packs.merge([("a.json", pack({"text.2": "AA", "card.1.name": "AB"})),
                                 ("b.json", pack({"text.2": "BB", "card.1.name": "AB"}))], warns.append)
        self.assertEqual(out["strings"], {"text.2": "BB", "card.1.name": "AB"})
        self.assertEqual(len(warns), 1)
        self.assertIn("text.2: b.json overrides a.json", warns[0])

    def test_empty_never_replaces_a_translation(self):
        warns = []
        out = merge_packs.merge([("a.json", pack({"text.2": "AA", "card.2.name": ""})),
                                 ("b.json", pack({"text.2": "", "card.2.name": "CD"}))], warns.append)
        self.assertEqual(out["strings"], {"text.2": "AA", "card.2.name": "CD"})
        self.assertEqual(len(warns), 1)
        self.assertIn("keeping the text from a.json", warns[0])

    def test_fields_and_layout(self):
        warns = []
        out = merge_packs.merge([("a.json", pack({}, font="f1", layout={"menu.auto": 1, "glossary.col1": 7},
                                                 name_entry={"pages": []})),
                                 ("b.json", pack({}, fonts=["f2", "f1"], layout={"glossary.col1": 8}))],
                                warns.append)
        self.assertEqual(out["fonts"], ["f2", "f1"])
        self.assertNotIn("font", out)
        self.assertEqual(out["layout"], {"menu.auto": 1, "glossary.col1": 8})
        self.assertEqual(out["name_entry"], {"pages": []})
        self.assertEqual(out["name"], "Made-up")
        self.assertEqual(len(warns), 2)

    def test_font_paths_follow_the_output(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d).resolve()
            (d / "parts").mkdir()
            out = merge_packs.merge([(str(d / "parts" / "a.json"), pack({}, fonts=["my.hex8", "cf2mono8"]))],
                                    lambda m: None, d)
            self.assertEqual(out["fonts"], ["parts/my.hex8", "cf2mono8"])

    def test_hires_font_and_pack_paths_follow_the_output(self):
        with tempfile.TemporaryDirectory() as t:
            d = Path(t).resolve()
            (d / "parts").mkdir()
            part = pack({}, hires_fonts=["../fonts/big.hexhi", "cf2hi16"], graphics=["../gfx/pack"])
            out = merge_packs.merge([(str(d / "parts" / "a.json"), part)], lambda m: None, d)
            self.assertEqual(out["hires_fonts"], ["fonts/big.hexhi", "cf2hi16"])
            self.assertEqual(out["graphics"], ["gfx/pack"])

    def test_other_language_refused(self):
        other = pack({})
        other["language"] = "yy"
        with self.assertRaises(SystemExit):
            merge_packs.merge([("a.json", pack({})), ("b.json", other)], lambda m: None)

    def test_coverage(self):
        rows, unknown = merge_packs.coverage({"text.2": "AA", "card.1.name": "AB", "card.2.name": "",
                                              "text.9": "X"}, SOURCE["entries"])
        self.assertEqual(rows, [("card_name", 1, 2), ("story", 0, 1), ("system", 1, 1)])
        self.assertEqual(unknown, ["text.9"])


class Command(unittest.TestCase):
    def run_merge(self, parts):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "ja.json").write_text(json.dumps(SOURCE), encoding="utf-8")
            names = []
            for i, p in enumerate(parts):
                p.setdefault("fonts", [str(DATA / "test.hex8")])
                (d / ("p%d.json" % i)).write_text(json.dumps(p), encoding="utf-8")
                names.append(str(d / ("p%d.json" % i)))
            r = subprocess.run([sys.executable, str(HERE / "merge_packs.py"), str(d / "out.json")] + names
                               + ["--source", str(d / "ja.json")], capture_output=True, text=True)
            merged = json.loads((d / "out.json").read_text(encoding="utf-8")) if (d / "out.json").exists() else None
            return r.returncode, r.stdout + r.stderr, merged

    def test_good(self):
        code, out, merged = self.run_merge([pack({"text.1": "{speaker:2}ABAB", "card.1.name": "AB"}),
                                            pack({"text.2": "ABAB", "card.2.name": "CD"})])
        self.assertEqual(code, 0, out)
        self.assertEqual(len(merged["strings"]), 4)
        self.assertIn("card_name", out)
        self.assertIn("4 / 4", out)
        self.assertIn("0 errors", out)

    def test_check_errors_fail(self):
        code, out, _ = self.run_merge([pack({"card.1.name": "ABABABAB"}), pack({"text.9": "AB"})])
        self.assertEqual(code, 1)
        self.assertIn("text.9: not in the source", out)
        self.assertIn("card.1.name: line 1 does not fit its 2 tiles", out)


if __name__ == "__main__":
    unittest.main()
