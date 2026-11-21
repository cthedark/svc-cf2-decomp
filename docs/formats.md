# Data formats

Clean reference for the ROM's data formats. Only confirmed or likely facts are here; the
evidence and the guesses are in `docs/notes-data.md`. Offsets are ROM file offsets; the CPU
address is the ROM offset + 0x200000. All multi-byte values are little-endian.

Tools (Python 3 + Pillow, output under `work/`, which is git-ignored):

| Tool | Output |
|---|---|
| `tools/extract/font.py` | `work/font/font_all.png`; with `--charmap config/charmap.tbl`, `work/font/font_check.png` (glyph + transcription) |
| `tools/extract/text.py` | `work/text/strings.json`, one `.txt` per pointer table, `unreferenced.txt`, `summary.txt` |
| `tools/extract/cards.py` | `work/cards.json`, `work/cards.txt` |
| `tools/extract/tiles.py` | `START LEN` raw tile sheets; `--survey`; `--cards` (card pictures); `--palettes` |

## ROM map (16 Mbit)

| ROM range | Contents | Confidence |
|---|---|---|
| 0x000000-0x056FFF | TLCS-900/H program (header at 0x000000, entry 0x200040) | likely (entropy, code-like byte mix) |
| 0x057000-0x061FFF | 0xFF padding | confirmed |
| 0x062000-0x062FFF | sound data, format unknown | guess |
| 0x064000-0x065FFF | Z80 sound driver program (starts `F3 31 C0 00 C3 53 02` = DI; LD SP,00C0h; JP 0253h) | likely |
| 0x066000-0x06AFFF | high-entropy sound data (samples or sequences) | guess |
| 0x06B000-0x06EFFF | 8-bit unsigned PCM samples (values cluster around 0x80) for the DACs | likely |
| 0x070000-0x07D150 | palettes (4 x 12-bit colours each) and other small tables | likely |
| 0x07F000-0x07F01B | 7-pointer table (unknown) | confirmed pointers, unknown use |
| 0x080000-0x0806A3 | card record pointer table (425 x u32) | confirmed |
| 0x0806A4-0x0870E3 | card records (425 x 0x40 bytes) | confirmed |
| 0x08D000-0x08FF0B | text font (descriptor + 752 glyphs) | confirmed |
| 0x090000-0x09FFFF | tables and tilemaps (pointer table at 0x090000, 93 entries) | guess |
| 0x0A0000-0x0DFFFF | raw 2bpp tiles: title logos, menus, frames, UI text graphics ("NEW GAME", "BATTLE", "ALL-CAPCOM") | likely (viewed) |
| 0x0E0000-0x0E61A7 | main text pointer table, indexed by text id (6250 slots, 0xFFFFFFFF = unused) | confirmed |
| 0x0E61A8-0x0FE248 | strings and menu records for the main table | confirmed |
| 0x104000-0x107FFF | graphics directory (19 pointers at 0x104000) and maps | guess |
| 0x108000-0x113FFF | raw 2bpp tiles | likely |
| 0x114000-0x115A8F | card picture directory | confirmed |
| 0x115A90-0x134949 | card picture tilemaps (425 x 298 bytes) | confirmed |
| 0x13494A-0x1F4E20 | card picture tile data (49,262 tiles, packed) | confirmed |
| 0x1F4E21-0x1FFFFF | 0xFF padding | confirmed |

No compression has been found. Every graphics region decoded so far is raw 2bpp tiles. The
card tile blobs are packed back to back at odd addresses, sometimes overlapping by 1-3 bytes,
which makes the region look like noise when rendered at a fixed 16-byte alignment.

## Hardware formats (K2GE)

Source: the ares emulator's K2GE implementation (ISC), `ares/ngp/kge/memory.cpp` and
`color.cpp` (fetched 2026-11-21).

- Tile (character): 16 bytes, 8 rows of 2 bytes. Read as a little-endian u16, bits 15-14 are
  pixel 0 (leftmost) and bits 1-0 are pixel 7. Colour 0 is transparent on scroll planes and sprites.
- Scroll-plane tilemap entry, u16: bits 0-8 tile number, bits 9-12 colour palette (colour mode),
  bit 13 palette select (monochrome mode), bit 14 vertical flip, bit 15 horizontal flip.
- Colour, u16: bits 0-3 red, 4-7 green, 8-11 blue, bits 12-15 unused. A palette is 4 colours (8 bytes).

## Text

### Encoding

| Bytes | Meaning |
|---|---|
| `00` | end of string |
| `0B` | line break |
| `01 xx` | glyph 0x100 + xx (mostly kanji) |
| `02 xx` | glyph 0x200 + xx (bold Latin font, icons, more kanji) |
| `08 xx` | control with one parameter: starts a dialogue line, xx = speaker (likely) |
| `0E xx` | control with one parameter; starts a menu record (see below) |
| `10`, `11` | player name, opponent name (likely) |
| `12`, `13` | inserted card or effect name (likely) |
| `18` | inserted number (likely) |
| other `02`-`1F` | controls, meaning unknown (09, 0A, 0C, 0D, 14, 15, 19 seen) |
| `20`-`FF` | glyph N |

Single-byte glyphs: `20` transparent blank, `40` opaque blank (the normal space; the English
patch writes `@` for it), `21`-`3F` punctuation and digits (`30`-`39` = 0-9), `41`-`5A` A-Z,
`5B` 。, `5C` 、, `60`-`AF` hiragana in gojūon order (あ…ん, small ぁ…っ, then が…ぽ),
`B0`-`FF` katakana in the same order. There are no lowercase Latin letters in the font. The
full table is `config/charmap.tbl`.

### Font

- Descriptor at 0x08D000: u32 pointer to 0x28D004; at 0x08D004 {u16 0, u32 glyph data
  0x28D00C, u16 count 0x02F0}.
- Glyph N = the 2bpp tile at ROM 0x08D00C + 16 * N, for N = 0x000-0x2EF. Text glyphs use
  colour 1 as background and colour 3 as ink, with an empty top row.
- 0x000-0x01F: frame pieces and labels (BP/SP/UP, white-on-grey digits) used by tilemaps.
- 0x100-0x1DF: 224 kanji and symbols; 0x1E5-0x1FF: icons (★, ■ ● ▲ ability marks, HP, SP).
- 0x200-0x20C: picture glyphs; 0x22F-0x25A: bold Latin font (/, 0-9, A-Z); 0x260-0x2B6: 87 more kanji.
- 0x2B7-0x2EF: blank.

### Pointer tables

- Main table 0x0E0000: u32 CPU pointers. The slot number is a text id (slot = (pointer
  location − 0x0E0000) / 4). Card records refer to text by these ids. Sections:

| Text ids | Pointer locations | Contents | Strings |
|---|---|---|---|
| 0-999 | 0x0E0000-0x0E0F9F | system: menus, options, save, link, trade machine | 247 |
| 1000-1999 | 0x0E0FA0-0x0E1F3F | battle messages and battle tutorial | 336 |
| 2000-2424 | 0x0E1F40-0x0E25E3 | card ability text, id = 2000 + card number | 425 |
| 2500-2924 | 0x0E2710-0x0E2DB3 | card profile (flavour) text, id = 2500 + card number | 425 |
| 3000-3099 | 0x0E2EE0-0x0E306F | story character names | 34 |
| 3100-3199 | 0x0E3070-0x0E31FF | rules help pages | 28 |
| 3200-3520 | 0x0E3200-0x0E3703 | support ("援護") hints, id = 3200 + card number | 321 |
| 3553-6249 | 0x0E3784-0x0E61A7 | story scenes | 1390 |

- Card table 0x080000 (card names, see Cards).
- 0x042EF8: 24 pointers to fixed-width ASCII labels (NORMAL, VERSUS, MACHINE1, …, AC RE):
  a debug or test menu.

### Menu records

Some main-table entries point at a menu, not a plain string (likely):
`[08 ss] 0E a b c 0B`, then items of `x y up down left right label… 0B`, then `00`. x/y are
the cursor cell and up/down/left/right are item indices for cursor movement. `text.py` parses
these into items. Prompt strings sometimes follow a menu record without their own pointer.

### Size

3,655 referenced strings, 99,632 bytes, about 79,000 visible characters (see
`work/text/summary.txt`). By kind: story 31.7k, card profiles 16.8k, card abilities 9.7k,
support hints 6.3k, battle 5.4k, system 3.3k, rules help 3.5k, card and character names 2.0k. The card records
add 220 ability names (1,239 bytes).

## Cards

### Record table

0x080000 holds 425 u32 CPU pointers, one per card number 0-424, to 0x40-byte records stored
contiguously from 0x0806A4. Card 0 is all zeros.

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0x00 | 16 | card name, 0x00-padded (main-text encoding) | confirmed |
| 0x10 | 16 | ability (move) name, empty if none | likely |
| 0x20 | u8 | rarity 0-4 (counts 143/130/88/47/16) | likely; letter grades unconfirmed |
| 0x21 | u8 | always 0 | confirmed |
| 0x22 | u8 | ability effect number | likely |
| 0x23 | u8 | ability kind: 1 = ■ activated (the user freezes), 2 = ● passive, 3 = ▲ on entering play, 0 = none | likely |
| 0x24 | u16 | ability text id (2000 + n), 0 if none | confirmed |
| 0x26 | u16 | profile text id (2500 + n) | confirmed |
| 0x28 | u8 | BP / 100 (characters; 0 for action cards) | likely |
| 0x29 | u8 | SP: SP value for characters, SP cost for action cards | likely |
| 0x2A | 3 x u16 | support partners: card numbers 1-320, 0 = none | likely |
| 0x30 | u16 | always 0 | confirmed |
| 0x32 | u8 | unknown (0-18, 109, 110) | unknown |
| 0x33-0x3F | | always 0 | confirmed |

Every card that shares an (effect, kind) pair also has identical ability text, so the pair
is the ability's identity.

Card number ranges: 1-160 SNK characters, 161-320 Capcom characters, 321-424 action cards (AC)
and reaction cards (RE). The record does not hold a field that separates AC from RE. The
split is probably fixed by number in code (open question).

## Card pictures

- Directory 0x114000: 425 u32 CPU pointers (card 0-424) to 4-byte entries {u16 length = 8,
  u16 offset}. 0x110000 + offset is an 8-byte record {u16 0x0400, 24-bit CPU pointer to the
  tilemap, u8 1, u16 1 (5 for one card)}.
- Tilemap, 298 bytes: header `DC C0 09 08`, then 8 rows x 18 u16 entries, then a trailer
  {u16 tile data size in 16-bit words, 24-bit CPU pointer to tile data, u8 0}. Size / 8 = tile count.
- Tile number t (1-based) is the 16-byte tile at data + 16 * (t − 1). t = 0 is empty.
- Each row of 18 entries interleaves two pictures in 2-column (16 px) strips:
  A, B, A, B, A, B, A, B, A. Picture A uses columns 0,1,4,5,8,9,12,13,16,17 (80 x 64 px).
  Picture B uses columns 2,3,6,7,10,11,14,15 (64 x 64 px). Both pictures draw from the same
  tile data. B is the framed card picture (SNK cards white, Capcom cards grey). A is a second,
  different picture of the same card (role unconfirmed). Each picture uses palettes 0-5.
- Where each card's palettes are stored is not known yet.
