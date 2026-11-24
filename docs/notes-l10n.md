# Localisation notes (Phase 6 groundwork)

A dated evidence log for `tools/l10n/`, `src/game/l10n*`, `src/game/font*`, `lang/` and
`third_party/cf2mono8/`. Each claim gives the method and a confidence: **confirmed**
(checked by running it), **likely** (follows from reading code or data, not separately
tested), **guess**. Corrections go below the original claim; nothing is deleted. The
translator guide and file formats are in `docs/l10n.md`. Addresses are CPU addresses unless
marked as ROM offsets.

## 2026-11-22

### Where the game draws text (cf2-l10n-probe)

`cf2-l10n-probe` runs a script on the interpreter. At every entry of 0x205FE2
(draw_text), 0x206425 (plain), 0x206589 (name), 0x206651/0x206686 (card name / ability
name) and 0x2067FF (string lookup) it records the source, the area (capacity, row width),
the window variables 0x415C/0x4158 and the caller (the return address on the stack).
`tools/l10n/probe_all.sh` runs it over all nine `tests/inputs` scripts, and
`tools/l10n/probe_summary.py` summarises the output. Confidence: confirmed (runs of
2026-11-22, 731-941 distinct draws per long script).

- Dialogue box: callers 0x20589A, 0x2058D1 and 0x205906 inside 0x205875 draw **one row
  per call** with capacity = row width = 18 (0x415C), layout 2 or 3. String lookups for
  dialogue come from 0x205767 and 0x205816 (cont_20573D). Confirmed (probe).
- On screen the three text rows are at y = 116, 126 and 136, from x = 8. That is 8-px rows
  2 px apart, so the box's line spacing is not one tile row. Method: diff of the Japanese
  and English frame 440. Confirmed.
- Before drawing, the dialogue code reads the string itself: `cp (XDE),0x08` at 0x205767
  and the control-code skipper 0x205FB3. 0x205FB3 reads `08 xx` (speaker -> 0x4132) and
  also skips one parameter byte after a `17`; no string has a leading `17`. So ROM code does
  walk strings byte by byte, and a translation must be in the game's byte encoding. Method:
  disassembly 0x205600-0x205900 (`work/game/dasm.sh`). Confirmed for what is read; the `17`
  case is likely unused.
- Speaker name labels: string lookups by 0x206543 (ids 3000+). Card names: 0x206651 from
  0x21960D (hand list), 0x242628, 0x23B868, 0x23B8EE, 0x24E28A and 0x2522C6, room 7-8 tiles.
  Confirmed (probe).
- The name drawer 0x206589 loops back to its own entry for every character, so its
  "entries" include every position in a name. The exporter keeps only first entries.
  Confirmed (probe counts: 11,899 interior entries from 0x20667D).
- Fixed strings inside the program, drawn through draw_text with capacity 1-2: "/" at
  0x2196B2, "ＳＰ" at 0x219706 (bold glyphs 0x253 0x250), "×" at 0x23B6F9, "?" at
  0x24E6FA. The name entry grid is at 0x247A56 (68 tiles, rows of 17). 0x239E81 is
  frame-piece glyphs 1A 13 10 10 (UI tiles), not text. Code reference to a menu item label:
  0x232E5F loads 0x2E72F2 (the prompt item "よろしいですか?" inside a menu record). Method:
  probe + a scan of the code region for 24-bit immediates that point at string starts.
  Confirmed (probe/scan); 0x232E5F's use is likely.
- Strings built in RAM at 0x64D0 and 0x6510 are drawn by draw_text/draw_plain (counters,
  composed labels). They are not exported. Confirmed (probe); what builds them is not
  examined.

### Menu records: the "prompt" is an item

`docs/formats.md` says prompt strings sometimes follow a menu record without their own
pointer. They are in fact the record's last item: header `0E 03 00 00 0B` = 3 items, and
the third item is `00 00 00 00 00 00` + prompt label + `0B`, then the `00`. The
renderer draws `count` items, so it draws the prompt as an item at x=0, y=0.
`tools/extract/text.py` stops parsing at the first `00` byte where an item starts, which is
why it listed 73 of these labels as unreferenced. Method: hex of 0x0E7202, 0x0FBA62,
0x0E89DB and the renderer's menu loop (`text_render.cpp` menu()). Confirmed: every menu
string round-trips with count-driven parsing (below).

### Export (tools/l10n/export.py)

Every main-table string, card name/ability name, program string and debug label is
decoded into tagged text (`tools/l10n/cf2text.py`), formatted, parsed back and encoded,
and the export stops unless the bytes are identical. All **3,881 entries round-trip**.
Counts (2026-11-22, `work/l10n/summary.txt`):

| Kind | Entries | Glyphs |
|---|---|---|
| story | 1,349 | 31,193 |
| story_menu | 41 | 968 |
| card_profile | 425 | 16,835 |
| card_text | 425 | 9,695 |
| support_hint | 321 | 6,325 |
| battle | 312 | 5,066 |
| battle_menu | 24 | 374 |
| rules_help | 28 | 3,501 |
| system | 242 | 3,241 |
| system_menu | 5 | 74 |
| card_name | 424 | 1,890 |
| card_ability | 220 | 1,239 |
| speaker_name | 34 | 116 |
| debug | 24 | 192 |
| prompt_label | 2 | 23 |
| ui_label | 4 | 5 |
| name_entry | 1 | 68 |
| **total** | **3,881** | **80,805** |

Layout: 350 entries measured by the probe, 3,184 from their kind's most common measured
layout (marked as a guess), and 347 unknown (kinds the probe never saw drawn: rules help,
support hints, debug labels, prompt labels). Tags used in the source: `{br}` 4,213,
`{speaker}` 967, `{item}` 240, `{name:}` 165, `{card:}` 90, `{g:}` 78, `{menu}` 70,
`{num}` 29, `{yesno}` 25, `{choice2}` 4, `{text:}` 3, `{choice3}` 1. Confirmed.

### Loader design (src/game/l10n*)

- **Overlay.** Each translated string is encoded into the game's byte encoding and
  appended to an overlay. The frontend attaches the overlay as flash chip 1, which the
  machine maps at 0x800000-0x9FFFFF. It does this **after** `Machine::reset()`, so the HLE
  BIOS has already written 0x6C59 = 0 (no second chip) and the game's save code still sees
  one 16 Mbit chip. ROM code that walks a string reads the overlay like any cartridge
  byte. No edit to `src/ngpc/` was needed (`FlashChip::attach`, `Machine::flash(1)` were
  already public). Confirmed: the dialogue box (still the ROM routine in the generated
  code, and the game worker's readable version, both through `text::string_address`)
  shows overlay strings, pages them and reads their speaker byte (frames below).
- **Glyph numbers.** Translation tiles get glyph numbers 0x300-0x7FF, the two-byte codes
  `03 xx`-`07 xx` the renderer already decodes (0x100 * page + xx). The ROM font ends at
  0x2EF, so nothing clashes. The ROM's own text uses second bytes 00-1F after `01` (for
  example `01 0B` 385 times), so byte walkers must already treat the pair as one glyph.
  Second bytes 00-FF are therefore safe. Confirmed (count over all strings); that no other
  walker mishandles them is likely.
- **Hooks** (all no-ops when no language is active):
  1. `text::string_address` returns `l10n::remap(table entry)`.
  3. `text::draw_glyph` takes glyphs 0x300+ from the language's tiles.
  4. `draw_text`, `draw_plain`, `draw_name` and inserted strings remap a ROM string start
     to its translation. This covers card names drawn by card number, menu item labels
     the program points at directly, and program strings. The yes/no label goes through
     `glyph_of`, so a translated label may use two-byte glyphs; the ROM label has none, so
     it is drawn as before.
- **Remap table.** Keys are the ROM addresses of translated string starts and of every
  item label of a translated menu, when the translation has as many items as the ROM
  record.
- **Layout rule** (`l10n_tags.cpp` and `cf2text.layout()`): a full-width glyph takes a
  tile, and half-width glyphs pair up two per tile. A lone half-width glyph before a tag,
  a full-width glyph or the end takes its own tile. An empty cell is ROM glyph 0x40. The
  C++ and Python versions run the same 13 cases in `tools/l10n/testdata/layout_vectors.json`,
  and on the two samples they count the same cells (C++ 150 / Python 150 for English,
  114 / 114 for Korean). Confirmed.
- **Activation.** `cf2 --lang CODE|FILE` (and `cf2-l10n-shot --lang FILE`) loads the file,
  attaches the overlay, sets the language active and installs the readable routines
  ("all"). The old `--lang ja|en` of `cf2`, which set the BIOS language byte, is now
  `--bios-lang`. `--interpreter` with a language is refused (no overrides on the
  interpreter). Confirmed (runs).

### Screens covered

Checked by viewing `cf2-l10n-shot` frames of `tests/inputs/story_duel.txt` (with `--pin`),
2026-11-22. Confidence: confirmed for each screen listed.

| Screen | What shows translated | Frames (shots in work/l10n/shots/) |
|---|---|---|
| Story dialogue box | lines, pages, typewriter reveal, speaker label, player name insert (in the ROM font) | sheet1.png, sheet2.png, sheet3.png (frames 440-1100) |
| Yes/no prompt in the dialogue box | prompt text and the `{col:}`-placed label; the cursor works | sheet2.png, frame 830 (Korean column) |
| Duel hand list | card names (`card.N.name`) | sheet5.png, frame 5300 |
| Card picture label (hand, field, battle) | card names | sheet5.png, frames 5300, 6520 |

Every draw through the readable renderer is covered in the same way (battle messages,
menus, card texts, glossary, deck screens). Those screens use the same hooks but were not
viewed with a translation. Not covered:

- the name entry grid and the player's name, which stays as entered (ROM kana/capitals);
- opponent names at RAM 0x42C8 (copied there by ROM code, unchanged in the frames above);
- strings built in RAM (0x64D0, 0x6510);
- text that is graphics (title logo, "CARD BATTLE", "Set up", "first select", signs);
- the debug menu (keys accepted, not viewed).

### Font evaluation

Mock-ups from `tools/l10n/font_eval.py` on the Japanese frame 440 (made-up sample lines),
in `work/l10n/shots/eval/` (options.png, ko_compare.png). The in-game prototypes are the
sheets listed above. Viewed. Confirmed as images; the judgements are opinions.

| Option | Line in the box | Glyph numbers | Notes |
|---|---|---|---|
| (a1) ROM font, one per tile | 18 characters, capitals only | 0 | the patch-era look; "SAMPLE LINE ONE: A" fills a line; no lowercase in the ROM |
| (a2) CF2 Mono 8 half width, two per tile (**built**) | 36 characters | one per distinct letter pair (150 for the sample) | readable lowercase with descenders, same pixel grid as the game, every layout rule stays tile-exact |
| (a3) Galmuri7 proportional | ~30-34 characters | one per distinct tile of every line (thousands) | nicest Latin, but needs per-line tiles drawn at run time, so a different glyph scheme |
| (b1) CF2 Mono 8 Hangul, 7x7 in 8x8 (**built**) | 18 syllables | one per distinct syllable | legible at 4x scale; dense jamo (뷁, 쳇) get cramped; a space costs a whole tile |
| (b2) high-resolution text layer (Galmuri11 at 2x over a 4x picture, mock only) | 18 syllables, any font | none in the game | much clearer Hangul; the frontend must find text tiles on the planes (scroll, window, priority, palette) and draw over them; nothing at 1x; ties in with Phase 7 |

Recommendation:

- **English: (a2).** It is built, needs nothing from the frontend, and doubles the room per
  line compared with the ROM font.
- **Korean: (b1) now, with (b2) as a later option.** (b1) works in every frontend and at
  1x, and keeps the game's look. (b2) can reuse the same data later: the overlay already
  maps each translation tile to its characters, so a high-resolution layer can draw those
  characters over the tiles in the upscaling phase without changing the language files.
- **Fonts:** Galmuri v2.40.4, SIL OFL 1.1 (redistribution allowed, including modified
  versions; no Reserved Font Name is declared). The converted subset is committed as
  `third_party/cf2mono8/` under a new name with the original copyright and the licence.
  The other Galmuri files used for the mock-ups stay in `work/l10n/fonts/` and are not
  committed. Method: Galmuri's `ofl.md` and `LICENSE.txt`.
- Measured: GalmuriMono7 has 4-px advances for all 94 printable ASCII characters (3 px of
  ink) and 8-px advances for all 11,172 Hangul syllables (7x7 ink, baseline at the bottom).
  53 glyphs (accented capitals and similar) do not fit 8x8 and are left out. Method:
  `tools/l10n/font.py`. Confirmed.

### Verification

| Check | Result |
|---|---|
| ctest, `work/build-l10n` (no ROM) | 23/23 pass. The l10n tests are `l10n_json`, `l10n_tags`, `l10n_font`, `l10n_layout`, `l10n_loader`, `l10n_hooks` and `l10n_python` (9 Python tests: codec round trips, the shared layout cases, check.py on a made-up source, glyph-name and program-string tables kept in step) |
| ctest, `work/build-l10n-recomp` (CF2_ROM) | 23/23 pass |
| `cf2-gamecheck --game all --poison`, `reload.txt` (deck_save save) | **same game**: 3,259 ticks, 0 differing |
| `cf2-gamecheck --game text,card --poison`, `story_duel.txt` | **same game**: 47,353 ticks, 0 differing (1 single-tick tearing, not counted) |
| `cf2-gamecheck --game all --poison`, `story_duel.txt` | **different** from tick 3,671: RAM 0x4080-0x4082. The same difference appears with `--game dialogue,window,card`, which installs none of the text routines my hooks are in. It comes from the parallel game worker's new dialogue/window routines, not from the l10n hooks. Reported to the parent. |
| `cf2-fntest`, `story_duel.txt` | all entries match (every text and card routine; e.g. draw_text 458, draw_glyph 9,720) |
| `cf2-fntest --synthetic`, `reload.txt` | all entries match, including 2,184 synthetic draw_text cases with both yes/no layouts (the `glyph_of` edit in yes_no) |

All runs are with the tree as of 2026-11-22 ~11:30, which includes the other workers'
uncommitted changes. Confidence: confirmed.

### Open issues

1. **Glyph budget for Korean.** 1,280 tiles per language. A full Korean translation of
   about 80k characters may need more distinct syllables (a guess: 1,100-1,500). If so,
   (a) reclaim kanji pages 0x100-0x1DF and 0x260-0x2EF (about 360 more) once every string
   that uses them is translated, or (b) allocate glyph numbers per screen. `check.py`
   reports the count.
2. **Yes/no cursor positions** are ROM data (item records at 0x2061B2-0x2061E1, referenced
   by 0x4174), so the second answer has one tile. Translating them needs those records
   in the overlay too.
3. **Opponent names / RAM names**: 0x42C8 is filled by ROM code. Whether it copies from
   text 3000+ (and would then copy at most 8 bytes of overlay encoding, 4 two-byte glyphs)
   is not examined.
4. **Name entry** (code.247A56) needs a redesign for Latin/Hangul input.
5. **Timing**: text length changes the typewriter reveal time, so frame-keyed scripts
   drift with a translation (seen: English is a few frames behind Japanese around frame
   700). A translated play-through needs scripts keyed to game state.
6. Kinds the probe never saw drawn (rules help, support hints) have no measured room.
   Scripts that reach those screens would fill it in.
7. `cf2-gamecheck --game all` on story_duel currently differs because of the dialogue
   routines (see Verification). Re-run once the game worker's change is final.

## 2026-11-22 (wave 5: translatable by a pack alone)

Goal (worker_rules.md, wave 5): any language from a pack alone: no glyph budget, fonts as
pack data, width-aware layout, RAM strings, a pseudo-locale. Build dirs `work/build-text`
(ROM-free) and `work/build-text-recomp` (CF2_ROM = work/cf2.ngc). Confidence per claim.

### Why the glyph budget existed, and the design that removes it

- The game never allocates tiles per glyph: every draw routine copies each glyph into the
  *next tile of the area the caller gives* (`dest`, `capacity`, `row_width`;
  `text_render.cpp`, ROM 0x205FE2). The "1,280 tiles" limit was only the number of
  two-byte glyph *codes* (03 xx-07 xx) the old loader gave pre-rendered cells. Method:
  reading `text_render.cpp` / `l10n_tags.cpp` (old). Confirmed.
- New design ("render glyph runs directly into the tiles the game assigned to an area"):
  the overlay holds *characters*, each as a two-byte code 03 xx-06 xx whose character is
  found by the code's overlay address (`Language::char_at`), so the code value carries no
  limit. The renderer's pack path (`text_render.cpp`) lays a line out with the pack's fonts
  when it draws it (`l10n_layout.cpp` fit()) and packs the pixels into tiles from `dest`
  on, writing at most `capacity` tiles. Nothing else in character RAM is touched and no
  tile is allocated, so there is nothing to recycle when a window closes. Confirmed by the
  tests and the audit below.
- Control codes, prompts, choices, menus and inserts keep the ROM path's behaviour; a row
  break made by the layout is handled exactly like a 0B (`line_break`), so the dialogue box
  (one row per call, capacity = row width = 18) gets TEXT_FULL_AT_BREAK and goes on with
  the next word on the next row/page. Confirmed (hooks test; screenshots).
- ROM byte walkers still see one glyph per two-byte pair (as for 01 xx / 02 xx), and the
  overlay is still mapped as flash chip 1 after reset. A character code met outside the
  overlay (a ROM routine copied it) is drawn from the pack font by its value (exact for the
  first 1,024 characters; `draw_glyph` hook). Likely sufficient: no such copy was seen.
- An area with `row_width` 0 or wider than the area is treated as one row (text clipped),
  and a {br} there ends the call (the ROM's 0B loop would never end with row width 0).
  Confirmed (area test covers row width 0).
- `cf2-l10n-ramwatch` (new, tools/l10n/ramwatch): reports writes to watched RAM and the
  registers at given PCs, on the interpreter. Used for the RAM strings below.

### Collision proof (Audit)

`l10n::Audit` (on only in tools) counts every tile the text renderer writes and whether it
lies inside `[dest, dest + 16 * capacity)` of the call (`count < capacity` at the write).
`tools/l10n/audit_all.sh` runs all nine tests/inputs scripts (full length, `--pin`, the
saves of run_cov.sh) three times: Japanese with the readable routines (`--game all`), the
same-width pseudo-locale and the stress pseudo-locale. Result 2026-11-22
(`work/l10n/audit.txt`), confirmed:

| script | cells ja / sync / stress | tiles ja / sync / stress | outside the area |
|---|---|---|---|
| story_duel | 10,894 / 10,894 / 22,942 | 253 / 253 / 408 | 0 / 0 / 0 |
| deck_save | 12,312 / 12,311 / 24,234 | 370 / 370 / 408 | 0 / 0 / 0 |
| capcom_duel | 11,532 / 11,532 / 7,585 | 253 / 253 / 266 | 0 / 0 / 0 |
| free_battle_win | 14,228 / 14,228 / 19,899 | 214 / 214 / 221 | 0 / 0 / 0 |
| glossary_options | 12,460 / 12,460 / 13,314 | 297 / 297 / 304 | 0 / 0 / 0 |
| reload | 978 / 978 / 1,109 | 175 / 175 / 217 | 0 / 0 / 0 |
| story_duel2 | 11,333 / 11,333 / 18,583 | 225 / 225 / 234 | 0 / 0 / 0 |
| tutorial | 2,639 / 2,639 / 3,660 | 100 / 100 / 120 | 0 / 0 / 0 |
| world_map | 252 / 252 / 409 | 55 / 55 / 60 | 0 / 0 / 0 |

- With the same-width pack the set of tiles written is *identical* to the Japanese run's in
  every script (audit.py: "none" not in the Japanese run). deck_save differs by one cell
  in total count (12,311 vs 12,312), not in the tile set; not examined (guess: a ROM
  string where a 1-tile run became "[]" plus an insert boundary).
- The stress pack writes tiles the Japanese run did not reach (more rows of the same areas:
  wrapped lines, longer names in their full room), always inside the caller's area
  (0 outside). The scripts drift under it (different screens at the same frame), as
  expected.
- ROM-free: the `area` test draws 400 random pack strings (Latin, CJK, Hangul, Thai marks,
  wide glyphs, {br}, {g:}, {num}) into random areas (capacity 1-40, row width 0-cap),
  following `next` for up to 20 calls, with marker tiles on both sides: markers kept,
  `violations` 0. Confirmed.

### Fonts as pack data

- `.hex8` v2: `CODEPOINT:ADVANCE:ROWS` (8-px rows, as before) or
  `CODEPOINT:ADVANCE:LEFT:ROWS` (16-px rows); advance 0-16, left -8..8. The old files load
  unchanged. `font::Chain` is the fallback chain (`"fonts": [...]`); `font::Strip` packs
  glyphs (one cell kept open behind the pen for combining marks). Confirmed (font test).
- CF2 Mono 8 under proportional packing gives exactly the old pair cells (two 4-px glyphs
  per tile, 8-px glyphs one tile when aligned): font test `strip_of("Ab")` equals the old
  `render_cell`. The sample packs render as before (work/l10n/shots/wave5/samples.png,
  viewed). Confirmed.
- `tools/l10n/font.py --mono` reproduces `third_party/cf2mono8/cf2mono8.hex8` byte for byte
  (cmp). Without `--mono` BDF glyphs keep DWIDTH and bearings: Galmuri7 Latin/Greek ranges
  give 257 glyphs, 253 left out (accented capitals, 9 rows tall). `--ttf` (Pillow/FreeType)
  on Galmuri7.ttf at 8 px gives the same 95 ASCII glyphs as its BDF (diff empty); at 9-10 px
  most do not fit 8 rows. Confirmed.
- In game: a pack with `"fonts": ["galmuri7p.hex8", cf2mono8]` (Galmuri7 proportional,
  converted into work/, then CF2 Mono 8) draws proportional Latin with ø/Hangul from the
  fallback (work/l10n/shots/wave5/proportional.png, viewed; 21 debug labels failed: wider
  than their fixed 8 tiles). Confirmed.

### Layout rules

`l10n::fit()` / `cf2text.fit()` (docs/l10n.md, "Room and line breaking"). The 24 cases of
`tools/l10n/testdata/fit_vectors.json` (with `test2.hex8`: proportional, a 10-px glyph,
a Thai base + advance-0 mark, CJK kinsoku, ZWSP, inserts, {col}, clip mode, a start
column) pass in C++ (suite `fit`) and Python (`Layout.test_fit_cases`); the break-class
sets are compared between the two sources by `test_break_classes_match`. The encoding
cases (`layout_vectors.json`) give the same tiles and character counts in both
(`encode` suite / `Layout.test_encode_cases`). Confirmed.

`check.py` now lays strings out with fit(): dialogue wraps (no error), one-row areas and
fixed labels clip (error/warning when cut), multi-row areas error when the rows exceed the
area. On the packs (2026-11-22): pseudo-sync 0 errors, 7 warnings; pseudo (stress) 90
errors (49 names/labels cut, 41 areas over their rows), 1,001 warnings; sample-en and
sample-ko 0/0. The glyph-cell budget is gone; it reports distinct characters instead.

### Strings in RAM (cf2-l10n-ramwatch on deck_save.txt, interpreter)

- **Opponent name 0x42C8**: written by 0x206AF0 inside 0x206ADB, which calls the string
  lookup 0x2067FF for id 3001 + A (XDE = 0x2F2DD3 = text 3002 "ハルナ" at frame 3,231) and
  copies at most 7 bytes, then writes 0 to 0x42CE. 0x42C0-0x42CF is also written by
  0x20A386 (frame 21,995, a load from the save) and cleared by 0x204DBC, so it is saved
  data. Method: ramwatch `--range 42C8-42C9 --regs-at 206AE7` + `ngpc-run --dasm 206AB0:40`.
  Confirmed.
  Handling: `text::string_address` uses `remap_lookup`, which leaves ids 3000-3099 at
  their ROM address, so the copy (and the save) keeps the game's bytes; every draw of a RAM
  source goes through `Language::ram_lookup`, which matches the RAM bytes against the ROM
  bytes of every translated string (and the 7-byte prefix of speaker names) and draws the
  translation. Confirmed: no 0x42C8 source left in the audit's untranslated list; `ram` test.
- **0x64D6 (0x64D0 buffer)**: a scratch buffer many routines use. As text: counters and
  clocks built by the program in ROM digits ("30/424", "0:13", "　　312"), the "No." icon
  glyphs, and the deck label. **Deck label**: 0x248FD5 copies up to 10 bytes from XIY+2 =
  RAM 0x56BE (a deck record, "SNK" here) to 0x64D6, appends F4 E6 B6 (デッキ) and 00, and
  draws it with draw_text from tile 0x103, 13 tiles (HL = 0x0D0D). Method: ramwatch
  `--regs-at 248FE8` + dasm 248FB0. Confirmed. Handling: `RamFormat` "ram.248FD5" (suffix
  F4 E6 B6), translated with `{part}` (`SNK[cäøc]` in the sync shots, viewed). Counters
  and clocks stay in the game's digits (not Japanese).
- **0x6516 (0x6510)**: the player's name copied by 0x24779A (name entry, frame 681) and
  drawn by 0x250872/0x25097F (cap 10). Player-typed: not translated.
- **0x42C0** (player name): typed on the name entry grid (0x2477E5 writes it). Left as is;
  drawn translated only if it equals a translated string. The name entry redesign is the
  gfx worker's.
- **Numbers**: `{num}`/`{num:24}` use the pack's `numbers` (digits in any script, group
  separator); without it the ROM digits as before. Measuring a line peeks the argument ring
  without taking arguments (`TextArgs::peek`). Confirmed (`hooks`, `ram` tests).

### Pseudo-locale and screens (2026-11-22)

`tools/l10n/pseudo.py` (stress) and `--sync` write work/l10n/pseudo.json and
pseudo-sync.json from ja.json: 3,881 keys (3,340 non-empty; the name entry grid left
out). Contact sheets ja | sync | stress for every script, frames picked where ja and sync
differ most: work/l10n/shots/wave5/<script>.png (viewed: story_duel, deck_save,
glossary_options). Seen working, translated: dialogue box (wrap, paging, Hangul words,
typewriter), speaker labels, yes/no prompt and label, battle menu, battle messages, card
names on cards and hand lists, opponent name in the duel header, hand list title
"<player>[...]", deck menu with the deck label, deck-make list, card menu, glossary
list and rules help text, option menu, data save screen, tutorial captions. Confirmed for
those frames.

Still Japanese with a pseudo-locale (audit.py list + the sheets):

- the player's typed name (RAM 0x42C0, 0x6516) and the name entry grid (code.247A56);
- text that is a picture (tutorial "STEP 1 デッキを組む" banners, the "カード部" sign, the
  title/"CARD BATTLE" logos, CPU/CABLE icons): graphics, gfx worker;
- 0x239E81 (frame-piece glyphs, not text).

Stress-mode screens show what translators must handle: labels lined up with ideographic
spaces push into each other when longer (battle menu, glossary list), names are clipped
to 7-8 tiles, and the 40% longer lines need more dialogue pages.

### Verification (2026-11-22, tree with the other workers' changes)

| Check | Result |
|---|---|
| `cf2-l10n-tests` suites json, tags, font, fit, encode, loader, hooks, area, ram | pass |
| `l10n_python` (17 tests) | pass |
| `cf2-verify` story_duel.txt (no overrides) | LOCKSTEP OK, 47,302 frames |
| `cf2-gamecheck --game all --poison` story_duel.txt, no pack | same game: 47,293 ticks, 0 differing (1 single-tick tearing) |
| `cf2-gamecheck --game all --poison` reload.txt (deck_save save), no pack | same game: 3,259 ticks, 0 differing |
| audit_all.sh, 27 runs | 0 writes outside an area; sync = Japanese tile sets |

### Open issues (wave 5)

1. Scripts drift under the stress pack (text length changes reveal time and pages); only
   the sync pack follows the Japanese scripts. State-keyed scripts (bot worker) would let a
   stress run reach every screen.
2. No shaping or bidirectional text (Arabic, Hebrew, Indic): out of scope, documented.
   Thai-like scripts need U+200B from the author; combining marks reach back only one cell.
3. ROM code that measures a string by counting bytes (centring, cursor placement) would
   count characters, not tiles. None was seen on the reached screens; readable screen code
   should measure through the layout (docs/l10n.md, "For code").
4. RAM matching is exact on bytes: a RAM string equal to some translated ROM string is drawn
   as that translation even if it means something else (unlikely for names; noted).
5. Counters, clocks and other strings the program builds with its own digits stay in ROM
   digits; a pack can only change `{num}` inserts.
6. Fonts are 8 rows: accented capitals of most 8-px fonts do not fit with the baseline on
   row 6.
7. `tools/l10n/probe_all.sh` was extended by another worker (bot scripts); not reviewed here.

## 2026-11-22 (wave 6: menus worker, pack layout and menu layout)

Goal (worker_rules.md, wave 6): a pack's `"layout"` object is loaded and checked the same
way by the game and `check.py`; menu items get positions and widths that fit translated
labels; the glossary / card menu lists keep their columns. Build dirs `work/build-menu`
(ROM-free) and `work/build-menu-recomp` (CF2_ROM = work/cf2.ngc). Logs under `work/menu/`.

### Pack layout loading

- `Language::build` reads `"layout"` with `layout::Table::load` (all or nothing). A refused
  layout is reported in `report().messages` ("... (the layout is not used)") and the strings
  still load; `l10n::set_active(lang)` makes the pack's table the active layout table when
  it changes anything (`has_layout()`), and `set_active(nullptr)` / another pack takes it
  off again (a table set by `CF2_LAYOUT` is left alone by a pack without a layout).
  Method: code + `cf2-menu-tests loader` (refused layout: `menu.auto: 3`). Confirmed.
- Shared schema: `tools/l10n/layout_schema.json` is generated from the C++
  (`layout::schema_json()`: fields with key/ROM/min/max/description, the constraints, the
  `menu.<id>` member ranges, the column lists); `cf2-menu-tests schema` fails when the file
  is stale (`cf2-menu-tests --write-schema` rewrites it), so it cannot drift from the code.
  The cross-field checks are now data (`layout::constraints()`: less / within / disjoint),
  which `Table::check` and `menu_layout.validate_layout` (Python) both interpret;
  `cf2-menu-tests constraints` compares the data-driven check with the wave-5 hand-written
  one on 20,000 random tables (same verdict every time). The card screens' own checks
  (`check_card_fields`, cards worker) stay in code: the schema names them under
  `checked_in_code_only`, so check.py checks their ranges but not their cross-field rules.
  Confirmed.
- `tools/l10n/testdata/layout_cases.json` (27 objects, accepted / refused) gives the same
  verdicts in C++ (`cf2-menu-tests cases`) and Python (`test_layout.py`). Confirmed.

### Menus: what moves and why the cursor follows

- Every 0E menu is drawn by the renderer's menu handler (0x2061E2, `text_render.cpp`
  `menu()`) and its cursor is the dialogue box's (0x205CAE move, 0x205D1A draw,
  `dialogue.cpp`), which reads the same record through RAM 0x4174 (first item) and 0x4178
  (item offsets). Method: the only readers of 0x4174/0x4178 in the linear disassembly are
  0x205CBD-0x205EA3 (cursor) and 0x206138-0x2062FB (renderer). Confirmed. So a laid-out
  menu is a record with other numbers: `Language::lay_out_menus` writes x/y/links into the
  translation's record in the overlay, and the renderer clips each label to the layout's
  width (`menu_widths(first item)`). No dialogue code changed. Confirmed (cf2-menu-walk below).
- 70 strings hold a menu (ja.json); none of the main menu's buttons (pictures, 0x246AA7)
  or the CARD MENU / deck build choices (text 41 / 44 in the dialogue box, cursors drawn by
  the screens' own code) is a 0E record. Method: export + `cf2-menu-walk` (it only stops at
  0E/prompt records; it never stopped on those screens). Confirmed.
- Automatic layout rules (`menu.h`, docs/l10n.md "Layout"): keep everything when the labels
  fit; else keep the grid (rows, order, columns by x) and so the links, move the columns by
  their widest label, share out spare tiles, cut the widest column first when it does not
  fit; each label then gets its row up to the next cursor. Overrides (`menu.<id>`) set
  x/y/width/links per item, `"links": "auto"` derives the links (row neighbours, nearest x
  in the row above/below, wrapping). The 16 cases of `testdata/menu_vectors.json` give the
  same results in C++ and Python. Confirmed.
- On the stress pseudo-locale with `"menu.auto": 1` (`work/l10n/pseudo-menu.json`, made by
  `tools/l10n/with_layout.py`): check.py reports 61 menu labels cut to their width (30 of them
  are the question lines a menu shows as an item, 19-28 tiles in an 18-tile row) and no menu it
  could not lay out. Confirmed (check.py output).

### Lists with fixed columns

- Glossary pages: 0x247DF0 draws text 0x15F + page (XIZ+0x59) from tile 0x70 with HL =
  0x5B0D (91 tiles, rows of 13); the list cursor is 0x250343's (record 0x247FA8), not the
  dialogue box's. Method: linear disassembly 0x247DF0-0x247E49. Confirmed. Second column at
  text column 7 with the cursor at 6: read off the Japanese frame (the ▶ before フェイズ3).
  Likely (the cursor record's bytes were not decoded).
- Text 41 / 44 columns (1/11 and 2/12): from the Japanese spacing (U+3000 runs) and the
  stress shots, where the columnized entries start on the same pixels as the Japanese ones
  (`work/l10n/shots/wave6/glossary_options.png`, bottom rows). Likely.
- The loader rewrites such a translation (`columnize`, l10n.cpp): indent dropped, split at
  `{col:}` or the first U+3000 run, `{col:}` to each column, entries cut before the next
  cursor. The same split is in `menu_layout.column_cells` (check.py reports cut entries).
  Applied to every pack (a translation with the Japanese spacing keeps its columns); the
  sync pack still checks clean (0 errors).

### Proof on screen (viewed)

`work/l10n/shots/wave6/` (left Japanese where present, then stress, then stress + layout):

- `glossary_options.png`: glossary pages in two clean columns (entries cut at 6 tiles), the
  OPTION MENU (text 800: stress overlaps "...한글▶[lïÿ..."; with the layout the second item
  moves to column 12 and the lone third item gets the whole row), the deck build choice
  (text 44) in its columns.
- `walk_battle_1200.png` (cf2-menu-walk frames, cursor on items 1, 3, 4, 5): stress labels run
  into the next item and over the cursor ("바▶[üs"); with the layout each label stops before
  the next cursor (5 tiles each, cut).
- `battle.png`: text 1205 (stress row 2 spills "b 가나[yë..."; with the layout clean).
- `walk_place_6201.png`: the place menu (text 6201; the second column moves to x 9 so
  "[oëäapjë dÿÿþfsg]" fits) and a story menu (text 5001; the question line, an item, is cut
  at the row's end instead of running into row 1).

Audit with the stress + layout pack (`cf2-l10n-shot --audit`, full scripts): story_duel
27,498 cells, glossary_options 14,864, world_map 405; 0 writes outside the caller's area in
each. Confirmed.

### Cursor reaches every item (cf2-menu-walk)

`tools/l10n/menu_walk_all.sh` (new tool `cf2-menu-walk`, tools/l10n/menuwalk/): the first time
each menu or prompt comes up, the pad is taken over and the cursor is walked over every item
the record's links reach and back; the game's cursor (0x416A) is compared with the record
after every press. All nine scripts (tutorial reaches no menu), Japanese (readable code)
and the stress+layout pack (`work/menu/walk2/`): Japanese 47 records walked, 137 of 137
reachable items reached; pack 40 walked, 123 of 123 reached; 0 mismatches, the cursor back on
its start every time (docs/notes-game.md, wave 6, verification). Menus reached with the pack: text 800,
1200, 1201, 1204, 1205, 1206, 1207, 5001, 6201 and the built-in yes/no records 0x2061B2 /
0x2061BE. A press the box has not taken yet (menu still setting up) leaves the cursor; the
walker presses again (up to 3 times): seen once per menu at most. Confirmed.

### Open issues (wave 6, menus)

1. The window width (18) is taken as fixed when laying out at load time (every menu string
   the probe saw is in an 18-tile window); the renderer still clips to the area at draw
   time, so a narrower window could only cut more, never write outside.
2. Inserts in menu labels (`{card:name}` in text 896/898) are laid out at their nominal width
   (8 tiles + brackets), so a short name leaves spare room.
3. The automatic layout never moves items to other rows (the menu area's height, 2 or 4
   window rows, is only known at draw time); 2-column menus with very long labels are cut.
4. The glossary / text 41 / 44 cursor columns are fixed in ROM code (0x250343's record
   0x247FA8, the screens' cursors): not layout fields yet.

## 2026-11-23 (wave 7: the phase 6a done test, donetest worker)

Method and results: `docs/done-test.md`. Build dir `work/build-done-recomp` (CF2_ROM =
work/cf2.ngc), rebuilt at 12:58 with the layouts worker's tree of that time. Logs and runs
under `work/done/`.

### Yes/no label room (cf2-l10n-probe, 0x206178)

- The ROM's yes/no prompt code (0x206100-0x206196, inside draw_text) draws its label in a
  loop at **0x206178**: `ld C,(XIZ+)`, stop at 00, `call 0x2459CC` (one glyph), `inc H`,
  `inc L`, loop while `L < QH`. On the first pass XIZ = 0x206199 (first layout) or 0x2061A7
  (when RAM 0x412A != 0), XIX = 0xA000 + 16 * (10 + one or two window rows: 0x415C, doubled
  unless 0x4158 = 2). Method: `ngpc-run --dasm 206100:80`. Confirmed (listing).
- The probe now records `yes_no_label` at 0x206178 on the first pass only (XIZ = a label
  start): src = the label, tile from XIX, capacity = QH - L (the tiles left for the label),
  row = the window width; the caller is 0x206178 itself (the stack top there is the XIZ
  pushed at 0x206137, not a return address). `tools/l10n/export.py` needs no change: the
  record is a "start" draw of key `code.206199`.
- Measured (16 scripts: the nine of probe_all.sh, name_entry_deck, name_entry_rom,
  cards_screens, bot_shop, bot_vanguard, bot_place8, bot_zett; `work/done/probe/`): label
  0x206199 drawn from tile 28 (layout 2) and tile 46 (layout 3), **capacity 18, L = 0**, so
  its room is the whole window row (18 tiles); the ROM label uses 13 of them. Label
  0x2061A7 was **never drawn** in any of the 16 scripts (0x412A stayed 0), so its room is
  still the kind default (a guess). Confirmed (probe output).
  `tools/l10n/export.py --probe 'work/done/probe/*.json' --out work/done/l10n` gives
  code.206199 `{"source": "probe", "tiles": 18}`; the shared `work/l10n/ja.json` was not
  rewritten (the parent or the text owner should rerun probe_all.sh, which now includes
  the hook, and export.py). `fixed: 13` stays: check.py still holds a translation to the
  ROM label's 13 tiles, which is the safe choice since the cursor columns come from the
  item records (likely; the 5 extra tiles are free room only if the layout moves "no").

### The bot under a language pack (src/bot)

- The bot names texts by ROM address: `TextIndex::id_at(RAM 0x4110)` (the renderer's
  string pointer) and `id_at(RAM 0x4174)` (the menu record), "last ROM string starting
  before the pointer, within 0x400". With a pack both pointers are overlay addresses
  (0x800000+) for translated strings, so `text_id` and `menu_id` would be -1 and the
  policy's text switches (error texts, targets, prompts, save prompt) would not fire.
  Method: reading src/bot/game_view.cpp, rom_data.cpp, policy.cpp. Likely (not run without
  the fix).
- `cf2-l10n-leftover --bot` shows the bot the ROM address of the string an overlay pointer
  is in (`BotView`: overlay span -> ROM string from `Language::remap` over the 6,250 text
  table entries; a menu record pointer keeps its exact offset from the 0E code, other
  pointers are scaled into the ROM string, the start maps to the start). With it the story
  bot plays under the stress pack: bot-fresh (fresh cart, seed 7) duelled, and bot-zett
  (place-14 save, seed 61) placed cards in the ゼット duel. Confirmed (bot logs in
  `work/done/*/bot-*`). Needed change (src/bot, bot worker): do this mapping in
  `TextIndex` itself (it needs the pack's remap table, or a reverse table the frontend
  passes in).
- Under the stress pack bot-zett stalls in the duel card viewer: from frame 6,291 it
  presses B every 55 frames ("card viewer in the duel: B", policy.cpp) and the viewer
  stays (frame 7,000 viewed: card C094's viewer, card text with a ▼ "more" mark). In the
  same run with the sync pack and with no pack the viewer is not stuck (3 such presses
  each by frame 10,500). Likely cause: the stress card text needs a second page, and the
  viewer takes A (page) before B closes it; not traced. Bot issue, not a game defect
  (guess on the cause).

### Done test runs (summary; full table in docs/done-test.md)

- Detector `cf2-l10n-leftover` (tools/l10n/leftover/): per frame, character tiles as drawn
  through the render hook (after the override pack), hashed against 5,652 kana/kanji glyph
  keys (475 glyphs x colour forms) and 1,696 picture keys; visible cells found by rendering
  the frame again with the matching slots blanked. Checked on the Japanese game (story_duel
  0-3,000: dialogue, speaker labels, name grid, yes/no, title logo, place labels all
  reported). Confirmed.
- **The pack's name entry grid breaks frame-keyed scripts**: with `"name_entry"` the same
  presses type other characters and story_duel left the Japanese timing there (frame 3,850:
  a TUTORIAL screen instead of the card club; viewed). Without it (done_pack.py --no-names)
  story_duel shows the Japanese run's screens at 3,850, 7,216 and 46,178 (viewed). Confirmed.
  So sync runs of fresh-cart scripts use the ROM grid and type kana; name entry with a pack
  is covered by name_entry_latin (recorded on that grid) and the bots.
- Result: no string of the pack's text stayed Japanese in any run (24 tests/inputs scripts
  under the sync pack, 15 under the stress pack, two story-bot runs under the stress pack).
  The Japanese glyphs left are typed names in saves, the ROM name grid when the pack has
  none, and the deck list's ー "no BP" dash (glyph 0x2D, drawn by the list code). Confirmed
  (reports `work/done/final-*.txt`, PNGs viewed as listed in docs/done-test.md).
- The stress text drifts the duel scripts from the first duel turn (pixel difference 46-99%
  at duel checkpoints against the sync run); glossary_options, tutorial, cards_screens,
  reload and the three short name entry scripts match at every checkpoint (at most 7%).
  Likely (pixel difference; story_duel 46,178 viewed).

## 2026-11-23 (wave 9: the hi-res text layer, text worker)

Goal (worker_rules.md, wave 9): option (b2) of the font evaluation above, built: pack text
drawn from a 16-px font by the hi-res renderer while the native 8x8 path keeps the layout.
Design, file format, tools and the result table are in docs/upscale.md ("Hi-res text");
this is the evidence log. Build dirs `work/build-htext`, `work/build-htext-recomp`.

### How text tiles are found

- The (b2) note said the frontend "must find text tiles on the planes". It does not have
  to: the text engine already knows every tile it fills (the pack path packs glyphs into
  the tiles from `dest`), so it reports them as draw records, and the renderer asks for a
  slot's record with the slot's current bytes. Scroll, window, priority, flips, sprites
  and palettes then need nothing extra: the layer only replaces the tile's pixels, as
  indexed art. Method: reading text_render.cpp and src/hires/render.h. Confirmed by the
  shots (core + text == stub + text, 0 differing pixels in 38 frame/scale pairs).
- Validity by content, not by events: a record counts only while the tile holds the
  bytes it wrote. First version kept only the last write; at the frame a speaker label is
  redrawn, the label lines are drawn before the write, so the probe
  (`cf2-hires-text-shot --probe 20,108`, glossary_options frame 3,700, pseudo pack) showed
  "bytes DIFFER" for the whole old label (tiles 0x41-0x45) and those lines fell back to
  nearest for that frame. Keeping the write before as well fixes it (records test).
  Confirmed (probe output, then the shots).
- A paper-only cell is never redrawn: the game clears text areas to paper, which can equal
  a recorded blank cell's bytes; drawing a neighbour's spill there would show stale ink.
  Confirmed by reasoning; tested in `hires_text_layer` (not seen on a reached screen).
- Speaker labels: drawn through `DRAW_NAME` (dialogue.cpp `speaker_label`) and the pack
  path; one-character tiles from `draw_glyph` hook 3 are also recorded, but no reached
  screen used that path (run counts equal with and without that hook: 2,754 on deck_save
  with the stress pack). Likely; the hook is covered by `hires_text_hook`.

### Font choice

- Galmuri11 (v2.40.4, SIL OFL 1.1, already in `work/l10n/fonts/` from the evaluation) is a
  16-px pixel font (BDF PIXEL_SIZE 16, ascent 14, descent 2): Hangul 12-px advance with
  11 columns of ink, Latin 5-8 px. With baseline row 13 it fits a 16 x 16 cell; 2 of 12,130
  glyphs in the `hires` ranges do not (¡ ¿). Converted to `third_party/cf2hi16/` under a new
  name with the original copyright and the licence, as for CF2 Mono 8. Method:
  `tools/l10n/font.py --hires 2`, its report; sheet viewed (Latin rows). Confirmed.
- Galmuri14 (21 px) would not fit 16 rows at N = 2; at N = 4 Galmuri11 at 2x gives 24-px
  Hangul in a 32-px box, the look of the ko_compare mock-up. A TTF rasterised at 8N px
  (`--hires S --ttf FONT --size PX`) is supported for packs that want a smooth font.
- Latin: CF2 Mono 8 gives every letter a 4-px advance, so hi-res Latin is centred in 8-px
  (N = 2) slots: readable and sharp, but monospaced ("Hel lo" gaps around narrow letters).
  A pack with a proportional native font (e.g. Galmuri7) gets proportional hi-res text.
  Opinion from the sheets.

### Verification (summary; numbers in docs/upscale.md)

| Check | Result |
|---|---|
| ctest, work/build-htext (no ROM) and work/build-htext-recomp | 62/62 each (new: hires_text_records, _hook, _font, _raster, _layer, _stub, _font_py) |
| cf2-verify, story_duel | LOCKSTEP OK, 47,400 frames |
| cf2-gamecheck --game all --poison, no pack | story_duel same game (47,353 ticks, 0 differing); reload same game (3,259, 0) |
| records on vs off, with a pack (tools/l10n/hires_text_gate.sh) | identical RAM/VRAM/frame hashes every frame: story_duel and deck_save x sample-ko, sample-en, stress |
| exactness of both compositors with no text | 0 differing pixels against nearest in every shot (x2, x4) and in 6 random-VRAM frames (x1-x3, colour and K1GE mode) |

Confidence: confirmed (tool output, sheets viewed).
