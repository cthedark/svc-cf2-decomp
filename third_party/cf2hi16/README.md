# CF2 Hi 16

The default hi-res font of the hi-res text layer (docs/upscale.md, "Hi-res text"): a
16-pixel font drawn on a 16 x 16 cell per game tile (scale 2; drawn 2x at scale 4).
Latin, Latin-1, Latin Extended-A, Greek, Cyrillic, kana, CJK punctuation, jamo, all 11,172
Hangul syllables and a few symbols. 12,128 glyphs.

It is a **modified version of Galmuri11** from Galmuri v2.40.4 by Lee Minseo
(<https://github.com/quiple/galmuri>, release asset `Galmuri-v2.40.4.zip`, file
`Galmuri11.bdf`, SHA-256 `98716d08aa5762e6ce440d5a757d107cb5d3f32a53861878be06c00aacc23304`).
Changes: converted from BDF to this project's `.hexhi` text format (each glyph's bitmap
trimmed to its ink, baseline on row 13 of the 16-row cell) and reduced to the ranges
`hires` in `tools/l10n/font.py` (U+00A1 and U+00BF do not fit the cell and are left out).

Licence: SIL Open Font License 1.1, in `LICENSE` (copyright notice of the original kept).
Galmuri declares no Reserved Font Name; the modified version still has its own name, as
the project's localisation rules ask for converted fonts.

Regenerate:

```
tools/l10n/font.py --hires 2 Galmuri11.bdf third_party/cf2hi16/cf2hi16.hexhi --name "CF2 Hi 16" --ranges hires --licence "SIL Open Font License 1.1, see LICENSE in this directory."
```

Format of `cf2hi16.hexhi`: `src/hires/text_font.h` and docs/upscale.md ("Hi-res fonts").
