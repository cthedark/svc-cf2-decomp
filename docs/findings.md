# Findings

A dated evidence log. Every entry names the method used and a confidence level
(confirmed / likely / guess). Corrections go below the original entry; nothing is deleted.

## 2026-11-21

- ROM file is 2,097,152 bytes (16 Mbit). Method: `ls -l`. Confidence: confirmed.
- IPS patch is 35,841 bytes. Method: `ls -l`. Confidence: confirmed.
- Expected Japanese ROM SHA-1 is `2C4FC8594F8BA2BF39E62FE8BCB79FC2DF5A83B6`
  (Vimm's Lair translation listing). Our copy is not yet hashed. Confidence: source only.
  - Update: our copy matches (CRC32 `CCBCFDA7`, MD5 `ebc0e8c33d1a5e5be5457ad988233feb`,
    SHA-1 as above). Method: `tools/rominfo.py`. Confidence: confirmed.
- Cartridge header: copyright string `COPYRIGHT BY SNK CORPORATION`, entry point `0x200040`
  (ROM offset 0x40), software ID `0x0116`, version 6, color system (`0x10`), title
  `CARD FIGHT 2`. Method: `tools/rominfo.py` reading the standard NGP header layout.
  Confidence: confirmed.
- The IPS patch has 42 records and changes 33,837 bytes, all inside 0x081027-0x0F2658. It does
  not grow the ROM. Method: `tools/rominfo.py`. Confidence: confirmed.
- Japanese text uses a custom encoding, not Shift-JIS: mostly one byte per character, with
  `0x01 xx` as a two-byte escape (a second character page), `0x00` ending a string, and `0x0B`
  probably a line break. The English patch writes plain ASCII with `@` for space and keeps
  `0x00` and `0x0B`. Method: `tools/ips_peek.py 0x0EA044 0xA0` (card ability descriptions:
  "This character doesn't ... after a single attack."). Confidence: likely; the character
  table is not decoded yet.
- 0x0E0FBC holds a table of 32-bit little-endian CPU-address pointers (e.g. `0x2E625F`) to
  strings. The patch rewrites the pointers to point at its relocated English strings.
  Method: `tools/ips_peek.py 0x0E0FBC 0x60`. Confidence: confirmed for this table.
- 0x081020 and 0x081060 start records 0x40 bytes apart that each hold a short name (the patch
  writes `oruru` into the second half of one). Probably a per-character or per-card table.
  Method: `tools/ips_peek.py 0x081020 0x50`. Confidence: guess.
- Data format survey done (details and per-claim evidence in `docs/notes-data.md`, clean
  reference in `docs/formats.md`). Summary: no compression found; font at 0x08D00C (752 8x8
  2bpp glyphs, escapes `01 xx` and `02 xx` select glyph pages 0x100 and 0x200), full charmap in
  `config/charmap.tbl` (12 kanji marked unsure); 3,655 strings (~79k characters) through a main
  text-id table at 0x0E0000, card names at 0x080000; 424 cards as 0x40-byte records from
  0x0806A4; card pictures as 298-byte tilemaps from 0x115A90 with tiles packed at
  0x13494A-0x1F4E21. Method: `tools/extract/*.py`, images checked by eye. Confidence: see
  notes-data.md per item.
  - Correction to the 0x081020 entry above: those are card records (card 38 starts at
    0x081024), not a character table.
