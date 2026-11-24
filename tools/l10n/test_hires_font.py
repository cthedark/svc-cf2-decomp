#!/usr/bin/env python3
"""ROM-free tests of tools/l10n/font.py --hires (hi-res fonts for the hi-res text layer,
docs/upscale.md "Hi-res text"): a made-up BDF converts to the expected .hexhi lines, the
reader reads them back, and the committed third_party/cf2hi16 font is well formed."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import font  # noqa: E402

BDF = """STARTFONT 2.1
FONT test
SIZE 16 75 75
FONTBOUNDINGBOX 16 16 0 -2
CHARS 3
STARTCHAR A
ENCODING 65
DWIDTH 8 0
BBX 4 4 1 0
BITMAP
F0
90
90
F0
ENDCHAR
STARTCHAR g
ENCODING 103
DWIDTH 6 0
BBX 2 3 0 -2
BITMAP
C0
40
C0
ENDCHAR
STARTCHAR tall
ENCODING 66
DWIDTH 8 0
BBX 2 17 0 -2
BITMAP
""" + "C0\n" * 17 + """ENDCHAR
ENDFONT
"""


class HiresFont(unittest.TestCase):
    def test_convert_and_read(self):
        with tempfile.TemporaryDirectory() as d:
            src, out = Path(d) / "t.bdf", Path(d) / "t.hexhi"
            src.write_text(BDF, encoding="utf-8")
            r = subprocess.run([sys.executable, str(HERE / "font.py"), "--hires", "2", str(src), str(out),
                                "--name", "T", "--ranges", "0041-0042,0067"], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("1 do not fit", r.stdout)  # 'tall' (17 rows)
            lines = [x for x in out.read_text(encoding="utf-8").splitlines() if not x.startswith("#")]
            # A: baseline row 13, 4 rows tall above it -> top 10; left bearing 1
            self.assertEqual(lines[0], "0041:8:1:10:4:F09090F0")
            # g: 1 row above the baseline row 13 and 2 below -> top 13
            self.assertEqual(lines[1], "0067:6:0:13:2:C040C0")
            scale, glyphs = font.read_hires(out)
            self.assertEqual(scale, 2)
            self.assertEqual(glyphs[0x41], (8, 1, 10, 4, [0xF0, 0x90, 0x90, 0xF0]))

    def test_line_rules(self):
        ink = {(0, 0), (31, 0)}
        self.assertEqual(font.hires_line(0x57, 32, ink, 13, 16), "0057:32:0:13:32:80000001")
        self.assertIsNone(font.hires_line(0x57, 32, {(0, 0), (32, 0)}, 13, 16))  # 33 columns
        self.assertIsNone(font.hires_line(0x57, 8, {(0, 14)}, 13, 16))            # above the cell
        self.assertEqual(font.hires_line(0x20, 5, set(), 13, 16), "0020:5:0:0:0:")

    def test_committed_font(self):
        path = ROOT / "third_party/cf2hi16/cf2hi16.hexhi"
        scale, glyphs = font.read_hires(path)
        self.assertEqual(scale, 2)
        self.assertGreater(len(glyphs), 12000)
        for cp in (0x41, 0x67, 0xAC00, 0xD7A3, 0x3042):
            self.assertIn(cp, glyphs)
        for cp, (adv, left, top, width, rows) in glyphs.items():
            self.assertTrue(0 <= top and top + len(rows) <= 16, "U+%04X" % cp)
            self.assertTrue(0 <= width <= 32)
        self.assertIn("Lee Minseo", (ROOT / "third_party/cf2hi16/LICENSE").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
