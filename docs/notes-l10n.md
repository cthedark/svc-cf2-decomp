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
