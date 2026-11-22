#!/usr/bin/env python3
"""Mock-ups for choosing translation fonts (docs/notes-l10n.md, "Font evaluation").

  tools/l10n/font_eval.py BASE.png OUTDIR --galmuri DIR [--rom ROM]

BASE.png is an in-game frame of the dialogue box (from cf2-l10n-shot). The three text rows
of the box are at y = 116, 126 and 136 (8 px each), from x = 8, 18 tiles wide (found by
diffing a Japanese and a translated frame). Each option clears those rows and draws the same
made-up sample lines; tile fonts at the game's resolution, the high-resolution layer on a
4x picture. Writes one PNG per option and options.png with all of them.

Options:
  rom_caps    ROM font, one glyph per tile, capitals only (what the ROM can show)
  mono_half   CF2 Mono 8 (GalmuriMono7), two half-width glyphs per tile (the loader's layout)
  prop7       Galmuri7 proportional, laid out by pixels (needs per-line tiles)
  hangul8     CF2 Mono 8 Hangul, one syllable per tile (the loader's layout)
  hires_en / hires_ko   Galmuri11 at 2x over the picture scaled 4x: a text layer the
              frontend would draw above the 160x152 picture
"""
import argparse
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import font as fontconv  # noqa: E402
from cf2text import Charmap, Font  # noqa: E402

ROWS = (116, 126, 136)
X0, WIDTH = 8, 18 * 8
INK = (255, 255, 255)
EN = ["Sample line one: a quick brown fox", "jumps over the lazy dog, twice.", "(Made-up test text, not the game.)"]
KO = ["시험용 문장입니다. 한글 확인!", "다람쥐 헌 쳇바퀴에 타고파.", "(게임 원문이 아닌 예시)"]


def clear(img, scale=1):
    px = img.load()
    for y0 in ROWS:
        for y in range(y0 * scale, (y0 + 8) * scale):
            bg = px[2 * scale, y]
            for x in range(X0 * scale, (X0 + WIDTH) * scale):
                px[x, y] = bg


def put(img, x, y, rows8, adv, scale=1):
    px = img.load()
    for r in range(8):
        for c in range(adv):
            if rows8[r] >> (7 - c) & 1:
                for dy in range(scale):
                    for dx in range(scale):
                        X, Y = (x + c) * scale + dx, (y + r) * scale + dy
                        if 0 <= X < img.width and 0 <= Y < img.height:
                            px[X, Y] = INK


def tile_lines(img, lines, font, pair):
    for y, line in zip(ROWS, lines):
        x, pending = X0, False
        for ch in line:
            adv, rows = font.glyphs.get(ch, font.glyphs["?"])
            if adv == 4 and pair:
                put(img, x + (4 if pending else 0), y, rows, 4)
                if pending:
                    x += 8
                pending = not pending
            else:
                if pending:
                    x += 8
                    pending = False
                put(img, x, y, rows, 8)
                x += 8


def rom_caps(img, rom, cm):
    for y, line in zip(ROWS, EN):
        x = X0
        for ch in line.upper():
            g = cm.char_glyph.get(ch, cm.char_glyph.get("?"))
            if ch == " ":
                g = 0x40
            data = rom[0x08D00C + 16 * g:0x08D00C + 16 * g + 16]
            rows = []
            for r in range(8):
                v = data[2 * r] | data[2 * r + 1] << 8
                rows.append(sum(0x80 >> p for p in range(8) if (v >> (14 - 2 * p)) & 2))
            if x + 8 <= X0 + WIDTH:
                put(img, x, y, rows, 8)
            x += 8


def bdf_cells(path):
    g = fontconv.read_bdf(path)
    return g


def draw_bdf(img, lines, glyphs, scale, top_pad, row_pitch=None, x0=X0, base_rows=ROWS, scale_px=1):
    """Proportional text from a BDF, pixel-placed; `scale_px` draws each font pixel this big."""
    px = img.load()
    for y0, line in zip(base_rows, lines):
        x = x0 * scale
        for ch in line:
            gl = glyphs.get(ord(ch)) or glyphs.get(ord("?"))
            w, h, xo, yo = gl["bbx"]
            asc = 9  # Galmuri ascent in these sizes, close enough for a mock
            top = y0 * scale + top_pad + (asc - (yo + h)) * scale_px
            for i, (hexrow,) in enumerate(gl["rows"]):
                bits = int(hexrow, 16)
                nb = len(hexrow) * 4
                for c in range(w):
                    if bits >> (nb - 1 - c) & 1:
                        for dy in range(scale_px):
                            for dx in range(scale_px):
                                X = x + (xo + c) * scale_px + dx
                                Y = top + i * scale_px + dy
                                if 0 <= X < img.width and 0 <= Y < img.height:
                                    px[X, Y] = INK
            x += gl["adv"] * scale_px


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("base")
    ap.add_argument("out")
    ap.add_argument("--galmuri", required=True, help="folder with the Galmuri release's .bdf files")
    ap.add_argument("--rom")
    a = ap.parse_args()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    base = Image.open(a.base).convert("RGB")
    rom_path = Path(a.rom) if a.rom else next((HERE.parents[1] / "rom").glob("*.ngc"))
    rom = rom_path.read_bytes()
    mono = Font(HERE.parents[1] / "third_party/cf2mono8/cf2mono8.hex8")
    gal = Path(a.galmuri)
    made = []

    def save(name, img, scale=4):
        img = img if img.width > 160 else img.resize((160 * scale, 152 * scale), Image.NEAREST)
        img.save(out / (name + ".png"))
        made.append((name, img))

    img = base.copy(); clear(img); rom_caps(img, rom, Charmap()); save("rom_caps", img)
    img = base.copy(); clear(img); tile_lines(img, EN, mono, True); save("mono_half", img)
    img = base.copy(); clear(img); draw_bdf(img, EN, bdf_cells(gal / "Galmuri7.bdf"), 1, -2); save("prop7", img)
    img = base.copy(); clear(img); tile_lines(img, KO, mono, True); save("hangul8", img)
    g11 = bdf_cells(gal / "Galmuri11.bdf")
    for name, lines in (("hires_en", EN), ("hires_ko", KO)):
        big = base.resize((640, 608), Image.NEAREST)
        clear(big, 4)
        draw_bdf(big, lines, g11, 4, -4, scale_px=2)
        save(name, big)
    sheet = Image.new("RGB", (2 * 640 + 8, 3 * 608 + 16), (40, 40, 40))
    for i, (name, im) in enumerate(made):
        sheet.paste(im, ((i % 2) * 648, (i // 2) * 616))
    sheet.save(out / "options.png")
    print("wrote", ", ".join(n for n, _ in made), "and options.png to", out)


if __name__ == "__main__":
    main()
