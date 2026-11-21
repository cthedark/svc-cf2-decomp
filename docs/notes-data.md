# Data survey notes

Dated evidence log for the static data survey. Each entry names the method (tool, offset)
and a confidence level: confirmed / likely / guess. Corrections go below the original entry.
The clean reference is `docs/formats.md`. Scratch scripts used for exploration live in
`work/scratch/` (git-ignored); the tools named here are in `tools/extract/`.

## 2026-11-21

### Region map

- Entropy and byte-mix map at 0x1000 / 0x8000 granularity (`work/scratch/blockmap.py`):
  code-like data 0x000000-0x056FFF (entropy 6.5-7.1), 0xFF padding 0x057000-0x061FFF and
  0x1F5000-0x1FFFFF, 2bpp-like data (00/55/AA/FF heavy) 0x0A0000-0x0DFFFF and 0x108000-0x1F4FFF,
  text-like data 0x0E0000-0x0FE248. Confidence: likely (statistics only).
- No compressed graphics found. Every graphics region decoded (font, UI sheets 0x0A0000-0x0DFFFF,
  card pictures) is raw 2bpp. The card picture tile region looked like noise only because its
  blobs start at odd addresses (see Card pictures). Method: rendering with
  `tools/extract/tiles.py` and viewing the PNGs. Confidence: likely for the regions viewed; regions
  not decoded (0x062000, 0x066000-0x06AFFF, 0x090000-0x09FFFF) are not ruled out.

### Font

- Found the text font by searching for 2bpp tiles that use exactly two colours with a blank
  edge row/column (`work/scratch/fontscan3.py`): a 212-tile run at 0x08D220 with background
  colour 1 and ink colour 3. Rendering 0x08C000-0x08FFFF showed kana, kanji and Latin letters.
  Confidence: confirmed (viewed).
- Glyph base is 0x08D00C, not 16-byte aligned: with base 0x08D00E or 0x08D010, '「' (0x22) and
  '(' (0x28) are split across two tiles; with 0x08D00C every glyph is whole (row dumps by
  `work/scratch/ascii.py` around 0x08D200-0x08D29F). Confidence: confirmed.
- Descriptor at 0x08D000: `04 D0 28 00 | 00 00 | 0C D0 28 00 | F0 02` = pointer to 0x28D004,
  u16 0, pointer 0x28D00C, count 0x2F0. This is the only such self-pointing descriptor in the
  ROM (`work/scratch/descscan.py`, `hdrscan.py`). Confidence: confirmed for the font; other
  graphics are referenced some other way.
- Code N draws glyph N: 'A' is glyph 0x41 and the ASCII digits/capitals in the Japanese text
  (`BP`, `300`, `KO` at 0x0EA06A-0x0EA0B3) land on the matching glyphs. Confidence: confirmed.
- `01 xx` draws glyph 0x100+xx: `01 13 5C 0B カード を 3 01 0C 01 15 く 。` (0x0EA044) reads
  後、カードを3枚引く。 Confidence: confirmed.
- `02 xx` draws glyph 0x200+xx: `02 57 02 49 02 4E` (0x0F0CFC) is bold "WIN"; `トレードを中 02 7D
  します` reads 中止します. Confidence: confirmed.
- The font has no lowercase Latin letters. Codes 0x61-0x7A are hiragana. The English IPS writes
  lowercase ASCII but changes no byte inside 0x08D000-0x08FF0B (no IPS record there,
  `tools/rominfo.py`). So this IPS alone would show English lowercase as hiragana. It probably
  expects a ROM that already carries the main English patch's font, or the English build draws text
  elsewhere. Evidence: the patch writes `D7 D0 D8 6F 72 75 72 75` (リムル + "oruru") at 0x081024,
  keeping 3 Japanese bytes. Confidence: guess. Not needed for the port.

### Character table (config/charmap.tbl)

- Kana: hiragana 0x60-0xAF and katakana 0xB0-0xFF follow the standard order (46 base kana
  incl. を/ヲ and ん/ン, 9 small kana, 25 voiced/semi-voiced). Checked against glyph dumps
  (`work/scratch/glyphtext.py`) and card names: `42 2E C9 D3 C3` = B.ハヤト (0x084024),
  `BB DD EB B2 B6` = シンゴウキ, `B5 2D F5` = カード. Confidence: confirmed.
- Kanji: 311 kanji transcribed by reading the 8x8 glyphs (`work/font/z_*.png`) and checking each
  against decoded sentences (`work/scratch/ctx.py` shows contexts). Examples: 硬直解除 (107 108
  119 11A), 自分の捨て札 (12A 11F … 10E 10B), 理事長室 (14F 15A 1D3 15D), 中止 (118 27D). Card names
  confirm 修 (100) and 羅 (101): ナコルル/修, ナコルル/羅. Confidence: confirmed for 299 kanji.
- Read from the glyph only (glyph unused in any decoded text), marked `# unsure` in the table:
  0x181 接, 0x1BC 検, 0x1BD 索, 0x1D4 作, 0x1D7 急, 0x276 劇, 0x27E 率, 0x293 再, 0x29E 画,
  0x2AB 準, 0x2AC 備, and 0x2A3 棒 (used once, in a hint where it fits). Confidence: likely,
  except 0x1D7 (guess; could be 怒 or 忽).
- Symbols: 149 ～, 158/159 〈 〉 (around series names in card profiles), 15C …, 14E full block,
  1E6 long dash (used as ー in オーラスパーク), 1EC/1ED/1EE ■ ● ▲ (the ability-type marks in rules
  text), 1E7 small black square. 1B6/1B7 draw "([" and "])"; they follow some card names
  (キャミィ, チュンリー, モリガン, コーディー) and are kept as tags `<([>` `<])>`. Confidence: likely.
- Coverage: every non-blank glyph from 0x20 to 0x2EF is mapped: 595 glyphs, of which 22 are
  tags for pictures or composite glyphs (e.g. `<vs>`, `<HP>`, `r.` and `o.`), 12 are marked
  unsure. Control codes 0x00-0x1F are listed with their known meaning. The decoder reports 0
  unknown codes across all 3,655 referenced strings (`tools/extract/text.py`). Confidence: confirmed.
- Control codes, from contexts in the decoded text:
  - `08 xx` takes one parameter byte. Every story line starts with it, and xx varies with the
    speaker (02 = ハルナ lines, 00 = the player's lines). Likely.
  - `0E xx` takes one parameter byte and starts a menu record. Likely.
  - `10`/`11` = player/opponent name (「<10>さんのしょうりです」). Likely.
  - `12`/`13` = inserted names (「<12>」を使います). Likely.
  - `18` = number (HPを<18>得た). Likely.
  - `09`, `0A`, `0C`, `0D`, `14`, `15`, `19`: guess (see charmap comments).

### Text pointer tables

- `tools/extract/text.py` scans every 4-aligned run of u32 values that are ROM CPU addresses
  (0xFFFFFFFF allowed as holes). It keeps a run when ≥90% of the targets decode cleanly as
  strings that start right after a 0x00 and the run has ≥4 distinct targets. Three tables pass:
  0x0E0000 (6,250 slots, 3,206 strings), 0x080000 (card records, 425) and 0x042EF8 (24 ASCII
  debug-menu labels). Two all-same-target runs (0x002E64, 0x1B9D48) were false positives and
  are now rejected. Confidence: confirmed.
- The main table is indexed by text id: a card record's ability text id 2000+n and profile id
  2500+n point at slots (0x0E1F40 + 4n) and (0x0E2710 + 4n). Checked for all 424 cards by
  `tools/extract/cards.py` ("text ids follow 2000+n / 2500+n: True"). Confidence: confirmed.
- Section boundaries (0x0E1F40, 0x0E2710, 0x0E2EE0, 0x0E3070, 0x0E3200, 0x0E3784) come from
  the 0xFFFFFFFF hole runs and from reading the strings in each group
  (`work/scratch/groups.py`). Confidence: confirmed for the card sections, likely for the labels.
- 0x0E3200 + 4n is a hint per character card n = 0-320 (「援護の「?」は…つながりだな」). Likely.
- Menu records: the entry at 0x0E0DFC points to 0x0E8994 = `0E 06 00 02 0B`, then 6 items
  `01 00 03 03 02 01 てふだ 0B`, `07 00 04 04 00 02 しらべる 0B`, … `0E 01 02 02 04 03 おわる 0B`,
  `00`. Item x/y values form a 3x2 grid, and the next 4 bytes are consistent with up/down/left/right
  item indices. 70 such records parse. The header's 3 bytes are not understood: 0x0FB2C4 has
  `0E 03 01 11 0B` but only 2 items. Confidence: likely.
- `work/text/unreferenced.txt` lists 0x00-terminated runs inside the text spans that no
  pointer reaches. In the main bank (73) they are prompts stored right after menu records
  (e.g. 0x0E7220 応戦を実行しますか?). In the card table they are the ability-name fields. The rest
  are byte runs that happen to decode. Confidence: likely.
- Text size: 3,655 strings, 99,632 bytes, about 79,000 visible characters
  (`work/text/summary.txt`). Confidence: confirmed (count method: tags count 0, line breaks 0).

### Cards

- Record pointers at 0x080000 (425 u32 → 0x0806A4 + 0x40·n). Found by the pointer scan
  (`work/scratch/ptrscan.py`). The 0x40-byte records noted in findings.md at 0x081020/0x081060
  are cards 38 and 39 (リムルル/修 and リムルル/羅). Records start at 0x0806A4 + 0x40·n, so
  card 38 starts at 0x081024 with its name at +0x00. The "0x081020" in findings.md is 4 bytes
  before the record start. Confidence: confirmed.
- Field meanings (`tools/extract/cards.py`, `work/scratch/cards2.py`, `cards3.py`):
  - +0x00 name: card names decode as known characters in series order (1 テリー, 2 アンディ,
    3 ジョー … 160 GODルガール, 161 リュウ … 320 シンゴウキ, 321 ファイト! …). Confirmed.
  - +0x10 ability name: Andy ざんえいけん, Joe Sアッパー (Screw Upper), Billy すずめおとし. Likely.
  - +0x23 ability kind: Terry 2 = "このキャラは攻撃しても硬直しない" (passive, ●), Andy 3 =
    "相手は手札からランダムにカードを1枚捨てる" (on entering, ▲), Mai 1 = discard-and-draw
    (activated, ■). The rules text at text ids 3122, 3124 and 3126 (pointers at 0x0E30C8, 0x0E30D0,
    0x0E30D8) defines ▲ ■ ● this way. Likely.
  - (+0x23, +0x22) identifies the ability: 209 distinct pairs among 220 cards with abilities,
    and cards sharing a pair always have identical ability text. Likely.
  - +0x28 BP/100: characters 1-15 (BP 100-1500), action cards 0. Distribution peaks at 400-500.
    Geese and Krauser (rarity 3) have 15 and 12. Likely.
  - +0x29: characters 0-6; action cards 0-15, matching "ACカードを使用するさいや…SP" in the rules. Likely.
  - +0x20 rarity 0-4 with counts 143/130/88/47/16. The story text names grades D, C and S
    (レアリティD / C以上 / S), so 0 = D … 4 = S is a guess.
  - +0x2A/+0x2C/+0x2E support partners: Terry → Andy (2), Ryu (161); Mary → Terry (1). All
    values lie in 1-320. Likely.
  - +0x32: unknown (values 0-18, 109, 110).
- AC vs RE: no record field separates them. By effect wording, reaction effects ("攻撃中の
  キャラ…") cluster in 385-411, but that is a guess. The disassembly should find the split.

### Card pictures

- 0x114000 holds 425 u32 pointers (pointer scan) to 4-byte entries `08 00 xx xx` = {u16 8,
  u16 offset}. 0x110000 + offset lands exactly on an 8-byte record list at 0x114D48
  (`00 04 90 5A 31 01 01 00` = u16 0x400, 24-bit pointer 0x315A90, …). Confidence: confirmed (all 425 resolve).
- Each record points at a 298-byte tilemap (0x115A90 + 298n, all 425 contiguous). Each starts
  `DC C0 09 08`. Its 6-byte trailer is {u16 words, 24-bit pointer}. For every card, words =
  8 × (highest tile number), and the blobs are packed back to back (gaps 0 or −1…−3 bytes) from
  0x13494A to 0x1F4E21. Confidence: confirmed.
- Layout: a neighbour-matching test (`work/scratch/artnb.py`, 13 cards) found that the tile
  below entry k is always k+18, and the tile to the right is k+1 for even k and k+3 for odd k.
  So each 18-entry row holds two pictures interleaved in 2-tile strips. Rendering
  (`tools/extract/tiles.py --cards`, `work/gfx/cards_a.png`, `cards_b.png`) shows clean pictures
  for all 424 cards. B is the framed card picture (SNK logo frames on SNK cards, grey frames
  from card 161 on). A is a second picture. Confidence: confirmed for the layout, guess for the
  role of A.
- Tile numbers in the maps are 1-based into the blob (tile 0 = empty). Palettes 0-5 are used
  per picture. The palette source per card was not found. No fixed-stride block of 6 or 12
  palettes per card exists in 0x070000-0x07FFFF. Open.

### Palettes and other graphics

- Valid 4-colour palettes (first colour 0, all ≤ 0x0FFF) fill 0x070A00-0x07D150
  (`work/scratch/palscan.py`). The swatch sheet `work/gfx/palettes_070A00.png` shows skin tones and
  other plausible colour sets. Confidence: likely.
- Tilemap-like u16 data at 0x118000-0x12FFFF (low tile numbers with palette bits 0x02xx/0x08xx)
  is inside the card tilemap range; that is what it is. Confidence: confirmed.
- UI graphics: `work/gfx/gfx_a_*.png` (0x0A0000-0x0DFFFF) show title logos, "ALL-CAPCOM",
  "NEW GAME", "BATTLE", menu frames and icons as raw tiles. How they are mapped to screens is
  not known yet. Confidence: likely.
- 0x0DA875-0x0DA904 is the only graphics data the English IPS changes (two small title/label
  tiles). Confidence: confirmed (`tools/ips_peek.py 0x0DA870 0xA0` shows 2bpp-style bytes).

### Sound

- 0x064000 starts `F3 31 C0 00 C3 53 02 00 C3 66 03` (Z80: DI; LD SP,0x00C0; JP 0x0253;
  JP 0x0366), followed by Z80-looking code (`ED B0` LDIR, `C9` RET). This is the Z80 sound
  driver image that the main CPU copies to 0x7000. The copy routine was not located by a byte
  search for 0x264000; the disassembly will show it. Confidence: likely.
- 0x06B000-0x06EFFF: bytes cluster around 0x80 (top values 80 7F 81 82): 8-bit unsigned PCM
  for the DACs. Confidence: likely.
- 0x066000-0x06AFFF (entropy 7.4-7.6) and 0x062000-0x062FFF: unknown sound data (samples or
  sequences). Confidence: guess.

### Open questions

- Where card pictures get their palettes, and what picture A is used for.
- The AC/RE boundary among cards 321-424, and the meaning of record byte +0x32.
- The meaning of control codes 09, 0A, 0C, 0D, 14, 15, 19 and the 3 header bytes of menu records.
- The meaning of the tilemap header `DC C0 09 08` (09 = column pairs, 08 = rows is likely).
- Rarity letter grades.
- What the 0x090000 (93 pointers) and 0x104000 (19 pointers) tables index.
