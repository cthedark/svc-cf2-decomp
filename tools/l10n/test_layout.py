#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The Python side of the pack layout (menu_layout.py, used by check.py) on the
cases cf2-menu-tests runs: testdata/layout_cases.json (accepted / refused) and
testdata/menu_vectors.json (menu layout results). ROM-free."""
import json
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import menu_layout as ml  # noqa: E402


def menu_of(j):
    keys = ("x", "y", "up", "down", "left", "right")
    return {"count": j["count"], "cursor": j["cursor"], "c": j["c"],
            "items": [dict(zip(keys, it), width=0) for it in j["items"]]}


class Layout(unittest.TestCase):
    def test_schema_is_json(self):
        s = ml.load_schema()
        self.assertEqual(s["format"], "cf2-layout-schema/1")
        self.assertTrue(any(f["key"] == "menu.auto" for f in s["fields"]))
        for f in s["fields"]:
            self.assertTrue(f["min"] <= f["rom"] <= f["max"], f["key"])
        err, _, _ = ml.validate_layout({})
        self.assertIsNone(err)  # the ROM's values pass the constraints

    def test_layout_cases(self):
        cases = json.loads((HERE / "testdata/layout_cases.json").read_text(encoding="utf-8"))["cases"]
        for n, c in enumerate(cases):
            err, _, _ = ml.validate_layout(c["layout"])
            self.assertEqual(err is None, c["ok"], f"case {n}: {err}")

    def test_menu_vectors(self):
        cases = json.loads((HERE / "testdata/menu_vectors.json").read_text(encoding="utf-8"))["cases"]
        for c in cases:
            m = menu_of(c["menu"])
            if "override" in c:
                err, o = ml._read_menu("menu.1", c["override"], ml.load_schema())
                self.assertIsNone(err, c["name"])
                err, t = ml.apply(m, o, c["tiles"])
            else:
                err, t = ml.lay_out(m, None, True, c["tiles"])
            self.assertEqual(err is None, c["expect"]["ok"], f"{c['name']}: {err}")
            if err is None:
                got = [[it[k] for k in ("x", "y", "up", "down", "left", "right", "width")] for it in t["items"]]
                self.assertEqual(got, c["expect"]["items"], c["name"])


if __name__ == "__main__":
    unittest.main(verbosity=1)
