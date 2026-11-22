# CF2 Mono 8

An 8x8 pixel font for the translations of this project: half-width Latin (4 px, two
characters per 8x8 tile) and full-width Hangul (all 11,172 syllables, 7x7 in an 8x8 cell),
plus CJK punctuation, jamo, arrows and a few symbols. 11,530 glyphs.

It is a **modified version of GalmuriMono7** from Galmuri v2.40.4 by Lee Minseo
(<https://github.com/quiple/galmuri>, release asset `Galmuri-v2.40.4.zip`, file
`GalmuriMono7.bdf`, SHA-256 `089d8f9cbb4f037d39f136e23827caed7001f9cf1153de5c8069835e768709a4`).
Changes: converted from BDF to this project's `.hex8` text format, every glyph placed in an
8x8 cell with the baseline on row 6, and reduced to the ranges listed in
`tools/l10n/font.py` (53 glyphs that do not fit 8x8, such as accented capitals, are left out).

Licence: SIL Open Font License 1.1, in `LICENSE` (copyright notice of the original kept).
Galmuri declares no Reserved Font Name; the modified version still has its own name, as
the project's localisation rules ask for converted fonts.

Regenerate:

```
tools/l10n/font.py GalmuriMono7.bdf third_party/cf2mono8/cf2mono8.hex8 --name "CF2 Mono 8"
```

Format of `cf2mono8.hex8`: docs/l10n.md ("Fonts").
