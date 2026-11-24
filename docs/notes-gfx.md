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

### Name entry: the screen (names worker, wave 6, 2026-11-22)

Readable routines: `src/game/routines_names.cpp` (group `names`), the pack's screen and
typed names: `src/game/names.*`. Per-routine checks: docs/notes-game.md (names worker).

- **Tasks.** 0x2477FA (created by the story at 0x247697 with mode 0 and by DECK NAME at
  0x24A452 with mode 1) makes three tasks: the grid cursor (code 0x250613, descriptor
  0x247996: 17 columns x 4 rows), the page line cursor (0x250725, descriptor 0x2479A0: 3
  items 6 columns apart) and the editor (0x250850, descriptor by mode from 0x2479AA:
  maximum 5/10/4/5, +0x58 = 0x00 for mode 0, 0xFF otherwise). They report into the name
  entry task's record: +0x55 = 1 (A on the grid) / 2 (B), +0x56 the cell, +0x57/+0x58
  the page line's A and item, +0x54 the page. Method: disassembly
  (`work/names/d_2503.txt`, `d_2479.txt`). Confirmed by the checks.
- **Page line.** Items 0 and 1 are "next page" and "previous page" (0x247931: item 0
  increments the page mod 3, item 1 decrements it): text 19/20/21 shows the target pages'
  names at columns 0 and 6 and おわり at 12. Confirmed (frames, `name_entry_rom`).
- **Voicing.** The tables 0x247A08 voiced and 0x247A18 semi-voiced are 4 pointers
  by page; 0x247A28 lists all 7 grid strings (3 per kana page and ABC) for 0x250A46,
  which finds each character's page (string / 3) and cell offset again when the editor
  opens. The voicing cell does not update the stored page/offset, so ゛ then ゜ on は
  gives ぱ (the base is still は). Confirmed (frames: `name_entry_rom` あ+゛ nothing,
  は→ば→ぱ; `name_entry_deck` か→が, が+゜ nothing).
- **Full name.** When the editor's cursor reaches the maximum the grid cursor jumps to
  おわり (0x25066B-0x250674: editor +0x50 against +0x52). Typing again on the grid (after
  moving up) overwrites the last character (0x250933: L = max - 1). Confirmed (frames).
- **B on an empty name.** Mode 0: nothing. Mode 1 (bit 4 of +0x58): the name entry
  task's +0x37 = 2, which asks 入力をやめますか？ (stop entering?). Confirmed (frames,
  `name_entry_deck` frame 1320).
- **OPTION** moves the cursor to おわり (the prompt says so; `name_entry_deck`). Likely
  the grid task's 0x2008FB/0x200900 checks; not rewritten.
- **Modes 2 and 3** (4 and 5 bytes): no caller of 0x2477FA sets them (two callers, modes
  0 and 1: grep of `lda XIX,0x2477fa` in the linear listing). Guess: unused.

### Name entry: capacity and saves (names worker, wave 6)

- **0x42C0-0x42C7** is the player's name (5 bytes + 00 at 0x42C5, from 0x2477D9), 0x42C6
  (written 0 only by 0x206B24, the default-name copy of 7 bytes) and 0x42C7 (the
  protagonist choice, +0x50 & 1, written at 0x247726). It is followed by the opponent's
  name at 0x42C8 and copied as part of a 0x60-byte record by the save code (0x20A379
  `ldirw` 0x30 words between XIY+0x42C0 and XIX+0x42C0); 0x20ABD1 sums 0x42C0-0x42C7 into
  a checksum record at 0x4300. So the name cannot grow in place. Method: disassembly.
  Likely (not traced).
- The screens that draw the name have fixed areas (the duel plates 5 tiles, the save
  screen 5, dialogue inserts in running text), so a longer name would also need wider
  areas there. Conclusion: the limit stays 5 bytes; documented for pack authors in
  docs/l10n.md (Name entry): 5 Latin/Cyrillic/other one-byte characters, 2 Hangul
  syllables (+1 one-byte character).
- Considered and not done: a pack-side table of short codes for whole names (useless for a
  name the player types freely) and one-byte codes for a pack-chosen set of common Hangul
  syllables (would give 5 syllables from a 90-syllable subset; possible later as a
  `"short"` list in the name_entry object, not built).
- **Tag byte 0x42C6.** With a pack, `names.store_player` writes `Pack::tag` (FNV-1a over
  the alphabet's cells and the name's bytes, 1-255) at 0x42C6. The text renderer draws the
  player's name with the pack's characters only when the tag matches (`names::typed`).
  Confirmed (frames, `work/l10n/shots/wave6/names/save_screen_compat.png`): a pack save
  shows "Ann"/"한별" with its pack and "A" + kana / two kana pairs without it (`--game
  all`); the ROM save (deck_save, "リクトああ") shows kana with either pack.
- Deck names (RAM 0x56BC + 0x80k + 2, 10 bytes, 0x2518A2 / 0x24A5E7) have no spare byte
  found; they are decoded when every byte is defined by the pack (guess at a safe rule:
  a ROM kana name can decode as other letters with a Hangul pack, whose lead bytes
  0x60-0xA5 cover most kana).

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
   Correction (names worker, wave 6): replaced; see "Name entry: the screen" above.
2. The highlighted forms of the other 9 buttons need their own samples (like
   `btn.story_lit`): only Story's was captured.
3. 40 ROM-only items have no screen layout; their strips may not be in reading order.
4. One-colour and repeated tiles cannot carry new lettering in native packs; a
   position-aware path (the high-resolution renderer, or a per-map-cell hook) is the way
   out if a language needs it.
5. The 0x090000 animation record format (kinds 2, 5, 6, 7, 16, 18, 22) is decoded only as
   far as the tile pointers.

### Seen by bot (bot worker, wave 6, 2026-11-22)

Method: `cf2-gfx-scan --scan` over `bot_zett`, `bot_vanguard`, `bot_place8` and `bot_trade`
(each from the copy of its `# save:` file; runner `work/bot6/gfxscan.sh`, samples in
`work/bot6/gfxscan/`, 685 / 1,446 / 758 / 10,910 samples), `tools/gfx/survey.py --scan
work/bot6/gfxscan --out work/bot6/survey4`, then `tools/bot/rom_only_seen.py` (ROM-only items
of `tools/gfx/text_graphics.json` with at least 75% of their tiles on a sample) and
`tools/bot/new_pictures.py` (ranges no earlier survey sample showed, with a contact sheet,
`work/bot6/new4.png`, viewed; the trade machine frames 15,250-16,070 viewed at 3x in
`work/bot6/trade_frames.png`). Frames are 0-based input frames of the script.

ROM-only items now seen (1 of 40):

| Id | Seen | Box (x0, y0, x1, y1) | Layer | Confidence |
|---|---|---|---|---|
| `rom.changer` (CHANGER) | bot_trade 15,250-16,070 (9 samples): the heading of the trade machine screens (rarity prompt RECYCLE, searching, CARD OUT PUT!), 5 of its 6 tiles | 16, 0, 56, 8 | spr | confirmed (viewed) |

`rom.average` matches 3 of its 6 tiles on every duel screen (its last tiles are the start of
`head.card_battle`), so it is not counted. The other 38 ROM-only items were not on any sample
of these runs (link play, credits, status screens, NEW GAME/CONTINUE labels and the rest).

Lettering on the trade machine screens that is not in the inventory (English, all bot_trade;
ROM file offsets, tiles; confirmed by viewing):

| ROM | Tiles | First / largest sample | Box | Layer | Lettering |
|---|---|---|---|---|---|
| 0x0DAB19 | 48 | 15,765 / 15,845 | 0, 32, 88, 48 | p1 | SEARCHING |
| 0x0C6D15 | 20 | 15,845 / 15,960 | 8, 48, 40, 56 | p1 | the dots after SEARCHING |
| 0x0C71AF | 20 | 15,960 | 0, 64, 40, 80 | p1 | CARD |
| 0x0C81E5 | 29 | 15,985 / 16,070 | 0, 80, 72, 96 | p1 | OUT PUT ! |
| 0x0C87CA | 62 | 15,765 | 0, 8, 160, 112 | p2 | the green grid background with VS.NET (twice) |
| 0x0A7418 | 87 | 15,765 | 96, 32, 152, 104 | p1, spr | the machine; its screen shows small lettering |
| 0x0BE9BC, 0x0C4EF7 | 6, 11 | 15,765; 15,960 | 104, 40, 144, 56 | spr | the machine's screen (a label, then COMPLETE at 16,070) |
| 0x0B2654, 0x0B7A55 | 15, 41 | 70,800; 70,775 | 48, 64, 112, 88; 40, 56, 128, 96 | p2 | large VS (white; red banner) of a duel introduction |

Not lettering (viewed): the other new ranges are card art, character portraits and story
backgrounds (some largest crops are white: samples taken during a fade). The RECYCLE label of
the rarity prompt (frame 15,250) did not come out as its own new range (likely part of a range
the earlier survey already had). Picture text on the place-8 background (ヴァンガード sign,
0x108C3A, bot_zett 1,100) is the inventory's `bg.8`.

### Seen by bot (bot worker, wave 7, 2026-11-23)

Method: `cf2-gfx-scan --scan` (the wave-6 binary `work/bot6/gfx_bin/cf2-gfx-scan`) over
`bot_trade7` from a copy of `work/bot/zett1.sav` (600 samples, `work/bot7/gfxscan/`),
`tools/gfx/survey.py --scan work/bot7/gfxscan --out work/bot7/survey` (171 ranges), then
`tools/bot/new_pictures.py` against the wave-6 survey `work/bot6/survey4/ranges.json` (sheet
`work/bot7/new7.png`, viewed) and `tools/bot/rom_only_seen.py`. Frames are 0-based input
frames of `bot_trade7`.

ROM-only items: 1 of 40 seen (`rom.changer`, as in wave 6); no new one.

Picture text not in `tools/gfx/text_graphics.json` (both confirmed by viewing the crops):

| ROM | Tiles | First / largest sample | Box | Layer | Lettering |
|---|---|---|---|---|---|
| 0x0BE0F0 | 16 | 3,980 | 8, 8, 72, 24 | spr | town map place label MUランド (katakana, as `town.place_school` / `town.place_park`) |
| 0x0BEE7C | 22 | 5,025 | 56, 16, 144, 32 | p1 | RARITY C heading of Kido's want list (C page; the inventory has `head.rarity`, RARITY D, at 0x0C5C95) |

| 0x0BE3EA | 16 | bot_opp12 173,920 | 8, 8, 72, 24 | spr | town map place label ヴァンガード (CLUB VANGUARD, katakana) |

The other town place labels are most likely in the same block as these (0x0BDBFA-0x0BE8E2);
only the places the bot stood on were sampled.

`bot_opp12` (same method, 1,478 samples, survey `work/bot7/survey2`, sheet
`work/bot7/new7b.png`, viewed): besides the three above, 0x09F16E, 0x0B0114, 0x0C663E and
0x0C73C4 (8-9 tiles, sprites at 97-146, 16-40, frames 199,760-625,070) are crops of a duel
player plate (HP 2500 / 2700, SP) under a sparkle effect with a few katakana-like strokes; the
plate text itself is the font, so these are likely an effect, not picture text (guess).
0x0C7C7D is a portrait and 0x10B15D-0x10B5CD (frame 27,610) are white crops of a fade.

## 2026-11-23 (wave 7: synthetic picture pack and the done test, donetest worker)

Method and results: `docs/done-test.md`. Exports re-made into `work/done/export`
(`export_text_graphics.py --out`, 151 items, the same samples as before).

### Synthetic pack coverage (tools/gfx/pseudo_pack.py)

- All 55 `ja`/`mixed` items packed by pack.py with no error: 3,762 cells, 2,537 painted
  (274 shared), 79 one-colour, 1,146 not the item's own, 0 whose palette cannot show a
  change; 2,133 tiles replaced. Per item: `work/done/pseudo-pack-report.json`. Confirmed
  (run; plates viewed: `work/done/pack_preview.png`, btn.story, bubble.0, tut.step1, bg.1,
  duel.first_attack, town.place_park, rom.win_lose).
- Seen in game with the pack (viewed): the main menu with every button, the background
  and the help bubble in markers (`work/done/stress/bot-fresh/j_013818.png`), the town map
  status bar and place label (`work/done/stress/bot-zett/j_001080.png`, a frame where the
  label was still loading, see below).
- **Activation lag** (confirmed, runs + viewed): with `min_tiles` = all keys, an item a
  screen loads over several frames shows the original until its last tile is in character
  RAM: the town map place labels (`town.place_school` 8-16 frames per visit, viewed
  bot_zett 1,080: the Japanese label on the left half), `bg.10`/`bg.12` 8-9 frames. The
  done-test pack uses `--min-frac 0.5`: 16 -> 5, 9 -> 0, 8 -> 2 frames on the same bot run
  (first 12,000 frames).
- **rom.win_lose** (ROM-only, "two kanji, win/lose, guess"): its 14-tile run is 勝利 and 大敗
  (or similar; viewed at 6x, `work/done/winlose.png`) followed by 4 tiles of plain
  horizontal line. On every duel introduction 4 cells at x 0, 8, 144, 152, y 64 (plane 2)
  match the run's tiles: they are the line tiles at the ends of the dark band, not the
  kanji (viewed `work/done/crop2.png`, story_duel 7,353: nothing but black there). The item
  is never active (its kanji tiles never load on these screens), so the line tiles keep
  their original form. Not lettering: the inventory range should end before the line
  tiles. Likely.
- **btn.story_lit**: on the main menu with the cursor on Story, the detector matches 10
  plane-1 cells of the Battle button row (x 72-159, y 40-55) against `btn.story_lit` keys.
  The cells show the button's synthetic markers or plain body, no kana (viewed 5x,
  `work/done/lit_zoom.png`), and no painted tile of the pack equals a `btn.story_lit` key
  (checked). The item's keys come from a rectangle of a run-time screen (not a ROM range),
  so they include button-body tiles the Battle button also uses. Not lettering; how the
  same bytes reach the Battle row was not traced. Likely (no Japanese visible: confirmed).
- The highlighted forms of the other 9 buttons are still not in the inventory (open
  issue 2 above); the detector cannot report them either, since it only knows inventory
  tiles and ROM font glyphs. Seen on screen: the highlighted Story button is replaced
  (viewed); highlighted Battle etc. were not reached with the cursor on them in a viewed
  frame.
- **Town map signs not in the inventory** (confirmed, viewed): the town map's own art
  (background 16) carries Japanese lettering, for example yellow katakana on a building at
  the lower left (x 35-60, y 128-136 of story_duel frame 46,178, partly behind the status
  bar; `work/done/sign.png`, the same in the Japanese run `work/done/ja_ref.png`). The
  inventory has only the town map's place-label sprites and its status bar; survey.py worked
  from screen samples of the visible part of a scrolling map, and the map was not read from
  its ROM map as the story backgrounds were. Needed: a `bg`-style export of background 16's
  whole map, viewed for signs, and inventory items for them (gfx owner). The detector cannot
  report these until they are items.
- Detector false positives seen (docs/done-test.md, causes 3, 4, 6): inventory items whose
  key set includes non-lettering tiles (`rom.win_lose`'s line tiles, `btn.story_lit`'s
  button body) and ROM glyph tiles drawn in one colour. Suggested follow-ups: trim
  `rom.win_lose` to its 10 kanji tiles; key `btn.story_lit` by the cells that differ from
  `btn.story`; in cf2-l10n-leftover, skip a cell whose 64 pixels are one colour in the frame.
  Correction (same day): the "one colour" case is not a false positive. cf2-l10n-leftover
  now skips cells that are one colour in the drawn frame, and the ー hits remain: they are
  glyph 0x2D drawn by the deck list as the "no BP" dash of action cards (viewed,
  `work/done/dash2.png`). The first view was of a frame where that cell was plain.

## 2026-11-23 (wave 8: picture inventory gaps, position-keyed overrides, pictures worker)

Inventory now 186 items (151 before; 35 added, 3 changed). Exports: `work/done/export`
(`export_text_graphics.py --out work/done/export`), viewed as contact sheets
`work/pic8/new_items.png`, `work/pic8/trade_items.png`.

### The town map (background 16)

- **Where the "missing" tiles come from** (confirmed). `tools/gfx/town_map.py` over every
  town map sample (`work/gfx/scan`, `work/bot6/gfxscan`, `work/bot7/gfxscan`: 888 samples
  whose plane 2 holds background 16's 281 tiles at character slot 48, provenance on 9 of
  them): the game loads the set at slot 48 and writes the map into the plane-2 VRAM map as
  ROM entry + 48, map column x into VRAM column x mod 32 (best offset (0, 0), 392 of the
  visible cells equal on `glossary_options` 10,080). An entry k >= 281 therefore draws slot
  48 + k, which other blobs fill. The 146 such cells use 82 tile numbers, 337-459:
  - 364-410 (slots 412-458): the blob at **0x0AAA12**, on 7 of the 9 provenance samples
    and on every sample where those cells are visible. It is the same blob as the status
    bar (`town.status_bar`, 0x0AAA12-0x0AAD81): status bar tiles (plane 1) and town map art
    (plane 2) in one blob. This range holds the map's lettering;
  - 337-361 (0x09F0AE or 0x0A5D63), 414-443 (0x0CECE0 or 0x0BC9ED), 449-459 (0x0BCC1D):
    they change with what else is loaded; the cells using them show no lettering on any
    sample (viewed). Likely sprites' or other screens' tiles drawn into map cells the
    status bar covers, or cells at the map's edge.
  The survey's "map as the samples show it" (`work/gfx/town_all/map_game_x3.png`, and the
  second most common form `map_game_alt_x3.png`) and "map as the ROM's entries draw it"
  (`map_x3.png`) were viewed. Rows 28-31 are never visible (under the status bar).
- **Lettering in the map's art** (viewed): a yellow katakana sign ロズワルド on the
  building at the lower left (map cells 4-7, row 20, tiles 397-400 = 0x0AAC22-0x0AAC52;
  this is the sign of docs/done-test.md cause 7) and JOY JOY (cells 17-20, row 25, tiles
  407-408 twice). Nothing else reads as lettering; the structure at cells 1-4, rows 9-10
  is a picture (a ferris wheel or gate; guess), not letters. New items `town.sign_shop`
  (ja) and `town.sign_joyjoy` (en), source `"town"` (a map rectangle, exported from the ROM
  map with tiles 364-410 read from 0x0AAA12).
- `town.status_bar` was keyed from a sample box that included those plane-2 town map
  cells (the shop sign among them, as English); it is now limited to plane 1
  (`"layers": ["p1"]`, 45 editable cells as before on p1, 37 plane-2 cells left out).
- **Place labels**: 13 labels of 16 tiles (8 x 2 sprites, palette 0x14A, like
  `town.place_school`), 0xFE bytes apart from 0x0BDBFA to 0x0BE8E2 (method: the known
  starts 0x0BDBFA, 0x0BE0F0, 0x0BE3EA, 0x0BE7E2 differ by 5, 3 and 4 times 0xFE; the run
  rendered with that step, `work/pic8/lab2.png`, `lab34.png`, viewed: every step starts a
  label). Readings (from the renders): CFスクール, デュエルルーム, VS.Corp., G.O.F.アジト,
  パワードラボ (likely), MUランド, ...教会 (likely), CP号, ヴァンガード, ロストワールド,
  ジョイジョイ, CFスクール屋上, ジョイフル公園. 11 new items (`tiles` source with
  `"palette": "0x14A"`, `"layer": "spr"`, 8 columns): MUランド (0x0BE0F0) and ヴァンガード
  (0x0BE3EA) are the two the bot saw. Each label is 0x100 bytes, so its last two bytes are
  also the next label's first (both are the same frame row; likely).

### Other new items

- **Highlighted buttons** (confirmed, samples found by palette): every scan sample with
  15+ plane-1 cells in game palette 0x257, grouped by the menu background on plane 2 and
  the row (`work/pic8/lit.py`). Rows 24/40/56/72 of the main menu, 24-88 of the battle
  menu and row 24 of the deck-work menu have lit samples. New: `btn.battle_lit`,
  `btn.deck_work_lit`, `btn.save_lit`, `btn.free_battle_lit`, `btn.link_exhibition_lit`,
  `btn.link_deathmatch_lit`, `btn.tutorial_lit`, `btn.glossary_lit`, `btn.card_menu_lit`
  (deck work, row 24: カードメニュー; its plain form was never sampled). Not found lit:
  Give a card, Receive a card (deck work rows 40, 56). Also a missing plain button:
  `btn.link_exhibition` (battle row 40, 0x0C1526-0x0C1686, 通信エキシビジョン).
- `head.rarity_c` (RARITY C, 0x0BEE7C, 22 tiles, `bot_trade7` 5,025; sample copied to
  `work/gfx/scan/bot_trade7/`).
- Trade machine lettering of the wave-6 bot table (English or neutral; samples copied to
  `work/gfx/scan/bot_trade/`): `trade.searching`, `trade.dots`, `trade.card`,
  `trade.out_put`, `trade.grid` (VS.NET), `trade.machine`, `trade.machine_label`,
  `trade.complete` (at 15,960 the blob shows arrows and a small label, not COMPLETE),
  `duel.vs_white`, `duel.vs_banner`.
- `font.dash`: ROM glyph 0x2D in its 12 text colour forms (below).

### Inventory fixes

- `rom.win_lose`: 10 tiles (two labels of 5), the 4 line tiles after them dropped
  (viewed at 6x, `work/pic8/winlose.png`). Confirmed.
- `btn.story_lit` and all other `*_lit` items: position-keyed (below). The Battle-row hits
  of the last done test were plain lit-button tiles the other buttons' lit forms share:
  with the first pack of this wave (cells not yet shared between items) the detector found
  the same tiles at the Story row on the battle and deck-work menus (viewed
  `work/pic8/lit1.png`, `lit2.png`: the cursor's button showed its own markers, its four
  corner tiles plain); fixed by letting several items name one (tile, cell).

### Position-keyed and solo tiles (src/gfx, K2GE hook)

- Design: docs/text-graphics.md, Keying. `PackTile::solo` and `PackTile::cells`;
  `TileOverrides` keeps a (key, plane, cell) table and points `RenderHook::cell_chars[p]`
  at the replacements; `K2GE::draw_plane` draws a cell from `cell_chars` when set (9 lines
  added, 2 changed in `src/ngpc/k2ge.*`). Unavoidable: the character shadow can only give
  one picture per slot, so the same tile cannot differ by position without the renderer
  asking per cell. With no hook or no position-keyed tile, nothing changes (the pointers
  stay null).
- Tests (`cf2-gfx-tests`): `gfx_override` (solo tile replaced while its item is off),
  `gfx_override_cells` (replaced in cell 1 only, not in cell 0 with the same tile; gone
  when the game moves the tile; two items naming one cell: the active one is drawn; bad
  planes/cells refused). Confirmed (pass).
- `cf2-l10n-leftover` follows: its hook forwards `cell_chars`, and keys file lines
  `q KEY ITEM@P:C,...` count a hit only in those cells (`tools/l10n/leftover_keys.py`
  writes them for position-keyed tiles, by the same rule as pack.py, `gfxlib.tile_modes`).
- Pseudo pack (`pseudo_pack.py --min-frac 0.5`): 77 items, 2,476 tiles replaced: 1,267
  solo, 312 position-keyed, 897 hash-only (gated by `min_tiles`). Confirmed (counted in
  `work/done/pseudo-pack/pack.json`).

### The "no BP" dash (ー, glyph 0x2D)

- Code (disassembly, `work/data-dasm/linear.txt`; likely, not traced): 0x252402 builds one
  row of a card list at RAM 0x64D6 and draws it with draw_text 0x205FE2 at tiles 0x1A0 +
  10 * row. For a card number <= 0x140 it writes the card's byte +0x28 then "00" (the BP);
  otherwise three spaces and, at 0x25243E, glyph 0x2D when byte +0x29 is not 0 (else a
  space); then byte +0x29 as two digits, a space, '*' and a one-digit count. 0x252B38 does
  the same dash + number for another list (0x252B56; tiles 0x1A5 + 8 * row). On screen
  (stress story_duel frame 46,178, the deck list, viewed `work/pic8/dash_new.png`) the
  glyph sits in the last cell of the BP column and the byte +0x29 under SP: it is the "no
  BP" dash of action/reaction cards (the done test's reading holds), written only when
  that byte is not 0. Both are ROM routines with no readable version (not in
  `src/game/screens.cpp` / `card_screens.cpp`), so there is no glyph choice in readable code
  to edit.
- Done instead (no code change): the text renderer draws a RAM-built string in the ROM's
  glyphs (a pack has no translation for it), each glyph recoloured to the area's paper and
  ink. `font.dash` lists the 12 colour forms of glyph 0x2D (`"forms": "text"`,
  `gfxlib.text_forms`, the same forms `leftover_keys.py` uses) and marks them solo, so a
  pack replaces the dash wherever the game draws it, in every colour; without a pack the
  ROM glyph stays. Seen: with the pseudo pack the dash cells of the deck list show the
  pack's striped marker (stress story_duel 46,178, `work/pic8/dash_new.png`, viewed), and
  the stress runs that reach the list have 0 ー frames (1,080 / 1,125 / 765 before).
  Confirmed. With a language pack, every string the pack translates is drawn with the
  pack's fonts, never with ROM glyph 0x2D, so only game-built strings (these lists) show it.
  A graphics-only pack (`cf2 --gfx`, no language) with `font.dash` would also replace ー in
  the Japanese text: pack authors should put it only in a language's packs (noted in
  docs/text-graphics.md).
- Which lists: 0x252402 and 0x252B38 are the only two `ld A,0x2d`
  in the list code 0x2522AD-0x253463 (grep of the listing's lines 112,446-114,082:
  confirmed); the album count cell
  (0x252672) and the count cell (0x2522C9) write digits and '/' only (readable code in
  screens.cpp). Likely.

### Town sign and place-label frame (later the same day)

- Seen with the pack: the town sign cells show the pack's markers
  (story_duel sync 46,178, `work/pic8/sign_sd.png`, viewed). The "1 of 4 cells" stray of
  `town.sign_shop` in bot_opp12 / bot_trade / bot_trade7 is at y 120, the map row under the
  status bar's raster split: the detector re-renders with the end-of-frame scroll, so it
  places the row wrongly there; the drawn frame shows a triangle edge, no lettering
  (`work/pic8/sign_stray_r.png`, viewed). Likely a detector artefact; counted as stray.
- Shared label frame: the 13 town map place labels share their frame and fill tiles (all
  keyed in each item). `leftover_keys.py` now marks a key that is an editable cell of 3+
  items `~common` and the report never counts it for an item: the 12-frame
  `town.place_school` "lag" of bot_opp12 (frames 27,076-27,086, viewed
  `work/pic8/opp12_lab.png`) was the English VS.Corp label loading (English, not in the
  pseudo pack) whose frame tiles are also `town.place_school` keys. Pack authors: edit the
  label frame identically in every label, or not at all (the first active item's
  replacement is drawn).

### The 、 hit

- bot_place8 frame 12,557 (sync run, viewed `work/pic8/comma.png`): the "glyph 、" cell is
  an edge cell of the hit-effect sprite (the starburst on the left card of a duel); no comma
  is visible there. A chance equality between an effect tile and one of the recoloured
  forms of glyph 、, not text. Confirmed (viewed); the same kind as the 26-frame hit of the
  last fresh-cart bot run (box [64, 16, 156, 79], duel frames; guess that it is the same
  effect).

### Done test rerun and gates (wave 8)

- Done test on `work/build-pic8-recomp` (built 18:53 with the tree of that time), new
  exports, pseudo pack and keys: 0 Japanese picture frames and 0 loading frames in every
  run; remaining: ROM name grid (rom-grid runs only), typed kana names, 26 frames of the
  effect tile that matches 、. Per-script table: docs/done-test.md (wave 8 rerun).
  Confirmed (reports `work/done/p8-*.txt`).
- Gates (no pack): `cf2-verify` story_duel LOCKSTEP OK, 47,302 frames; `cf2-gamecheck --game
  all --poison` "same game" on story_duel and reload. ctest on `work/build-pic8` and
  `work/build-pic8-recomp`: 45/47, the failures `menu_schema` (layout_schema.json stale) and
  `menu_constraints` are in the layouts worker's files; 47/47 on the 17:15 build.
- Open issue 2 (highlighted forms of the other buttons): 9 of 11 now inventoried; Give a
  card and Receive a card still need a sample with the cursor on them.
- Open issue 4 (one-colour and repeated tiles): repeated tiles on scroll planes can now be
  changed in one place (position-keyed); sprites still cannot.

## 2026-11-23 (wave 10: the last button forms, unreached place labels; bot worker)

### Deck-work buttons with the cursor on them

- New input script `tests/inputs/deck_work_lit.steps` (from the `deck_save` save): DECK
  WORK, then the cursor rests about 200 frames on each button. Samples by `cf2-gfx-scan
  --dump-at 1440,1650,1880 --png-at 1440,1650,1880,2500` (work/build-bot10) into
  `work/gfx/scan/deck_work_lit/`. Frames viewed (`work/bot10/dws_sheet.png`): 1,440 the
  cursor on カードメニュー (help bubble デッキを組んだり...), 1,650 on カードをあげる (bubble
  お友達にカードをあげ ます。6種類まで...), 1,880 on カードをもらう (bubble お友達からカードを
  もらえるの。), 2,500 the main menu. Confirmed.
- Provenance (`work/bot10/prov.py`, gfxlib `provenance` over the sample's plane-1 cells):
  the highlighted Give / Receive buttons (rows 40 and 56, palette 0x257) are tiles made at
  run time (22 cells each, none from a ROM range), like the other `*_lit` items; the plain
  カードメニュー button at row 24 (palette 0x256) is the ROM run 0x0D609D-0x0D61FD (22 tiles,
  0x10 apart, the same 0x160-byte size as `btn.give_card`). Confirmed.
- New items (`tools/gfx/text_graphics.json`, 186 -> 189): `btn.give_card_lit` (rect 72, 40,
  88 x 16, p1; `deck_work_lit` 1,650), `btn.receive_card_lit` (72, 56; 1,880) and
  `btn.card_menu` (the plain form, ROM 0x0D609D-0x0D61FD; 1,650), which closes "its plain
  form was never sampled" of `btn.card_menu_lit`. Exported with
  `export_text_graphics.py --out work/bot10/export_all` (all 189 items, no error) and viewed
  at 4x (`work/bot10/new_items.png`: カードメニュー plain, カードをあげる and カードをもらう lit).
  `docs/text-graphics.md` regenerated (`inventory_md.py --export work/bot10/export_all`;
  only the three rows and the counts changed). All 12 menu buttons now have both forms.

### デュエルルーム, G.O.F.アジト, CP号 (the three labels never shown)

- The town map's place table (pointer at 0x287104, one list per map number - 0x10, read
  by 0x20BD73) has one real list, map 0x10, with ten places: 9, 14, 11, 5, 7, 6, 0, 10,
  12, 8 (`work/bot10/places_all.py`; the entry for map 0x11 is other data, the next
  pointer is not a ROM address). Every bot run of this wave (15 runs, up to opponent 18)
  opened those ten and no other. The 13 place-label sprites (wave 8) are three more than
  the ten places, and the ten places show the other ten labels; so デュエルルーム,
  G.O.F.アジト and CP号 have no town place to stand on and are most likely never drawn on
  the town map (CP号 appears as a story scene, the ship, bot_opp12 633,000, not as a map
  place). Method: ROM table, run logs. Likely (the label-for-place lookup itself was not
  traced).
