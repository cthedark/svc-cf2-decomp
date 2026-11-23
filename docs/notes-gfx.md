# Text graphics, override packs and name entry: evidence log

Dated log for `src/gfx/`, `tools/gfx/`, `src/game/name_entry*`, the K2GE render hook and
`docs/text-graphics.md`. Every claim names its method and a confidence: **confirmed**
(checked by running it or viewing it), **likely** (follows from code or data, not
separately tested), **guess**. Corrections go below the original claim; nothing is
deleted. ROM offsets unless marked as CPU addresses (CPU = offset + 0x200000).

## 2026-11-22

### Screen samples

- `cf2-gfx-scan --scan` (interpreter, `work/build-gfx`) over nine `tests/inputs` scripts
  (`tools/gfx/scan_all.sh`; `reload`, `tutorial`, `glossary_options`, `world_map`,
  `story_duel2`, `free_battle_win` with the `deck_save` save from
  `work/game/cov/deck_save.sav`; `free_battle_win` with the six pinned reads) wrote 3,567
  samples: a sample 20 frames after at least 24 character tiles, 128 map entries or 16
  sprites differ from the previous sample. Confirmed (run; logs `work/gfx/scan/*.log`).
- `tools/gfx/survey.py`: for each sample, each visible cell's tile was matched against
  the ROM as runs of consecutive tiles (as in `screens.py --provenance`), one-colour tiles
  and lone single-tile matches left out. 37,239 (sample, run) uses merged into 492 ROM
  ranges: 293 in 0x090000-0x0DFFFF (UI), 25 background, 112 card art, 62 font (text glyphs
  the renderer copied, matched by chance as runs of 2-3). Confirmed (run).
- The 318 UI/background ranges were viewed as labelled crops (`work/gfx/survey/sheet_00`
  to `sheet_15.png`) and every one with lettering became an inventory item. Confirmed
  (viewed); the reading of each item's words is in its `what` field.
- Tile blobs never shown on a sample (`tools/gfx/unseen_blobs.py`): the {ptr24, u16
  count} pairs in 0x090000-0x09FFFF (three pointer bytes with 0x2A-0x2D as the top byte,
  then a count; 360 pairs with counts up to 0x200) not covered by a survey range: 143
  blobs, rendered as 16-column tile strips (`work/gfx/survey/unseen_00-02.png`) and viewed. 40 with lettering
  are inventory items with a `tiles` source (layout unknown; most strips read left to
  right). Confirmed (viewed) for the lettering; the pair scan includes false positives
  (likely), which were simply not lettering.
- NAME (0x0C16FC) shows as the name entry heading (`story_duel`/`deck_save` frame 700,
  viewed) but no sample matched it: the scan's samples around frame 400-800 caught the
  screen while it faded (guess) or the heading tiles start one tile earlier. Left as a
  `tiles` item.

### Findings per kind (all viewed)

- Headings: 15, all English, 8 px high in the top bar, palette 0x110 (plane 1 or
  sprites). Confirmed.
- Menu buttons: 88 x 16 (22 tiles), palette 0x256 on plane 1, all Japanese. The
  highlighted button (cursor on it) uses palette 0x257 and tiles that are **not in the
  ROM**: at `deck_save` frame 47300 (cursor on Story) the 22 cells match no ROM tile, at
  47400 (cursor elsewhere) they are 0x0C9893-0x0C99E3. Method: `cf2-gfx-scan --dump-at 47300,47400`,
  then `gfxlib.provenance` on the 22 plane-1 cells of the button rectangle (x 72-159,
  y 24-39). Confirmed. How the game makes them (a colour change in the
  tile bits) was not examined.
- Help bubbles: 11 pictures of 12 x 4 tiles (48 tiles, 0x300 bytes each) back to back
  at 0x0CF1D9-0x0D12D9, palette 0x25A, three lines of Japanese each. Confirmed (viewed in
  the samples of the main, battle and deck-work menus). Which bubble belongs to which
  menu item is from the sample it was seen on (likely; bubble 4 was seen only partly).
- Story backgrounds: all 16 (0-15) carry a Japanese place label in their own tile set
  at about tile x 1-8, y 1-2 (`work/gfx/bg_sheet.png`, from `screens.py --backgrounds`,
  viewed); 6, 8, 11 and 14 also carry English signs. Confirmed. Background 4 shares
  background 0's record, so it is not a separate item.
- Duel banners: Set up, first select, 1st.Attack / 2nd.Attack (with two kanji each, two
  copies each), NEXT TURN CHANGE, K.O., WINNER and LOSER (vertical), GameSet (plane 1; its
  plane 2 range 0x0A0250-0x0A06B0 is only the glow behind it), GET + CARD GET, BATTLE
  START. Confirmed.
- ROM font: glyphs 0x00A-0x00F are BP, SP, UP in two halves each; 0x010-0x01B
  coloured digits 0-9, + and -; 0x1EF HP; 0x1FF SP; 0x200-0x209 rarity badges S, A, B, C,
  D (two glyphs each). Method: the glyphs drawn at 4x and 8x from 0x08D00C + 16 * N
  (`work/gfx/font_pictures.png`, `font_200.png`). Confirmed.

### Override packs and the K2GE hook

- `RenderHook` in `src/ngpc/k2ge.h`: `before_line()` before each visible line,
  `chars` read by `tile_row()`. With no hook the renderer is unchanged: `cf2-verify`
  LOCKSTEP OK on `story_duel` (47,400 frames) and `cf2-gamecheck` (which also compares
  the pictures) reports the same game; two no-pack runs give byte-identical frames
  (`cmp` of `deck_save` frame 6000). Confirmed.
- `TileOverrides` changes only the picture: with the test pack the item activations
  follow the screens (`cf2-gfx-scan` report: `title.press_a` frames 13-323,
  `head.card_battle` 4815-20843, `duel.loser` 20844-20908, `bg.1` 324-21999,
  `head.main_menu` / `btn.story` / `btn.story_lit` 21999-47400 on `deck_save`). Confirmed.
- Unit tests (`cf2-gfx-tests`): pack reader (valid pack, refusals, the FNV value of 16
  zero bytes 0x88201fb960ff6465, checked against Python), substitution (an item with one
  of two tiles loaded stays off; both loaded: both slots drawn replaced; the CPU's VRAM
  unchanged; a tile rewritten mid-frame shows from the next line; `require` keys gate
  without replacing). Confirmed.
- `pack.py` refused the first test pack: the plate painted repeated button body tiles
  differently in different cells ("the same original tile is edited differently"), and
  warned about shared tiles. This is how the limits in docs/text-graphics.md were found.
  Confirmed.
- Test pack shots viewed: `work/gfx/shots/final_1.png`, `final_2.png` (interpreter,
  `deck_save`), `work/gfx/shots/sheet_lang.png` (recompiled game, `cf2-gfx-shot --lang
  work/gfx/test-lang.json --pin`, `story_duel`): PRESS A BUTTON, CARD BATTLE, MAIN MENU,
  LOSER, the Story button in both states and background 1's label show the synthetic
  plates; everything else is as without the pack. In the language run the dialogue box
  shows the sample English strings at the same time. Confirmed (viewed). With a
  language the run drifts in time (text length changes the typewriter reveal, as
  notes-l10n.md says), so the duel was not reached by frame 9000 in that run.
- `cf2 --gfx work/gfx/testpack --frames 120` and `cf2 --lang work/gfx/test-lang.json
  --frames 60` (SDL dummy drivers) load the packs and run. Confirmed (log lines).

### Name entry

- Grid data: page pointers at 0x2479F8 (0x247A56 hiragana, 0x247B3C katakana,
  0x247C22 ABC); each page string has rows of 17 cells separated by 0B and ends after 4
  rows with 00, and more 4-row blocks follow (0x247A9E, 0x247AE6, ...; pointer tables
  0x247A08-0x247A43). Method: hex dump of 0x0479F8-0x047D20 and the linear listing.
  Confirmed for the bytes; the role of each further block (voiced kana rows, scroll) is
  likely.
- 0x247979 draws the page with draw_text (QWA 0x0103, BC 0x0098, H 68 cells, L 17 per
  row); 0x2508AB selects a cell: offset = B + B/17; cells at offset 0x45 and 0x46 (the
  voicing marks 5D, 5E) replace the previous character with the same cell of the table
  0x247A08 / 0x247A18 if it is not 0x40; other cells store the page byte into 0x6516 at
  the cursor, remember page and cell, redraw the buffer (capacity 10), advance up to the
  limit. 0x25098F deletes. Method: disassembly (`work/data-dasm/linear.txt` lines
  109930-110102). Likely (read, not traced).
- Limits: table 0x2477D1 = 05 0A 04 05 by mode (XIZ+0x52, 0x2477A1). 0x2477D9 copies
  the buffer to 0x42C0, at most 5 bytes, zero-padded, 0x00 at 0x42C5. Method:
  disassembly. Likely; the mode of the deck-name entry (10) is a guess.
- The model's tests (`name_entry_latin`, `name_entry_hangul`): ROM bytes for capitals,
  pack codes for lowercase, length limit, delete; Hangul composition (한글, 값, 갑시, 와),
  syllable 한 stored as A2 7C, delete one jamo, all stored bytes >= 0x20. Confirmed.

### Gates (2026-11-22, tree with the other workers' uncommitted changes)

| Check | Result |
|---|---|
| ctest `work/build-gfx` | 29/29 pass (first run); the text worker's `tools/l10n/tests/test_l10n.cpp` stopped compiling against its own changed API during my later runs (not my files) |
| ctest `work/build-gfx-recomp` | all gfx tests pass; `bot_deck_plan`, `l10n_layout`, `l10n_python` fail (bot and text workers' files, mid-change) |
| `cf2-verify` `story_duel`, 47,400 frames, no overrides | LOCKSTEP OK |
| `cf2-gamecheck --game all --poison`, `story_duel` | same game |
| `cf2-gamecheck --game all --poison`, `reload` (deck_save save) | same game |

### Open issues

1. Name entry screen not replaced (docs/text-graphics.md, Name entry, Status).
2. The highlighted forms of the other 9 buttons need their own samples (like
   `btn.story_lit`): only Story's was captured.
3. 40 ROM-only items have no screen layout; their strips may not be in reading order.
4. One-colour and repeated tiles cannot carry new lettering in native packs; a
   position-aware path (the high-resolution renderer, or a per-map-cell hook) is the way
   out if a language needs it.
5. The 0x090000 animation record format (kinds 2, 5, 6, 7, 16, 18, 22) is decoded only as
   far as the tile pointers.
