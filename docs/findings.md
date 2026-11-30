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
- Disassembly pipeline works on Ghidra 12.1.4 (setup in `docs/environment.md`, evidence in
  `docs/notes-disassembly.md`). 3,595 functions in `config/functions.txt`, mostly found by
  seeding task "continuation" pointers (`lda XIX,<addr>; ld (XIZ),XIX`). Code is
  0x200000-0x25FFFF plus an island near 0x26E8xx; 0x270000 up is data. Main loop
  0x2000FB-0x200156; VBlank alternates 0x2003B7/0x2003F0, so logic likely runs at 30 Hz.
  String lookup is 0x2067FF (id in WA -> pointer in XDE from the table at 0x2E0000). BIOS calls
  use `swi 1` or the wrapper at 0x25663E with the number in RW3. Two processor-module bugs
  fixed (`jr T` treated as conditional; `ldx` length 3 instead of 6). Method: Ghidra headless +
  `tools/ghidra/*`, cross-checked against ngdis (lengths agree on all but 3 of 90,852
  instruction starts). Confidence: confirmed for the cross-checked decoding; function list is
  static only and not yet checked against runtime coverage.
- The NGPC machine model (MAME TLCS-900/H + TMP95C061 + T6W28, superzazu Z80, our own K2GE,
  flash and HLE BIOS) boots the game to its title screen. Frames 1-860 match Mednafen 1.32.1
  pixel for pixel (offset by Mednafen's 2 startup frames); the title jingle matches in timing
  and pitch. Pressing A reaches NEW GAME and the story intro. Method: `build/ngpc-run` vs a
  local Mednafen build, `work/tools/cmp_frames.py` and `cmp_audio.py`. Confidence: confirmed
  for the attract/title path; menus beyond the intro are not yet compared. Details in
  `docs/notes-machine.md`.
- The game reads the joypad from RAM 0x6F82 (filled by the BIOS each VBlank), not port 0xB0,
  and it needs 0x6C58 = 3 (16 Mbit flash); with 1 its save code erases its own code at
  0x220000/0x230000. Method: ROM references + runs with each value. Confidence: confirmed.
- Card palettes found: card n uses the 12 four-colour palettes at ROM `0x073200 + 0x60*n`
  (6 front layer, 6 back layer); palette p is 8 bytes at `0x070000 + 8p`. Each card picture is
  ONE 72x64 picture drawn as two overlaid layers (planes 1 and 2), not two pictures. Action
  cards are 321-384 (A001-A064), reaction cards 385-424 (R001-R040), fixed by card number
  (code at 0x20489B, 0x20A576). 0x090000 is a directory of 93 graphics objects; 0x104000 is
  17 story backgrounds. Method: RAM dumps and traces from `ngpc-run` during a duel,
  `tools/extract/{tiles,screens}.py`, exports compared pixel for pixel with emulator frames.
  Confidence: confirmed (details and remaining guesses in `docs/notes-data.md`).
- Static recompiler works (`docs/notes-recomp.md`): 3,821 routines to ~28 MB of C++ generated at
  build time from the user's ROM. `cf2-verify` shows recompiled == interpreter after every
  frame for 47,300 frames of `tests/inputs/story_duel.txt` (story, first duel, town map) with
  99.6% of instructions native. Method: own rebuild in work/build-check, 2026-11-21.
  Confidence: confirmed on macOS arm64; x86-64 and Windows paths untested.
- Runtime coverage over the three scripts in `tests/inputs/` reaches 1,294 of 3,589 known
  functions (36%); 345 entry points Ghidra missed are in `config/runtime_functions.txt`
  (mostly task continuations run by the task walker at 0x200180). Method: `ngpc-run
  --coverage` + `tools/coverage_diff.py`. Confidence: confirmed.
- Story music was missing: CF2 changes T23MOD (0x28) with read-modify-write, and MAME's core
  reads it as 0, which stopped timer 3 and the Z80. T01MOD/T23MOD now read back what was
  written. Method: interrupt/PSG-write counts before and after (117 -> 9,977 Z80 IRQs in 2,400
  frames). Confidence: confirmed.
- Against Mednafen with input keyed to the game's frame counter and the six raster/RTC
  random-seed reads pinned, work RAM matches on 51,028 of 51,032 ticks of `deck_save` and the
  saved flash matches byte for byte. Unpinned, runs diverge because the seed comes from the
  raster position register 0x8008 (coarse in our model, counts the other way in Mednafen), and
  Mednafen drops 69 frames vs our 9. Open: ~0.64 lost timer-2 interrupts per frame, dialogue
  gradient 2 lines early. Method: patched local Mednafen build. Confidence: confirmed
  (details in `docs/notes-coverage.md`).
- Timing (`docs/notes-machine.md`): timer 2 ran 0.5% slow because MAME's core does not clock
  the timers during micro-DMA transfers (8 states each, ~76 per frame here); fixed. 0x8008 now
  counts up per instruction, (states since line start)/4, by a 2:1/3:0 vote of MAME, ares and
  Mednafen. The dialogue gradient difference comes from Mednafen starting micro-DMA only on a
  new request; kept MAME/ares behaviour (2:1), pinned by a unit test. Method: counters,
  pinned Mednafen comparison, source reading. Confidence: confirmed for the timer fix; the
  gradient rule is unknown on hardware.
- Platforms (`docs/notes-platforms.md`, `docs/building.md`): lockstep passes on macOS arm64
  and x86-64 (Rosetta), Linux arm64 and x86-64 (Docker, x86-64 via Rosetta) with GCC 13/15
  and clang 18, and Windows x86-64 (mingw-w64, run under Wine); all run the same instruction
  counts and generate byte-identical C++. Compilers without musttail use a trampoline.
  MSVC, real Windows and real x86-64 hardware are untested. Confidence: confirmed as stated.
  - Update (2026-11-24): real Windows x86-64 with the ROM, MSYS2 GCC 16.2: LOCKSTEP OK on
    `story_duel` and `deck_save`, 72/72 tests. Confidence: confirmed.
  - Update (2026-11-30): CI runs and passes all six jobs (`.github/workflows/build.yml`)
    on native x86-64 and arm64 runners, without the ROM: Linux GCC and clang 18, Linux
    arm64, Windows MSVC 2022 and mingw-w64 (Wine), macOS arm64; `recomp_synth` lockstep
    with each. Still untested: MSVC with the ROM. Method: GitHub Actions. Confidence:
    confirmed (`docs/notes-platforms.md`).
- First readable game code (`docs/notes-game.md`, `src/game/`): string lookup 0x2067FF, text
  renderer 0x205FE2 with all control/insert codes, glyph drawer 0x2459CC, name and card-name
  drawers, and the card record accessors, 16 routines in all, behind an override mechanism
  (`CF2_GAME=all`). Every captured entry matches the ROM routine (`cf2-fntest`), plus
  synthetic cases for every text id, card and glyph; with all overrides installed and unused
  registers poisoned, all nine scripts play the same game tick by tick (`cf2-gamecheck`).
  Re-checked by the parent on story_duel, reload and tutorial. Confidence: confirmed.
  Formats corrections: code `19` is a 24-bit number in two arguments; the renderer entry is
  0x205FE2, not 0x205FF1.
- Coverage over nine scripts: 1,537 of 3,589 known functions (42.8%); 475 runtime entries in
  `config/runtime_functions.txt`. A won duel needs pinned random reads
  (`free_battle_win`). Shop and trade machine are not reachable this early in the story;
  story duel 2 is lost by the generic turn cycle, which blocks further story progress.

## 2026-11-22

- Translation groundwork (`docs/l10n.md`, `docs/notes-l10n.md`): `tools/l10n/export.py` exports
  all 3,881 strings (80,805 glyphs) with control codes as tags, each re-encoding byte-identical
  to the ROM; language files are flat UTF-8 JSON checked by `tools/l10n/check.py`;
  `cf2 --lang` loads them into an overlay chip at 0x800000 the ROM's own dialogue code reads.
  Font CF2 Mono 8 (from GalmuriMono7, OFL, renamed): half-width Latin, 7x7 Hangul. Confirmed on
  screen for dialogue, prompts, speaker labels and card names; name entry and RAM-built strings
  not covered. Limit: 1,280 distinct tiles per language.
- Readable dialogue system (`docs/notes-game.md`): 38 more routines (dialogue box task steps,
  window setup, display queue, task walker 0x200158, card list cells), 54 in all. With every
  override on and registers poisoned, all nine scripts play the same game; 0x4080-0x4083 is
  reported but not failed (the ROM stores a leftover XDE into that slot's resume address and
  overwrites it before use). Re-checked by the parent on story_duel and deck_save.
  Confidence: confirmed, with that exclusion; dialogue steps do not yet reproduce the ROM's
  leftover register values.
- Duel bot (`docs/notes-duel.md`, `src/bot/`, `ngpc-run --bot story`): reads duel state from
  RAM (layout in `docs/formats.md`, 'Duel state (RAM)') and drives menus by the game's cursor
  variables. From a fresh cart it wins duel 1, story duel 2 (9 of 16 deals from the deck_save
  save), Kido, and makes a card shop exchange (ししおう, frame ~92,500, `tests/inputs/bot_shop.txt`;
  parent replayed it and saw the card screen). It then loses to Asou every time with the
  starter deck, so the trade machine was not reached. The recompiler stays in lockstep for
  100,000 frames of `bot_shop`. Confidence: confirmed.
- Wave 5 (translatability, 2026-11-22). Parent re-check: ctest 34/34 (with and without ROM),
  LOCKSTEP OK story_duel 47,400 frames, and with every readable routine on and registers
  poisoned, no language pack: story_duel 47,353 ticks / reload 3,259 / bot_vanguard 94,055
  ticks all 0 differing, with NO excluded bytes (the 0x4080 exclusion is gone).
  - Text engine (`docs/l10n.md`, `docs/notes-l10n.md`): glyph runs drawn straight into the
    caller's tile area, so no distinct-character limit; audit of 27 runs (9 scripts x
    Japanese / same-width / stress pseudo-locale) found 0 writes outside a text area. Fonts,
    fallback chains, proportional widths and number format come from the pack; word / CJK
    line breaking shared by C++ and Python. Opponent name and deck label translated at draw
    time. Out of scope: shaping and right-to-left scripts.
  - Text drawn as pictures (`docs/text-graphics.md`, `docs/notes-gfx.md`): 151 items
    (43 Japanese, 84 English, 12 both, 12 neutral). Override packs keyed by a hash of the
    original tile, applied only in the picture (`src/gfx/`, K2GE render hook); a test pack
    replaces 7 items. Name entry model done (`src/game/name_entry.*`), not yet wired to the
    screen.
  - Readable screens (`docs/notes-game.md`): the leftover-register readers were found (XDE
    at 0x20270D, QL at 0x239FC6, both ROM bugs), so dialogue steps now leave the ROM's exact
    registers. Layout table `src/game/layout.*` (prompt label columns, card list and album
    columns); deck list page 0x251E76 and album page 0x25253F rewritten.
  - Bot (`docs/notes-duel.md`): after card collection and deck rebuilding it beats the
    rooftop trio (frame 564,991 of `bot_grind`), reaches and uses the trade machine, and
    gets to place 14 (MUランド), where it loses to opponent 21 (ゼット, 3000 HP). Seven chained
    `tests/inputs/bot_*.txt` scripts. Measured string room: 1,525 strings (was 350 at the
    start of wave 4); 347 still never drawn (321 support hints, 24 debug labels, 2 prompt
    labels).
- Wave 6 (closing translatability gaps, 2026-11-22). Parent re-check: ctest 46/46 with and
  without ROM; LOCKSTEP OK story_duel 47,400 frames; with every readable routine on, poisoned,
  no pack, no exclusions: story_duel 47,353 ticks and reload 3,259 ticks, 0 differing.
  - Menus (`docs/l10n.md` Layout): a pack's `"layout"` is loaded and validated by check.py
    from one schema (`tools/l10n/layout_schema.json`, generated from the C++). Menu records
    can be laid out per menu (`menu.<id>`) or automatically (`menu.auto`); the renderer and
    cursor were already readable, so a laid-out menu is a record with new numbers in the
    overlay. Stress pseudo-locale: no overlaps on glossary, option, battle and place menus;
    `cf2-menu-walk` reached 123/123 items. Main menu is pictures, not text.
  - Name entry (`docs/notes-gfx.md`): readable screen routines (select 0x2508AB, page
    0x247931, place, length, default, store), pack grids incl. Hangul jamo composition,
    typed names decoded wherever drawn. Player name stays 5 bytes (saved, checksummed at
    0x20ABD1). Saves load both ways; a tag byte at 0x42C6 marks pack-typed names.
  - Card screens (`docs/notes-game.md`): count cells, count mode, sorting (7 modes), paging,
    tabs, duel hand list 0x2195C9 and card viewer pages rewritten; names up to 16 tiles in
    the deck list and album. No sort mode uses names, so translation cannot change order.
    Still fixed: card data panel name, hand list box (8 tiles), button bar, list top row.
  - Bot (`docs/notes-duel.md`): ゼット beaten (`bot_zett`), then opponent 12 at place 9 lost
    ~74 of 74. Support hints are shown in the club room only when story flag 100 is set
    (menu 5035), which no run reached. The debug menu (24 labels) is very likely
    unreachable by input. Measured string room 1,539; never drawn still 347.

## 2026-11-23

- Wave 7 (phase 6a finish). Parent re-check: ctest 46/46 with and without ROM; LOCKSTEP OK
  story_duel 47,400 frames; with every readable routine on, poisoned, no pack: story_duel
  47,353 ticks, reload 3,259, cards_screens 7,429, 0 differing.
  - `cf2-gamecheck` on the first 20,000 frames of `bot_trade` (from `place8b_1.sav`) reports
    1 differing tick (19,327: RAM 0x6F82, the BIOS joypad copy). It appears with all routines,
    with only the text routines, and with only an unreached routine (`card.rarity`), so it is
    not from the readable code. The script releases "up" at frame 19,343, between tick
    19,327's release and its idle VBlank; B is fed the pad by tick, so its raw pad copy can
    lag A's by a frame. No other byte differs then or later. Method: three gamecheck runs and
    the script lines. Confidence: likely (tool artifact; the tool could skip 0x6F82-0x6F83).
  - Layouts (`docs/notes-game.md`, `docs/l10n.md`): the shop / trade machine list 0x252C64
    is readable with fields `card_shop.*` (names up to 12 tiles); cursor set-up 0x250343 is
    readable and the deck button bar cursor is a layout field. Still ROM-fixed: card data
    panel name (0x24256B), hand list box, card list top row, glossary/41/44 cursor columns,
    generic cursor movement (name grid 4x17), shop cursor arrow column.
  - Done test (`docs/done-test.md`): synthetic picture pack over all 55 Japanese/mixed items,
    leftover-Japanese detector `cf2-l10n-leftover` (tile hashes of the ROM font's kana/kanji
    and picture items, on the rendered frame). No pack text was left Japanese in 24 sync,
    15 stress and 2 bot runs. Remaining Japanese: town map signs not in the inventory
    (background 16 never surveyed), the ROM glyph ー drawn by the deck list itself, kana names
    from old saves (by design), 2-9 frames of pictures while they load, unreached screens.
  - Bot (`docs/notes-duel.md`, `docs/formats.md`): trade machine recipes are three hardcoded
    one-time checks at 0x210684; random outputs come from per-save card pools in RAM.
    Opponent 12 beaten (`bot_opp12`, frame 632,486; about 1 in 20 tries); next wall is
    opponent 16 (ロボマント). Support hints need flag 100, set in Zett's club-room talk, which
    runs only with flag 55, most likely post-ending. Measured string room 1,764 (was 1,540).
    `cf2-verify --save` added; `bot_opp12` in lockstep for 724,000 frames.
- Wave 8 (phase 6a finish). Parent re-check: ctest 47/47 with and without ROM (after
  regenerating `tools/l10n/layout_schema.json`); LOCKSTEP OK story_duel 47,400 frames; with
  every readable routine on, poisoned, no pack: story_duel 47,353 ticks, reload 3,259,
  cards_screens 7,429, card_gift 5,241, glossary_options 10,286, name_entry_cursor 2,303,
  0 differing. Layouts worker's runs: bot_opp12 724,028 ticks same game; bot_trade 680,988
  ticks with 8 differing, all RAM 0x6F82 only (the joypad-copy artifact noted for wave 7).
  - Pictures (`docs/text-graphics.md`, `docs/notes-gfx.md`): inventory 151 -> 186 items
    (13 town place labels at 0x0BDBFA + 0xFE*n, town signs, 9 highlighted buttons, trade
    machine lettering, RARITY C, the ー dash glyph). Background 16's extra tiles are slot
    48+k; tiles 364-410 come from 0x0AAA12. Overrides gained position keys (`cells`, via a
    per-cell hook in `src/ngpc/k2ge.*`) and `solo` tiles (unique in the ROM's graphics,
    replaced from the frame they load: loading lag 0 frames). The ー dash is drawn by ROM
    0x252402 / 0x252B38 and is replaced as a solo glyph.
  - Layouts (`docs/notes-game.md`, `docs/l10n.md`): grid cursor movement readable
    (0x25100B and helpers, 0x250636 name grid); name grid rows up to 19 cells; glossary and
    text 41/44 columns are layout fields moving text and cursor together; duel hand list
    names can wrap to 2 rows; `card_list.cursor.x` moves the list arrow on every card list
    (descriptor 0x249B8F, correcting wave 7); gift list 0x2526F3 readable. Still fixed: card
    data panel name, deck list top row (no free cells), unreached pages 0x252856 / 0x252B85
    / 0x252F27.
  - Done test (`docs/done-test.md`): 0 Japanese frames in every sync and stress run except
    the ROM name grid (only when a pack has no grid) and 26 frames of a duel effect tile that
    equals a recoloured 、 (not text, viewed). Phase 6a recorded as done in `docs/plan.md`.
- Wave 9 (phase 7, upscaling; `docs/upscale.md`, `docs/notes-hires.md`). Parent re-check:
  ctest 62/62 with and without ROM; LOCKSTEP OK story_duel 47,400 frames; gamecheck all
  routines poisoned, no pack: story_duel 47,353 ticks, reload 3,259, 0 differing. Exactness
  (`cf2-hires-check --check cycle`, scales 1-8, nearest, no art): story_duel and deck_save
  1,200 frames each, 0 pixels differ; with the pipeline's nearest4 pack (`--check-art`) 0
  differ. The state hash is the same with no line record, with checks and with the xbr4
  pack (3bc6d360b5829766). Render time at x4 with the xbr4 pack 0.553 ms/frame mean.
  - Renderer (`src/hires/`): per-line K2GE record (palette changes mid-frame on 68% of
    frames, scroll on 38%, character RAM on 0.96%), full layer/priority/window/sprite
    composition, filters nearest and epx (our own Scale2x/3x), pack format cf2-gfx/2
    (indexed PGM art, optional RGB detail by palette). Worker's run over all 28 scripts:
    3,266,078 frames, 0 differ.
  - Pipeline (`tools/hires/`): 673 pictures exported (424 cards, 17 backgrounds, portraits,
    faces, 186 inventory items), built-in or user-supplied upscaler, per-tile quantisation
    back to the 4 live colours (99.98% exact for scalex, 93.2% for ffmpeg xbr), pack
    checker. 2,502 loose tiles (frames, text box, effects) get no art and use the filter.
  - Hi-res text (`src/hires/text*`, `third_party/cf2hi16/`, from Galmuri11, OFL): pack text
    drawn from a 16 px font at the native layout's positions, from draw records the text
    engine keeps; records never change the game (per-frame hashes equal with and without).
  - Gap: `cf2` wires both hi-res art packs and the text layer; `cf2-hires-check` loads
    packs but not the text layer, so headless shots of both together need `cf2` or a
    small change to the check tool.
- Wave 10 (polish). Parent re-check: ctest 72/72 with and without ROM; LOCKSTEP OK
  story_duel 47,400 frames; gamecheck all routines poisoned, no pack: story_duel 47,353,
  reload 3,259 ticks, 0 differing; hi-res exactness (scales 1-8, nearest) story_duel and
  deck_save 0 pixels differ, nearest4 pack 0 differ; state hash unchanged.
  - App (`docs/playing.md`, `src/apps/cf2/`): settings file, in-game menu, remappable keys
    and gamepads, crash-safe per-ROM saves (temp + rename + .bak), 59.95 Hz clock with
    audio rate control, install target. Worker ran ctest, lockstep, hi-res exactness and a
    cf2 save byte-identical to the interpreter's on macOS arm64, Linux arm64 and x86-64
    (Docker, x86-64 via Rosetta) and Windows x86-64 (mingw + Wine). The gamecheck joypad
    copy (0x6F82) now gets A's pad at every matching VBlank, so the artifact is gone.
  - Hi-res: PNG art (stb_image, public domain/MIT), packs 3.7-19 MB (were 18-262 MB);
    every tile seen on screen has art (16,077 of 16,077); shared keys get one merged art
    (fixes the specks); optional cross-layer edge pass (`--edges`, wired into `cf2` by the
    parent); name entry grid in the hi-res text layer; symmetric EPX at x5/x7.
  - Bot (`docs/notes-duel.md`): opponent 16 won 11 of 33, then 20, then 17 (2 of 18), the
    last story duel: the ending ran (`bot_opp17`, frame 566,482; flags 55 and 220-238 set).
    Post-ending: G.レディ (opponent 18, `bot_opp18`), support hint menu reached
    (`bot_hints`, 27 SNK hints drawn). Measured string room 1,764 -> 2,033; never drawn
    345 -> 24 (only the debug labels). Coverage 58.8% of known functions. `bot_opp17`
    LOCKSTEP OK for 575,700 frames from `opp12_1.sav`. The worker ran out of turns before
    its report; its notes were complete and the parent re-checked the tree.
