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
| `tools/extract/tiles.py` | `START LEN` raw tile sheets; `--survey`; `--cards` (colour card pictures `work/gfx/cards_color.png`, layers `cards_a_color.png` / `cards_b_color.png`, grayscale `cards_a.png` / `cards_b.png`); `--card N`; `--palettes` |
| `tools/extract/screens.py` | `--backgrounds` (story backgrounds), `--pictures` (portraits, faces, card back), `--objects` (0x090000 directory list), `--provenance RAM.bin` (where a running screen's palettes and tiles come from); output `work/gfx/screens/` |

## ROM map (16 Mbit)

| ROM range | Contents | Confidence |
|---|---|---|
| 0x000000-0x056FFF | TLCS-900/H program (header at 0x000000, entry 0x200040) | likely (entropy, code-like byte mix) |
| 0x057000-0x061FFF | 0xFF padding | confirmed |
| 0x062000-0x062FFF | sound data, format unknown | guess |
| 0x064000-0x065FFF | Z80 sound driver program (starts `F3 31 C0 00 C3 53 02` = DI; LD SP,00C0h; JP 0253h) | likely |
| 0x066000-0x06AFFF | high-entropy sound data (samples or sequences) | guess |
| 0x06B000-0x06EFFF | 8-bit unsigned PCM samples (values cluster around 0x80) for the DACs | likely |
| 0x070000-0x07D15F | palette bank: palette number p = 8 bytes at 0x070000 + 8p (see Palettes); card palettes 0x073200-0x07D15F | confirmed |
| 0x07F000-0x07F4BF | palette index tables (7 pointers at 0x07F000, see Palettes) | confirmed for tables 1-3 |
| 0x080000-0x0806A3 | card record pointer table (425 x u32) | confirmed |
| 0x0806A4-0x0870E3 | card records (425 x 0x40 bytes) | confirmed |
| 0x08D000-0x08FF0B | text font (descriptor + 752 glyphs) | confirmed |
| 0x090000-0x09FFFF | graphics object directory (93 pointers at 0x090000), object entries and records, tilemaps (portraits 0x09AE3E-, faces 0x09DD24-), some tile blobs | confirmed for entries 30 and 48-92 |
| 0x0A0000-0x0DFFFF | 2bpp tile blobs packed at odd addresses (portraits, faces, title logo, duel UI, card back), plus aligned UI tiles ("NEW GAME", "BATTLE", "ALL-CAPCOM") | confirmed for the blobs named in the trailers; likely for the rest |
| 0x0E0000-0x0E61A7 | main text pointer table, indexed by text id (6250 slots, 0xFFFFFFFF = unused) | confirmed |
| 0x0E61A8-0x0FE248 | strings and menu records for the main table | confirmed |
| 0x104000-0x107623 | story background directory (17 pointers at 0x104000, 16-byte records from 0x104044) and maps (0x104154-) | confirmed |
| 0x107624-0x113FFF | background tile blobs (packed) and the shared window / text-box tiles (0x10A32D-0x10B15C) | confirmed for the blobs named in the records |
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
| `08 xx` | control with one parameter: starts a dialogue line, xx = speaker (likely); the tile renderer skips xx |
| `09` | 2-choice menu: the next 2 lines are the choices (likely) |
| `0A` | 3-choice menu: the next 3 lines are the choices (likely) |
| `0C` | yes/no prompt, cursor starts on the first choice (likely) |
| `0D` | yes/no prompt, cursor starts on the second choice (likely; used on risky confirmations such as erasing or overwriting save data) |
| `0E` | starts a menu record (see below) |
| `10`, `11` | insert the 8-byte name at RAM 0x42C0 / 0x42C8 (player / opponent name, likely) |
| `12`, `13` | insert the name (+0x00) / ability name (+0x10) of the card whose number is the next argument (confirmed: code reads the 0x080000 record table) |
| `14` | insert the string at the 16-bit RAM address given by the next argument (e.g. a deck name) |
| `15` | insert main-table string number = next argument (e.g. a pack name) |
| `16`, `17` | insert main-table string 3300 + argument / 3400 + argument |
| `18` | insert the next argument as a decimal number |
| `19` | insert a decimal number with a second argument (probably width or padding; guess) |
| `1A`-`1F` | no effect in the tile renderer |
| `20`-`FF` | glyph N |

The arguments for `12`-`19` come from a list the caller passes (read by 0x206882), not from
the string. Handlers: renderer 0x205FF1, insert table at 0x206062 (16 pointers, codes
0x10-0x1F). Method: disassembly of the renderer plus the decoded strings that use each code.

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

Header bytes (handler 0x2061E2): `a` = item count, stored in RAM 0x4168 (the same variable
the `09`/`0A`/`0C`/`0D` choices set to 2 or 3); `b` = initial cursor item, RAM 0x416A (kept
from the previous menu when RAM 0x416D bit 7 is set); `c` = RAM 0x416C, meaning unknown (the
built-in choice codes set it to 1). The `0B` after them is skipped. In each item, `y` is the
text row (0-2) and `x` the column offset; the 4 movement bytes are skipped by the renderer.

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
| 0x20 | u8 | rarity 0-4 (counts 143/130/88/47/16): 0 = D, 1 = C (confirmed on the card data screen); 2 = B, 3 = A, 4 = S (likely) | see notes-data.md |
| 0x21 | u8 | always 0 | confirmed |
| 0x22 | u8 | ability effect number | likely |
| 0x23 | u8 | ability kind: 1 = ■ activated (the user freezes), 2 = ● passive, 3 = ▲ on entering play, 0 = none | likely |
| 0x24 | u16 | ability text id (2000 + n), 0 if none | confirmed |
| 0x26 | u16 | profile text id (2500 + n) | confirmed |
| 0x28 | u8 | BP / 100 (characters; 0 for action cards) | likely |
| 0x29 | u8 | SP: SP value for characters, SP cost for action cards | likely |
| 0x2A | 3 x u16 | support partners: card numbers 1-320, 0 = none | likely |
| 0x30 | u16 | always 0 | confirmed |
| 0x32 | u8 | character-card group, 0 for 225 cards; values follow the character's element or theme (6 = ice: リムルル, クーラ, レイン, サスカッチ; 7 = water: そうげつ, オルバス, ルビィ; 110 = いおり, ぼうそうイオリ, カイン). Probably selects an attack effect | guess |
| 0x33-0x3F | | always 0 | confirmed |

Every card that shares an (effect, kind) pair also has identical ability text, so the pair
is the ability's identity.

Card number ranges (confirmed): 1-160 SNK characters (shown as No.S001-S160), 161-320 Capcom
characters, 321-384 action cards (AC, No.A001-A064), 385-424 reaction cards (RE,
No.R001-R040). No record field separates AC from RE: the code compares the card number
against 0x180/0x181 (for example 0x2048B5 picks the card frame palette, 0x20A57C keeps
separate AC and RE counters). Runtime: card 350 shows "No.A030" and an ACTION banner, card 399
"No.R015" and a REACTION banner.

## Card pictures

- Directory 0x114000: 425 u32 CPU pointers (card 0-424) to 4-byte entries {u16 length = 8,
  u16 offset}. 0x110000 + offset is an 8-byte record {u16 0x0400, 24-bit CPU pointer to the
  tilemap, u8 1, u16 1 (5 for one card)}.
- Tilemap, 298 bytes: header {u8 0xDC, u8 0xC0, u8 width 9, u8 height 8}, then 8 rows x 18
  u16 entries, then a trailer {u16 tile data size in 16-bit words, 24-bit CPU pointer to tile
  data, u8 0}. Size / 8 = tile count. This is the general two-layer picture format (below).
- Tile number t (1-based) is the 16-byte tile at data + 16 * (t − 1). t = 0 is empty.
- **There is one picture per card: 72 x 64 px (9 x 8 tiles), drawn as two overlaid layers**
  on scroll plane 1 (front) and scroll plane 2 (back). Each row of 18 entries holds both
  layers: (front c, front c+1, back c, back c+1) for c = 0, 2, 4, 6, then (front 8, back 8).
  So the front layer is entries 0,1,4,5,8,9,12,13,16 and the back layer 2,3,6,7,10,11,14,15,17.
  What earlier notes called "picture A" is the front layer and "picture B" the back layer.
  Both use palette bits 0-5. Where neither layer draws (colour 0 on both), the K2GE
  background colour shows; in the duel and hand screens that is black (0x83E0 = 0x0000),
  which gives the pictures their black outlines.
- Palettes: u16 table at 0x07F02C (index = card number) gives the card's first palette
  number p; it is 0x640 + 12 * card for all 425 entries. Front-layer palette bits k use
  palette p + k, back-layer bits k use p + 6 + k. So card n's 12 palettes are the 96 bytes at
  0x073200 + 0x60 * n (front 48 bytes, then back 48 bytes).
- The same picture is shown on the field (duel), in the hand list and on the card data
  screen. Evidence: `ngpc-run` RAM dumps at frames 4000 (card 16 in the hand) and 4200 (card 4
  on the field) of `work/input-data/skip.txt`; all 144 map entries, the VRAM tiles and the 12
  palettes match this layout, and `tiles.py --card` output equals the emulator frame pixel for
  pixel (4,608 of 4,608 pixels) for both cards.

## Palettes

- Palette number p (u16) = 4 colours at ROM 0x070000 + 8p (CPU 0x270000 + 8p). The game
  keeps one palette number per hardware palette in RAM: 0x6452 (16 sprite palettes), 0x6472
  (16 plane 1), 0x6492 (16 plane 2). The routine at 0x203464 copies colours 1-3 of each into
  a shadow at 0x62CE (computing the address at 0x2034AE: 0x270000 + 8p); colour 0 is never
  copied. Confirmed (trace of frame 3922).
- Index tables, pointed to by the 7 pointers at 0x07F000:

| Ptr | Table | Entries | Use | Confidence |
|---|---|---|---|---|
| 0 | 0x07F01C | 8 u16 (0, 4, 8, 0x10, 0x15, 0x16, 0x22, 0x23) | unknown | — |
| 1 | 0x07F02C | 425 u16 | first palette per card (read by 0x2046BA) | confirmed |
| 2 | 0x07F37E | 93 u16 | first palette per 0x090000 graphics object (also read by 0x2048F8 for UI frames) | confirmed for objects 30, 48-92 |
| 3 | 0x07F438 | 17 u16 | first palette per story background (0x104000) | confirmed |
| 4 | 0x07F45A | 1 u16 (0x40) | unknown | — |
| 5 | 0x07F45C | 46 u16 | unknown (not palette numbers) | — |
| 6 | 0x07F4B9 | 0xFF bytes | end | — |

- The card frame palette (plane 2 slot 2 in the duel) is object 8's first palette (0xD9, via
  0x2048F8) plus 2 for
  SNK cards (1-160), 3 for Capcom cards (161-320), 4 for AC (321-384) and 6 for RE (385+).
  Method: 0x20489B. Confidence: confirmed (code), the frame colours were seen on screen.

## Graphics directories

### Two-layer pictures

Header {u8, u8, width w, height h}, then h rows of 2w u16 entries in the front/back order
given under Card pictures (pairs of columns; an odd last column gives one front then one back
entry), then the trailer {u16 words, ptr24 tile data, u8 0}. Tile number t is 1-based into
the tile data. Routine 0x2021B9 draws it: front entries to plane 1 at the map address, back
entries to plane 1 + 0x800 (plane 2), adding a tile/palette base to every entry. It reads the
first two header bytes and overwrites them without use (DC C0 for cards, E0 80 portraits,
E8 D0 faces, DC A0 card back); their meaning is unknown. The front layer uses the first N
palettes and the back layer the next N, N = palettes per layer (6 for cards and faces, 8 for
portraits). Portraits are drawn with sprites as the front layer and plane 1 as the back.

### 0x090000: graphics objects (93 entries)

u32 pointers to entries that start with a u16 kind. The kind table at 0x202B94 gives where an
entry's list of 16-bit record offsets starts (+2 for kinds 1, 2, 8, 16, 17, 18, 20, 22; +4 for
kinds 5 and 7, which hold a count at +2; +8 for kinds 4 and 6). Offsets are relative to
0x090000. A record is 8 bytes {u16 0x0400, ptr24 map, u8 1, u16 1}, as in the card directory.
First palette per entry: table 0x07F37E.

| Entries | Kind | What | Size | Confidence |
|---|---|---|---|---|
| 0-29, 31-47 | 2, 5, 6, 7, 16, 18, 22 | multi-frame objects whose records have other shapes (palettes of 27/28 are on the title screen, of 12/13 on every text box) | — | likely; not decoded |
| 30 | 8 | card back ("SNK vs. CAPCOM") | 9 x 12 tiles | confirmed (viewed; seen as the deck in the duel) |
| 48-70 | 8 | standing story portraits | 8 x 16 tiles (64 x 128 px), 8 + 8 palettes | confirmed (frame 600 portrait equals the export, 1,879 of 1,879 pixels) |
| 71-92 | 8 | small faces (duel "NEXT" screen and similar) | 6 x 6 tiles, 6 + 6 palettes | confirmed (frame 3900, 1,557 of 1,557 pixels) |

Entry 87 reuses entry 85's map and tiles with its own palettes (a recolour). The display
command interpreter (opcode table 0x200F5E, opcode 9 = 0x201322 draws a map) picks the
source by a type in its flags: type 0 = card picture (0x114000 directory), type 1 = object
index + 0x47 (faces), type 2 = object index + 0x30 (portraits), type 3 = object entry with a
frame number (0x202B71).

### 0x104000: story backgrounds (17 entries)

u32 pointers to 16-byte records {u32 map, u32 tile data, u16 width, u16 height, u16 tile
count, u16 colour}. Entries 0 and 4 share a record. Map entry e: tile e & 0x1FF (0-based),
palette bits 9-12 added to the background's first palette (table 0x07F438), bit 14 V flip,
bit 15 H flip; drawn on plane 2 with VRAM tile base 0x118. Bits 0-11 of the colour word are
the K2GE background colour (0x83E0) shown through colour 0; bits 12-15 (3 or 4) unknown.
Backgrounds 0-15 are 20 x 13 tiles (160 x 104 px, the area above the text box). Background 16
is a 40 x 32 tile map (the world map), stored as two 20-column strips one after another; 146
of its entries use tile numbers past its own 281 tiles, which must come from another set
(not found). Confidence: confirmed for 0-15 (frame 1000 equals the export pixel for pixel in
the area no portrait covers), likely for 16.

## Screens

Where each screen reached so far takes its graphics from. Frames are `ngpc-run` frame numbers
with `work/input-data/skip.txt` (NEW GAME, story intro, leave the tutorial with B, first duel)
or `data_view*.txt` (card data screen); "obj N" is 0x090000 entry N, "bg N" a 0x104000
background. Tile sources were found by `screens.py --provenance` (VRAM tiles matched against
the ROM as runs of consecutive tiles); runs of one tile are left out because they can match
by chance.

| Screen | Frame | Palettes (RAM 0x6452 lists) | Tiles from ROM | Exported by |
|---|---|---|---|---|
| Title | 100 | plane 2 obj 27 (0x1C6-0x1D5), plane 1 0x1D6-0x1E5, sprites obj 28 (0x1E6-0x1ED) | 0x0A60C3-0x0A7032 (logo, 247 tiles), 0x0C31CB-, 0x0D663F-, 0x0D7A9E-, 0x0D8D05- | not yet (obj 27/28 kinds not decoded) |
| Name entry | 400 | text box obj 12 / obj 13, bg 1 palettes | font glyphs copied from 0x08D00C+, window tiles 0x10A32D-0x10B15C | font: `font.py` |
| Story scene | 600-2400 | plane 2 bg N, sprites + plane 1 portrait (obj 48-70), text box obj 12/13 | bg tiles (0x107624-0x113FFF), portrait tiles (0x0A0000-0x0DFFFF), window tiles 0x10A32D- | `screens.py --backgrounds`, `--pictures` |
| Tutorial pages | 2500 | obj 47, obj 12/13 | 0x0D2AD9-0x0DA452 (several blobs), window tiles | not yet |
| Duel intro (VS) | 2900 | planes 1/2: two portraits obj 48/49 as plane layers; sprites obj 17 | 0x0C0E38- (obj 48), 0x0AA0C1- (obj 49), 0x0B2EE0-, 0x0C271E-, 0x0D576E- | portraits: `--pictures` |
| Duel board, deck | 3700 | card back obj 30 (planes 1/2 slots 4-9), obj 3 sprites, obj 24, obj 31 | 0x0D9BA3-0x0DA2F2 (card back), 0x0A4D36-, 0x0BBB59-, 0x0D2EE8- | card back: `--pictures` (obj_30) |
| Duel "NEXT" | 3900 | face obj 71 (planes 1/2 slots 4-9) | face tiles 0x0A79A6- | `--pictures` (obj_71-92) |
| Hand list, field, card data | 4000-4700 | card palettes (planes 1/2 slots 4-9), frame palette 0xD9 + type, obj 3, obj 9, obj 24, obj 31 | card tiles (0x13494A-0x1F4E20), UI 0x0A4477-, 0x0A2D28-, 0x0D5F00- | `tiles.py --cards` |

Not reached yet: the main menu with a save present, deck edit, card list / collection, shop,
trade machine, world map (bg 16), endings. The window and text-box tiles 0x10A32D-0x10B15C
are loaded on every screen with text.

## Duel state (RAM)

Work RAM the game keeps during a card battle and around it, as read by the duel bot
(`src/bot/game_view.*`, `src/bot/town.*`). Evidence and method per field:
`docs/notes-duel.md`. CPU addresses; words are little-endian.

### Player records

Two records of 0x1A0 bytes: the player at 0x4C40, the opponent at 0x4DE0.

| Offset | Size | Field | Confidence |
|---|---|---|---|
| +0x00 | u16 | side / character id written at set-up (player: 0x42C7 + 0x5AF0, opponent: 0x42CF) | likely |
| +0x02 | u16 | HP / 100 | confirmed |
| +0x04 | u16 | SP | confirmed |
| +0x06 | u8 | flags (bits 0-2, 4 tested by the battle commands) | guess |
| +0x18 | 3 x 0x18 | field slots 0-2 (below) | confirmed |
| +0x60 | u16 + u16[] | hand: count, then card numbers | confirmed |
| +0xC8 | u16 + u16[50] | deck: count, then card numbers (next draw first, likely) | confirmed for the count |
| +0x130 | u16 + u16[] | discard pile: count, then card numbers | confirmed |

Entries past a pile's count are stale.

### Field slot (0x18 bytes)

| Offset | Size | Field | Confidence |
|---|---|---|---|
| +0x00 | u16 | card number, 0xFFFF = empty | confirmed |
| +0x02 | u16 | current BP / 100 (printed BP, minus damage taken, plus supports and boosts) | confirmed |
| +0x04 | 3 x u16 | support cards attached | likely |
| +0x0A | u8 | flags: 0x08 just played, 0x10 in battle, 0x40/0x80 united attack | likely |
| +0x0B | u8 | flags | guess |
| +0x0C | u8 | state: 1 ready, 2 frozen, 3 just played, 4 solo attacker, 5/6/7 united attack members (5 = leader, "一番手"), 8 countering | confirmed |
| +0x0D | u8 | slot it counters, 0xFF none | confirmed |
| +0x10 | 4 x u16 | picture state | guess |

### Duel globals

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x4B80 | u8 | side whose turn it is: 0 player, 1 opponent (also 0 while the player plays a reaction card) | confirmed |
| 0x4B81 | u8 | turn number | confirmed |
| 0x4B94 | 6 | card list cursor: +0 index, +1 count, +2 row in the 5-row window, +4 u16 list pointer (0x4CA2 = player's hand) | confirmed |
| 0x4B9A | 2 | field cursor {index, valid mask}: placing, choosing attackers, choosing a counter; 0-2 the deciding side's slots, 3-5 the other side's | confirmed |
| 0x4B9C | 2 | second field cursor: the attacker to counter (3-5), the second member of a united attack (0-2) | confirmed |
| 0x4C30 | u16 | pointer to the cursor record an action/reaction card's target choice uses | confirmed |

On the opponent's row (3-5) RIGHT lowers the index (3 -> 5 -> 4 -> 3): the row is drawn
mirrored.

### Screen identity

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x4110 | u32 | text renderer's string pointer, left just past the last byte drawn; the main-table string containing it names the message or prompt on screen | confirmed |
| 0x4168 | u8 | menu record item-count byte | confirmed |
| 0x416A | u8 | menu cursor item | confirmed |
| 0x416D | u8 | bit 0: a menu record is up (stays set through the animation a yes/no starts) | confirmed |
| 0x4174 | u32 | first item of the current menu record (its text id names the menu) | confirmed |
| 0x4000 | task | first task record; +0 continuation, +6 next task, +8 = 0xFF ends the chain. The second task is the scene task (0x4380 in a duel, 0x4200 the story interpreter) | confirmed |
| 0x4FDA / 0x4FDB / 0x4FDD | u8 | joypad held / newly pressed / auto-repeat, as the game reads them | confirmed |

### Town map and story flags

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x4220 | u8 | map number (0x10 = the town) | confirmed |
| 0x40C2, 0x40C6 | u16 | player x, y on the map (nodes 8 pixels apart) | confirmed |
| 0x4287 | u8 | place the player stands on, 0xFF none | confirmed |
| 0x5A64 | bits | story flags: flag n = byte n >> 3, bit n & 7 (0x209727); place p is open while flag 0xC8 + p is set | confirmed |

Place rectangles are in ROM: (0x287104) points at a table indexed by map number - 0x10
of pointers to entries {u16 x, u16 y, u8 width, u8 height, u8 place, u8 pad}, ended by
0xFFFF (0x20BD73; bounds inclusive). Confidence: confirmed.

### Menus outside the story, card lists (wave 5)

Screens outside the story and the duel are tasks in the chain; the task's continuation
names the screen and its record +0x38 holds the cursor. Evidence: `docs/notes-duel.md`
(2026-11-22, wave 5).

| Continuation | Screen | Record fields | Confidence |
|---|---|---|---|
| 0x246AA7 | main menu (scene task 0x4400) | +0x38 cursor: 0 STORY, 1 BATTLE, 2 DECK WORK, 3 SAVE | confirmed |
| 0x246D02 | BATTLE menu | +0x38 cursor, 0 = FREE BATTLE | confirmed |
| 0x2480B7 | free battle opponent choice (child task) | A starts the duel | confirmed |
| 0x247023 | DECK WORK | +0x38 cursor, 0 = CARD MENU | confirmed |
| 0x248BC0 | CARD MENU | +0x38: 0 デッキを組む, 1 使用デッキ, 2 カードアルバム, 3 デッキの名前 | confirmed |
| 0x248BFF | deck choice 1-4 | +0x38 deck | likely |
| 0x24918C / 0x2491AD / 0x24910A | deck make: list / one card's count (LEFT/RIGHT) / tab row | +0x38 row (tab in the tab row), +0x42 u16 card under the cursor, +0x47 page, +0x4F row kept in the tab row, +0x52 deck total | confirmed |
| 0x249394, 0x24945F | deck make: けってい / やめる / くずす | cursor starts on けってい | confirmed |
| 0x24A6EC / 0x24A669 | card album: list / tab row | as deck make; the list holds every card number in order, 8 per page | confirmed |
| 0x24DB43 / 0x24DB88 | card viewer page 1 (ability text) / page 2; A turns the page, then closes | | confirmed |
| 0x24E886 | CARD GET viewer (after a won free battle); B ends it | | confirmed |
| 0x24BF53 / 0x24BF74 | card shop give list / one card's count | +0x40 mode (1 list, 2 count), +0x42 card, +0x4F row, +0x52 cards chosen | confirmed |
| 0x24BAD8 / 0x24BAF9 | trade machine CHANGER list / one card's count | same record as the shop list | confirmed for +0x40/+0x42 |

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x510E + card | u8 | copies in the deck being edited (deck make), or chosen to give (shop) | confirmed |
| 0x64F6 + card | u8 | copies owned, bit 7 set, while a card list is up | confirmed |
| 0x4DE0 | u16 | opponent record +0x00 (written by the duel set-up from 0x42C7): seen 4 on the rooftop, 10 against シン at CLUB VANGUARD, 9 at the place opened after; an opponent number | likely |

### Collection, card pools, shop stock, trade machine (wave 7)

Evidence and method: `docs/notes-duel.md` (2026-11-23). Code addresses are CPU addresses;
"flag n" is bit n & 7 of byte 0x5A64 + n / 8 (test 0x209727 returns carry = flag, set
0x209741, clear 0x20975C).

| Address | Size | Field | Confidence |
|---|---|---|---|
| 0x550E + card | u8 | copies owned (bits 0-6, at most 99; 0x209777 adds C copies) | confirmed by code |
| 0x5ABC + 8 x page | 4 x u16 | Kido's stock, page 0 D, 1 C, 2 B, 3 A cards (sorted, 0 = none); the want list shows rows 0..(task +0x34) of pages 0..(task +0x35) (both are the last index, 0x20C1DF wraps past them; set at 0x20F1CF: +0x34 = 2, +0x35 = 1, 2 from 30% album, 3 from 70%, see below). Correction (wave 10): the wave 7 reading "2 x 2 at zett1.sav" took these as counts; the list there has 3 rows of 3 pages | confirmed |
| 0x5ADC | 4 x u16 | bargain-day stock (shown instead while flag 165 is set) | confirmed |
| 0x5AE4-0x5AE7 | 4 x u8 | per-page counters; at 5 the page is drawn again (0x209B27) | likely |
| 0x42F0 + n | u8 | wins against free-battle opponent n (0x208C84) | likely |
| 0x64D6 | 64 x u16 | card pool D: 16 groups of 4 (filled by 0x211E52 / 0x211EC3) | likely |
| 0x6556 | 64 x u16 | card pool C: 16 groups of 4 | likely |
| 0x65D6 | 32 x u16 | card pool B: 8 groups of 4 | likely |
| 0x6616 | 16 x u16 | card pool A: 4 groups of 4 (then S at 0x6636) | likely |

Random cards (shop pages, CARD GET, trade machine output) are drawn in two steps: a
rarity bucket by u16 weights against a 16-bit random number (0x211D9A / 0x211DBB),
then a group of 4 in that bucket's pool (mask 0x0F/0x0F/0x07/0x03, table 0x211E0D) and
one card of the group (0x211E12). The pools are filled from the ROM's master lists per
category (SNK characters 0x212590..., Capcom characters 0x212704..., AC 0x21281E...,
RE 0x2128C4...; counts per rarity at 0x212688, 0x2127FC, 0x2128A8, 0x212916); the A
lists have a longer second half used later in the story.

| Weights (of 65,536) | D | C | B | A | S | Used by |
|---|---|---|---|---|---|---|
| 0x211919 | 35,389 | 21,626 | 5,242 | 3,279 | - | trade machine output, (0x424A) & 1 = 0 |
| 0x211923 | 60,293 | 0 | 2,621 | 2,622 | - | trade machine output, (0x424A) & 1 = 1 |
| 0x211937 | 35,389 | 21,626 | 5,242 | 1,966 | 1,313 | 0x2114D0 (one card; called by 0x23EA1F) |

Trade machine recipes (0x210684, checked before the random output; each works once,
then its flag stays set; inputs are the 4 or 8 cards put in, 0x210630 lists them at task
+0x46):

| Inputs (4 or 8 cards) | Output | Flag | Hint text 5094 calls it | Confidence |
|---|---|---|---|---|
| さくら (188) x2 + かりん (191) x2, rarity C (4 cards) | リセットボタン (379, AC, A) | 168 | 「つくし」 | confirmed by code |
| M.ビッグ (28) + クリザリッド (149) + バイソン (169) + バルログ (170), rarity C | せかいせいふく (384, AC, A) | 170 | 「ギース&ベガ」 | confirmed by code |
| オプション (255) x8, rarity D (8 cards) | てんちそうぞう (424, RE, A) | 171 | 「グランドマスター」 | confirmed by code |

The names in text 5094 are the output cards' profile tags (texts 2879, 2884, 2924). All
three outputs are 10-SP novelty action/reaction cards, not strong characters.

Kido's want list pages (wave 10; code 0x20F1C4-0x20F1FF, 0x2124ED): the shop task sets
+0x34 = 2 (rows 0-2) and +0x35 = 0; with flag 165 (bargain day) that one page is the
bargain stock 0x5ADC. Otherwise +0x35 = 1 (pages D and C), 2 when the album share is at
least 30 (page B), 3 when it is at least 70 (page A). The share (0x2124ED) is 100 x the
number of cards n = 1-424 whose byte 0x550E + n has bit 7 set (a card ever owned; 149 of
424 = 35 at zett1.sav, counted in a RAM dump), divided by 424. Confidence: confirmed by
code; the B page seen in a run (`work/bot10/w/wl1.log`: "3 pages of 3" from opp12_1.sav).
