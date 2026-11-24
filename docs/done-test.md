# Phase 6a done test: a pseudo language pack, checked screen by screen

Phase 6a is done when "a test language pack with long strings and a non-Latin script plays
end to end with nothing left in Japanese" (docs/plan.md). This page is the method, the
tools, the result of the run of 2026-11-23 and what is still Japanese, with its cause.
Evidence log: docs/notes-l10n.md and docs/notes-gfx.md (2026-11-23, done test). Every
claim says how it was found and a confidence: **confirmed** (run or viewed), **likely**
(follows from code or data, not separately tested), **guess**.

Nothing here is a translation. The test pack's text is made up by `tools/l10n/pseudo.py`
and its pictures are our own pixel lettering; the fan English patch is not used.

## The test pack

One language file with every part a pack can have (`tools/l10n/done_pack.py`):

| Part | What | Made by |
|---|---|---|
| text | every exported string (3,340 non-empty of 3,881 keys) as made-up Latin with accents and Hangul words: **stress** ~40% wider than the Japanese, numbers in the pack's digits with "," groups; **sync** exactly as wide as the Japanese (the frame-keyed scripts stay in step) | `tools/l10n/pseudo.py` |
| layout | `"menu.auto": 1`; stress also widens the card fields (`card_list.name.tiles` 10, `card_list.count.x` 15, `card_album.name.tiles` 9, `card_view.ability.tiles` 11) | `done_pack.py` |
| name entry | the Latin grid of `lang/names-latin.json` (our own sample) | `done_pack.py` |
| pictures | `"graphics"`: the synthetic picture pack below | `tools/gfx/pseudo_pack.py` |

Files (all in `work/`, git-ignored, because they are made from the game's text and art):
`work/l10n/done-stress.json`, `work/l10n/done-sync.json`, `work/done/pseudo-pack/`.
`tools/l10n/check.py` accepts both packs' layout; the sync pack checks with 0 errors and 7
warnings, the stress pack with 563 errors (names, labels and card texts the game will cut,
as intended for a stress test).

### Synthetic picture pack (tools/gfx/pseudo_pack.py)

Covers **all 77 Japanese or mixed items** of `tools/gfx/text_graphics.json` (63 `ja`, 14
`mixed`; 186 items in all since wave 8, docs/text-graphics.md). In each item every
editable cell is repainted, in the cell's own four colours: diagonal stripes in the two
colours nearest in brightness and the item id ("BTN.STORY") in our own 3x5 pixel font in
the third. No pixel of an original tile is kept in a painted cell, so no original lettering
can stay visible there. A tile used by several cells of the item is painted once and copied
(pack.py refuses different edits of one tile). pack.py builds and checks the pack: 77
items, 2,476 tiles replaced, no errors; 1,267 of the tiles are **solo** (replaced as soon as
they are loaded) and 312 **position-keyed** (replaced only in the item's own map cells: the
highlighted buttons, and tiles also shown outside the item), docs/text-graphics.md, Keying.

| Cells of the 77 items | Count | Covered? |
|---|---|---|
| painted | 2,906 | yes (281 of them "shared": the tile also shows outside the item on its sample screen; position-keyed where the cell's map cell is known, else the marker shows there too while the item is active) |
| one colour all over | 79 | cannot carry ink (an all-white bubble inside, a blank); not lettering |
| not the item's own (other art inside the item's box) | 1,169 | left alone (not part of the item) |
| palette cannot show a change | 0 | |

Layout unknown: 1 item, `rom.win_lose` (a ROM-only tile run: its tiles are replaced by
key, but the marker is a pattern, not readable text, since the order on screen is unknown).
Not in the inventory: the highlighted forms of Give a card and Receive a card (no sample
with the cursor on them) and the plain form of the deck-work Card menu button.

`min_tiles`: a hash-keyed tile is replaced only while `min_tiles` of its item's keys are in
character RAM (pack.py's default: all). The first run (wave 7) showed screens that load an
item over several frames (the town map place labels, background labels) drawing the
original for 5-16 frames before the last tile arrives; `--min-frac 0.5` cut that to 0-5.
Wave 8 makes every tile whose bytes occur once in the ROM's graphics solo, which covers
all lettering tiles of the place labels and backgrounds: **0 frames** of a loading picture
in every run below (was `town.place_school` 5-9 frames per visit, `bg.10` 2). The pack
still uses `--min-frac 0.5` for its hash-keyed tiles. Confirmed (detector, all runs).

## The detector (cf2-l10n-leftover)

`tools/l10n/leftover/main.cpp`, built with `CF2_ROM` (`cmake --build work/build-pic8-recomp
--target cf2-l10n-leftover`). It runs the recompiled game like `cf2-l10n-shot` (with
`--lang`, the readable routines, the pack's `"graphics"`), and on every checked frame:

1. Takes the 512 character tiles **as the K2GE draws them**: through the render hook, so a
   tile the override pack replaces is seen replaced (its own hook wraps `TileOverrides`,
   and forwards its per-cell tiles, `RenderHook::cell_chars`).
2. Hashes each tile (FNV-1a 64, the pack key) and looks it up in a key list
   (`tools/l10n/leftover_keys.py`, `work/done/keys.txt`):
   - 475 ROM font glyphs whose character is kana, kanji or Japanese punctuation
     (config/charmap.tbl), each in every colour form the text renderer can give it (as is,
     and `recolour_row` for paper/ink 0-3): 5,652 keys;
   - the 1,810 editable cells of the 77 Japanese/mixed picture items (from their export
     templates; cells shared outside the item are marked `~shared`; a tile that is an
     editable cell of 3 or more items, such as the frame all 13 town map place labels
     share, is marked `~common` and never counted for an item; a position-keyed tile is a
     `q` line and counts only in its own map cells, as the pack replaces it only there).
3. Finds the map cells (both planes, scrolled) and sprites that use a matching slot, then
   renders the frame twice, as it is and with those slots blanked. A cell counts only where
   the two pictures differ, so the window, scroll, priorities and covering layers are the
   renderer's own decision, not a guess; and not where the drawn frame's cell is one colour
   (added after the runs below; a re-run of story_duel and name_entry_hangul with it gives
   the same groups, 1-26 frames fewer).
4. Merges frames with the same hits into segments and writes `leftover.json` and a PNG for
   the first frame of each new kind of segment (left: the frame; right: the same with hit
   cells outlined, red = text glyph, yellow = picture tile).

It also turns on the text audit (`l10n::Audit`) and lists every source the renderer drew
in the ROM's own glyphs while the pack was active (`rom_text`), with the first frame.

`tools/l10n/leftover_report.py` groups the hits by source:

- **text**: a run of glyph cells (same layer and row) read back as characters and found in
  the exported text (`work/l10n/ja.json`), preferring the sources in `rom_text`; a run that
  is a RAM source's text (the typed name in the save) is a **RAM string**;
- **unknown**: glyphs found in no exported string;
- **picture**: an item's original tiles, when at least max(3, 25%) of its editable cells
  show *in the item's own arrangement* (one placement of its exported layout);
- **stray**: fewer, or scattered: tiles the item shares with other art (a portrait, a
  sky tile, a button body); listed, not counted.

Check of the detector itself: on the Japanese game (`--game all`, no pack) it marks the
dialogue lines (found as text 3600 and the rest), speaker labels, the name entry grid
(code.247A56 and the grid rows), the yes/no prompt, the title logo and the place labels:
story_duel frames 0-3,000, 2,820 frames with Japanese, every text group named (some as
"unknown" where a line holds an insert). Confirmed (`work/done/t_ja`, report viewed; PNG
`work/done/t_ja/j_000008.png` viewed).

## Runs

```
cmake -S . -B work/build-done-recomp -DCF2_ROM=work/cf2.ngc && cmake --build work/build-done-recomp
tools/gfx/export_text_graphics.py --out work/done/export
tools/gfx/pseudo_pack.py --min-frac 0.5
tools/l10n/pseudo.py --out work/done/pseudo.json && tools/l10n/pseudo.py --sync --out work/done/pseudo-sync.json
tools/l10n/done_pack.py --text work/done/pseudo.json && tools/l10n/done_pack.py --mode sync --text work/done/pseudo-sync.json
tools/l10n/leftover_keys.py
tools/l10n/done_pack.py --mode sync --text work/done/pseudo-sync.json --no-names --out work/l10n/done-sync-rom-names.json
OUT=work/done/final-sync tools/l10n/done_test.sh sync          # every tests/inputs script
SYNC_PACK=work/l10n/done-sync-rom-names.json OUT=work/done/final-sync2 tools/l10n/done_test.sh sync story_duel deck_save capcom_duel bot_shop bot_rooftop
OUT=work/done/final-stress tools/l10n/done_test.sh stress story_duel deck_save ...
OUT=work/done/final-stress tools/l10n/done_bot.sh stress fresh 120000 story:deck=1,save=1,grind=3,freeup=1,seed=7
tools/l10n/leftover_report.py work/done/final-sync --out work/done/final-sync.txt
```

Wave 8 rerun: the same with `BUILD=work/build-pic8-recomp` and `OUT=work/done/p8-sync`,
`p8-sync2` (rom-grid: story_duel deck_save capcom_duel bot_shop bot_rooftop bot_fresh_grind
bot_story), `p8-stress` (the 15 scripted runs and two bots: `done_bot.sh stress fresh 120000
story:deck=1,save=1,grind=3,freeup=1,seed=7` and `done_bot.sh stress zett 45000
story:grind=8,save=1,deck=1,seed=61 SAVE` from the place-14 save); the runner with the gates
is `work/pic8/run_done.sh` (one-off).

Which pack each script runs under:

- **sync** (same-width text): every `tests/inputs` script, including the bot recordings
  (they are frame-keyed pads too). Saves as `tests/inputs/README.md` says (a copy each).
  Scripts that start on a fresh cart and pass the name entry need the sync pack *without*
  `"name_entry"` (`done_pack.py --mode sync --no-names --out
  work/l10n/done-sync-rom-names.json`, `SYNC_PACK=` for done_test.sh): the pack's grid
  types other characters for the same presses and the run leaves the Japanese timing there.
- **stress** (wider text): the scripted runs drift (the typewriter reveal and the pages
  change), so a stress run is valid only up to the first place where the script's presses
  stop matching the screen. Result per script below.
- **bot** (state-driven, stress text): `ngpc-run --bot`'s story bot (src/bot) on the
  recompiled game. The bot reads RAM, but it names texts by their ROM address
  (`TextIndex::id_at` on RAM 0x4110 and the menu record 0x4174); with a pack those
  pointers point into the overlay at 0x800000, which the bot would read as "no text". The
  detector therefore shows the bot the ROM address of the string the overlay pointer is
  in (`BotView`, an exact offset for menu records, a scaled one inside other strings).
  Confirmed: with that the bot plays duels under the stress pack (bot log). src/bot should
  do the same itself (open issue).

## Result (2026-11-23, wave 8 rerun)

Build: `work/build-pic8-recomp` and `work/build-pic8`, rebuilt 18:53 with the tree of that
time (this worker's files plus the layouts worker's uncommitted `src/game` changes), fresh
exports (`work/done/export`, 186 items), pseudo pack (77 items) and keys (5,652 glyph and
1,810 picture keys). Gates on that build: `cf2-verify` story_duel LOCKSTEP OK (47,302 frames);
`cf2-gamecheck --game all --poison` "same game" on story_duel and on reload (deck_save save),
no pack; ctest 45/47 (the two failures, `menu_schema` "tools/l10n/layout_schema.json is
stale" and `menu_constraints`, are the layouts worker's files mid-change; 47/47 on the
17:15 build of this worker's own changes). Reports: `work/done/p8-sync.txt`,
`p8-sync2.txt`, `p8-stress.txt` (leftover_report.py; PNGs next to each run's
leftover.json).

**Summary.** In all 28 `tests/inputs` scripts and 2 bot runs (3.8 million frames, sync and stress), the only Japanese
left on screen is (1) the ROM's name entry grid in the rom-grid runs, where the pack has no
`"name_entry"` on purpose (165-189 frames per fresh start), (2) names the player typed in
kana (in a save made by the Japanese game, "+ name" below), by design, and (3) 26 frames of
one 、-shaped tile that is not text (a duel hit-effect sprite, below). No picture item of the
inventory showed its original lettering in any run, and no loading frames either (wave 7:
`town.place_school` 5-9 frames per visit, `bg.10` 2). The ー dash of the card lists is
replaced (0 frames; wave 7: 156-1,125). Confirmed (detector reports; frames viewed: the
deck list with the pack's dash markers, stress story_duel 46,178,
`work/pic8/dash_run2.png`; the town sign in markers, sync story_duel 46,178,
`work/pic8/sign_sd.png`).

Columns as in the wave 7 table: Japanese = frames with Japanese counted by
leftover_report.py (+ frames where the only Japanese is a typed name); rom-grid = the run
with `work/l10n/done-sync-rom-names.json` (no `"name_entry"`), whose fresh-cart scripts
stay in step with the Japanese game. The same seven scripts with the pack's own grid
(`p8-sync`): 0 Japanese frames each. `name_entry_cursor` (new this wave, layouts worker) was run after the others on the same build.

| Script | Frames | Sync: Japanese | Sync: what | Stress: Japanese | Stress: what |
|---|---|---|---|---|---|
| `bot-fresh` | 120,000 |  |  | 6 | glyph 、 6 |
| `bot-zett` | 45,000 |  |  | 0 (+1,149 name) | none |
| `bot_fresh_grind` (rom-grid) | 163,000 | 189 (+91,730 name) | ROM name grid 189 |  |  |
| `bot_grind` | 569,000 (every 4) | 0 (+285,296 name) | none |  |  |
| `bot_opp12` | 724,000 (every 4) | 0 (+308 name) | none |  |  |
| `bot_place8` | 44,000 | 20 (+24,260 name) | glyph 、 20 |  |  |
| `bot_rooftop` (rom-grid) | 135,600 | 165 (+124,664 name) | ROM name grid 165 |  |  |
| `bot_shop` (rom-grid) | 100,000 | 165 (+89,090 name) | ROM name grid 165 |  |  |
| `bot_story` (rom-grid) | 300,000 (every 4) | 168 (+222,972 name) | ROM name grid 168 |  |  |
| `bot_trade` | 681,300 (every 4) | 0 (+129,620 name) | none |  |  |
| `bot_trade7` | 24,600 | 0 (+275 name) | none |  |  |
| `bot_vanguard` | 94,000 | 0 (+31,708 name) | none |  |  |
| `bot_zett` | 44,700 | 0 (+6,973 name) | none |  |  |
| `capcom_duel` (rom-grid) | 47,462 | 169 (+15,735 name) | ROM name grid 169 | 0 | none |
| `card_gift` | 5,184 | 0 | none |  |  |
| `cards_screens` | 7,372 | 0 | none | 0 | none |
| `deck_save` (rom-grid) | 50,978 | 169 (+27,492 name) | ROM name grid 169 | 0 | none |
| `free_battle_win` | 39,860 | 0 (+29,650 name) | none | 0 (+29,781 name) | none |
| `glossary_options` | 10,238 | 0 (+617 name) | none | 0 (+617 name) | none |
| `name_entry_cursor` | 2,246 | 0 | none | 0 | none |
| `name_entry_deck` | 3,798 | 0 | none | 0 | none |
| `name_entry_deck_latin` | 2,410 | 0 | none | 0 | none |
| `name_entry_hangul` | 48,310 | 0 | none | 0 | none |
| `name_entry_latin` | 47,738 | 0 | none | 0 | none |
| `name_entry_rom` | 2,334 | 0 | none | 0 | none |
| `reload` | 3,208 | 0 (+276 name) | none | 0 (+276 name) | none |
| `story_duel` (rom-grid) | 47,302 | 169 (+27,038 name) | ROM name grid 169 | 0 | none |
| `story_duel2` | 41,158 | 0 (+31,578 name) | none | 0 (+30,997 name) | none |
| `tutorial` | 8,866 | 0 (+3,660 name) | none | 0 (+3,522 name) | none |
| `world_map` | 15,734 | 0 (+58 name) | none | 0 (+172 name) | none |

By screen (what the runs reached, and the picture items on it): title (title.logo); name
entry (the pack's grid; the ROM grid only in rom-grid runs); story scenes with every
reached background label (bg.0-bg.8, bg.10, bg.12; bg.9, bg.11, bg.13-bg.15 lettering never
shown in an active state, their solo lettering tiles are replaced when loaded); the town
map (10 place labels shown, its signs, status bar); main, battle and deck-work menus with
all buttons, their highlighted forms and the help bubbles; tutorial step titles; duel
banners (1st/2nd Attack with their kanji); deck list, album, card shop, trade machine
(bot_trade); glossary and options. 67 of the 77 Japanese/mixed items were active at least
once; the other 10: three town place labels whose places the runs never showed
(デュエルルーム, G.O.F.アジト, CP号), backgrounds 9, 11, 13-15 (solo tiles replaced
without the item reaching `min_tiles`; strays only), `font.dash` (solo forms, replaced
while the item is never "active", seen replaced), `rom.win_lose` (never drawn).

`bot_opp12` replayed differently from wave 7 (its typed-name frames 641,744 -> 308 of the
same 724,000): the frame-keyed recording drifts under the `src/game` code of this tree
(likely the layouts worker's cost changes); the run is valid but no longer reaches the same
places. Not examined. The stress bot from the place-14 save did not stall in the card
viewer this time (45,000 frames, 0 Japanese).

### The 、 tile

26 frames (bot_place8 sync 20, frames 12,557-39,174; fresh-cart stress bot 6, frames
79,380-79,385): one cell at the edge of the hit-effect starburst on a duel card matches a
recoloured form of glyph 、 (viewed `work/pic8/comma.png`: no comma is visible, the cell is
part of the effect). A chance equality between an effect tile and a glyph form, not text.
Confirmed (viewed) for bot_place8; the 6 stress frames (box 64-72, 16-24, no PNG kept) are a guess of the same kind.

## Result of the wave 7 run (2026-11-23, superseded by the rerun above)

Build: `work/build-done-recomp`, rebuilt 12:58 with the other workers' tree of that time.
Gates on that build: ctest 46/46 pass; `cf2-verify` story_duel LOCKSTEP OK (47,302 frames);
`cf2-gamecheck --game all --poison` "same game" on story_duel and on reload (deck_save
save), no pack. Reports: `work/done/final-sync.txt`, `final-sync2.txt`, `final-stress.txt`
(made by leftover_report.py; PNGs next to each run's leftover.json).

**Summary.** In no run, sync or stress, scripted or bot, did any string of the pack's text
stay Japanese on screen: every Japanese glyph the detector found is either the ROM's
name entry grid (only when the pack has no `"name_entry"`), a name the player typed in kana
(in a save, or on the ROM grid), or the deck list's ー dash for "no BP" (below). Every picture
leftover is explained below; one class of Japanese picture text (signs in the town map's
art) is not in the inventory, so the detector cannot see it (found by viewing, below).

Columns: frames = frames run; grid = name entry grid in the sync run (`pack` =
done-sync.json with the pack's Latin grid; `rom-grid` = done-sync-rom-names.json, no
`"name_entry"`, so the fresh-cart scripts stay in step, below); Japanese = frames with
Japanese counted by leftover_report.py (+ frames where the only Japanese is a typed name);
then what it was, frames each (groups overlap).

| Script | Frames | Grid | Sync: Japanese | Sync: what | Stress: Japanese | Stress: what |
|---|---|---|---|---|---|---|
| `story_duel` | 47,302 | rom-grid | 705 (+26,590 name) | rom.win_lose 535; ROM name grid (code.247A56) 170 | 1,794 | glyph ー 1,080 (one-colour cell); rom.win_lose 675; btn.story_lit 39 |
| `deck_save` | 50,978 | rom-grid | 1,010 (+27,045 name) | rom.win_lose 535; btn.story_lit 305; ROM name grid 170 | 1,839 | glyph ー 1,125; rom.win_lose 675; btn.story_lit 39 |
| `capcom_duel` | 47,462 | rom-grid | 705 (+15,289 name) | rom.win_lose 535; ROM name grid 170 | 724 | rom.win_lose 724 |
| `name_entry_latin` | 47,738 | pack | 535 | rom.win_lose 535 | 704 | rom.win_lose 704 |
| `name_entry_hangul` | 48,310 | pack | 535 | rom.win_lose 535 | 1,339 | glyph ー 765; rom.win_lose 535; btn.story_lit 39 |
| `name_entry_rom` | 2,334 | pack | 0 | none | 0 | none |
| `name_entry_deck` | 3,798 | pack | 179 | btn.story_lit 179 | 179 | btn.story_lit 179 |
| `name_entry_deck_latin` | 2,410 | pack | 179 | btn.story_lit 179 | 179 | btn.story_lit 179 |
| `reload` | 3,208 | pack | 277 (+278 name) | btn.story_lit 277 | 277 (+278 name) | btn.story_lit 277 |
| `tutorial` | 8,866 | pack | 1,746 (+2,095 name) | rom.win_lose 1,586; btn.story_lit 160 | 774 (+2,925 name) | rom.win_lose 614; btn.story_lit 160 |
| `glossary_options` | 10,238 | pack | 277 (+620 name) | btn.story_lit 277 | 277 (+620 name) | btn.story_lit 277 |
| `world_map` | 15,734 | pack | 0 (+58 name) | none | 0 (+172 name) | none |
| `story_duel2` | 41,158 | pack | 724 (+30,969 name) | rom.win_lose 724 | 790 (+30,344 name) | rom.win_lose 790 |
| `free_battle_win` | 39,860 | pack | 771 (+29,229 name) | rom.win_lose 570; btn.story_lit 201 | 709 (+29,368 name) | rom.win_lose 570; btn.story_lit 139 |
| `cards_screens` | 7,372 | pack | 770 | btn.story_lit 770 | 770 | btn.story_lit 770 |
| `bot_shop` | 100,000 | rom-grid | 770 (+88,591 name) | rom.win_lose 604; ROM name grid 166 | | |
| `bot_rooftop` | 135,600 | rom-grid | 770 (+124,175 name) | rom.win_lose 604; ROM name grid 166 | | |
| `bot_fresh_grind` | 163,000 | rom-grid | 806 (+91,232 name) | rom.win_lose 616; ROM name grid 190 | | |
| `bot_story` | 300,000 (every 4th frame) | rom-grid | 772 (+222,924 name) | rom.win_lose 604; ROM name grid 168 | | |
| `bot_grind` | 569,000 (every 4th) | pack | 636 (+285,732 name) | rom.win_lose 636 | | |
| `bot_vanguard` | 94,000 | pack | 639 (+31,445 name) | rom.win_lose 630; town.place_school 9 | | |
| `bot_place8` | 44,000 | pack | 676 (+32,330 name) | rom.win_lose 616; btn.story_lit 51; town.place_school 9 | | |
| `bot_trade` | 681,300 (every 4th) | pack | 1,020 (+55,520 name) | rom.win_lose 800; glyph ー 156; btn.story_lit 56; town.place_school 8 | | |
| `bot_zett` | 44,700 | pack | 609 (+6,426 name) | rom.win_lose 602; town.place_school 5; bg.10 2 | | |
| bot (story bot, fresh cart, seed 7) | 120,000 | pack | | | 3,927 | rom.win_lose 3,820; btn.story_lit 76; glyph 、 26; town.place_school 5 |
| bot (story bot, place-14 save, seed 61) | 45,000 | pack | | | 609 (+555 name) | rom.win_lose 602; town.place_school 5; bg.10 2 |

The sync runs stay in step with the Japanese game: story_duel with the ROM grid shows the
same screens as the Japanese run at frames 3,850, 7,216 and 46,178 (viewed,
`work/done/insync.png`); world_map, free_battle_win, glossary_options and tutorial differ
from the Japanese run by 0-11% of the pixels at every checkpoint except the main menus
(32-37%: the pack repaints the whole menu background, `menu.main`), so the same screens
(tools: `--png-at` checkpoints; method: pixel difference + viewing; likely). With the
pack's name entry grid, the fresh-cart scripts leave the Japanese timing at the name
entry: story_duel was on a TUTORIAL screen at frame 3,850 where the Japanese game is in the
card club (viewed, `work/done/sync_story.png` against `work/done/ja_ref.png`); confirmed.
Those runs (`work/done/final-sync/`, pack grid) found nothing beyond the table's classes
either; the table shows the rom-grid runs (`work/done/final-sync2/`) for the fresh-cart
scripts. The bot recordings that start from a save never pass the name entry.

Stress runs, against the sync run at each checkpoint (pixel difference): the same screen
(at most 7% different) at every checkpoint of glossary_options, tutorial, cards_screens,
reload, name_entry_deck, name_entry_deck_latin and name_entry_rom: these scripts tolerate
the stress text. story_duel, deck_save, capcom_duel, name_entry_latin, name_entry_hangul,
story_duel2 and free_battle_win match up to the first duel (3-4% at duel start) and then
differ by 46-99% (a different screen from the first duel turn on; viewed for story_duel
46,178: a deck list instead of the town map). world_map matches at 5 of 7 checkpoints. The
bot runs do not depend on the text: the fresh-cart bot under the stress pack won 3 story
duels (12,699, 36,589, 52,884), built and saved decks 3 times and lost 2 (bot log), against
3 won / 2 lost with no pack in the same 120,000 frames. The bot from the place-14 save
(ゼット) stalls under the stress pack in the duel's card viewer from frame 6,291 (704 B
presses, the viewer stays; frame 7,000 viewed: card C094 with a two-page text, ▼); with
the sync pack and with no pack it does not (3 such presses by 10,500). A bot limitation
(it never pages the viewer's text with A first; guess at the cause), not a game defect;
the 45,000 frames of that run cover the town map and the duel's first turn only.

### Prompt labels (yes/no)

`cf2-l10n-probe` now records the yes/no label loop at 0x206178 (docs/notes-l10n.md,
2026-11-23). In 16 probed scripts the first label (`code.206199`) is drawn from the start of
a window row with 18 tiles free (capacity 18, none used before it), so its room is a full
18-tile row; the ROM label takes 13 and `check.py` keeps a translation to those 13 (the
cursor columns are fixed by the item records unless the layout moves them). The second
label (`code.2061A7`) was never drawn: its room stays a guess. Confirmed (probe output in
`work/done/probe/`, export in `work/done/l10n/ja.json`).

## What is still Japanese, by cause

Wave 8 status of each cause (the wave 7 text follows unchanged below it):

- Causes 1 and 2 (kana names in old saves, the ROM grid when a pack has no grid): as before,
  by design. Confirmed (rerun).
- Cause 3 (`rom.win_lose`): fixed. The item is 10 tiles (two labels of 5), the line tiles
  dropped; 0 frames. Confirmed.
- Cause 4 (`btn.story_lit`): fixed. Every highlighted button is position-keyed (its tiles
  count and are replaced only in its own map cells); 0 frames. Confirmed.
- Cause 5 (pictures while they load): fixed by solo tiles (lettering tiles unique in the ROM
  are replaced from the frame they arrive); 0 frames in every run. Confirmed.
- Cause 6 (the ー dash): the card lists still draw ROM glyph 0x2D themselves (ROM routines
  0x252402 and 0x252B38, no readable code to change), but the inventory item `font.dash`
  lets a pack replace the glyph's 12 colour forms wherever they are drawn; with the pseudo
  pack 0 frames (wave 7: 156-1,125). Confirmed. The 、 hit is an effect tile, not text
  (above). Confirmed for the viewed frame.
- Cause 7 (town map signs): surveyed. Background 16's missing 146 cells come from the blob
  0x0AAA12; its two signs (ロズワルド, JOY JOY) and all 13 place labels are inventory items;
  0 frames. Confirmed.
- Cause 8 (not reached): the highlighted forms are now inventoried except Give a card and
  Receive a card (never sampled with the cursor on them); still not reached: the yes/no
  label's second layout, link play, endings and credits, story text after opponent 21, three
  town places (デュエルルーム, G.O.F.アジト, CP号: their labels are inventoried from the ROM run).

Nothing else remains: what is still Japanese is kana names in saves made without the pack
(by design) and screens no run reaches.

Wave 7 text:

1. **Names typed in kana** (RAM 0x42C0, "リクトああ" in every save made by the Japanese
   game; and the name typed on the ROM grid when the pack has no `"name_entry"`). Drawn
   in the duel plates, the hand list title, dialogue inserts and the save screen. By
   design: the save keeps the game's bytes and a pack draws a typed name with its own
   characters only when the pack typed it (docs/l10n.md, Name entry). A fresh game with a
   pack that has a name entry grid shows no kana name (name_entry_latin, sync and
   stress: 0 text frames). Confirmed.
2. **The ROM name entry grid** (code.247A56, 166-170 frames per fresh start) when the pack
   has no `"name_entry"`. With one (name_entry_latin, name_entry_rom, the bots): none.
   Confirmed.
3. **`rom.win_lose` (535-3,820 frames, every duel introduction)**: not lettering. The 4 cells
   (plane 2, x 0, 8, 144, 152, y 64) are the plain line tiles at the end of this ROM-only
   item's tile run (勝利 / 大敗 then 4 line tiles), used as the ends of the band on the duel
   introduction; nothing is visible there but black (viewed, `work/done/crop2.png`,
   `work/done/winlose.png`). The inventory item should stop before the line tiles. Likely.
4. **`btn.story_lit` (39-770 frames, the main menu with the cursor on Story)**: not
   lettering. 10 cells of the Battle button row match keys of the lit Story item, whose keys
   come from a screen rectangle (it is made at run time) and include button-body tiles; those
   cells show the pack's markers or plain body, no kana (viewed 5x, `work/done/lit_zoom.png`).
   Likely.
5. **Pictures while they load** (`town.place_school` 5-9 frames per visit, `bg.10` 2): the
   first frames of a screen, before half of the item's tiles are in character RAM
   (`min_tiles` 50%). With "all" (pack.py's default) it was 8-16 frames (first run).
   Confirmed. A pack can lower `min_tiles` further for these items.
6. **ー as the "no BP" dash** (747-1,125 frames in the stress runs that drifted into the deck
   build list, 156 in bot_trade): the deck list writes ROM glyph 0x2D (ー, the katakana
   long-vowel mark, which the game uses as its dash) in the BP column of action cards, which
   have no BP (viewed, `work/done/dash2.png`, story_duel stress 46,178: rows 6-8, x 104).
   The list code draws the glyph itself, so a pack cannot replace it; it reads as a dash in
   any script. Confirmed (viewed). A pack that wants its own dash there needs the card list
   code to take it from the pack (src/game card screens, owner of the card screens).
   One 、 (26 frames, stress bot run) was not examined.
   (Correction, same day: this item first said these were invisible one-colour cells, from
   a frame where the cell was plain; with the detector's one-colour test on the drawn frame
   the hits remain, and frame 46,178 shows the dash.)
7. **Not inventoried, so not detectable**: the **town map art has Japanese signs** (yellow
   katakana on a building at the lower left, x 35-60, y 128-136 on story_duel frame 46,178,
   visible with and without the pack; viewed, `work/done/sign.png`). The town map
   (background 16) was never surveyed for lettering: `tools/gfx/survey.py` keyed on screen
   samples, and the inventory has only its place-label sprites and status bar. Confirmed
   (viewed) for that sign; how many more the scrolling map holds is unknown.
8. **Not reached**: the highlighted forms of 9 menu buttons (not inventoried), the yes/no
   label's second layout (0x2061A7, never drawn in 16 probed scripts), link play, endings
   and credits (the ROM-only items), and story text after opponent 21 (bot_zett is the
   furthest recording). Their text goes through the same renderer, so it is translated if
   the pack has it (likely), but no run has shown it.

## What a pack author must still supply

- **Pictures** for the 77 Japanese/mixed items (63 Japanese, 14 mixed;
  docs/text-graphics.md), and the English-only items for any language other than English.
  Two highlighted buttons (Give a card, Receive a card) are not in the inventory: sample
  each with the cursor on it and add it like `btn.battle_lit`. Loading lag needs no
  `min_tiles` tuning for lettering tiles (they are solo); the 13 town place labels share
  their frame tiles, so edit the frame the same way in every label or leave it.
  `font.dash` belongs in a language's packs only (a graphics-only pack would also change ー
  in the Japanese text).
- **Text**: every key in `work/l10n/template.json`; with long text, the layout fields
  (`menu.auto`, card fields) and short enough names (check.py lists what is cut).
- **A name entry grid** (`"name_entry"`) or players type kana.
- **Fonts** for every character used.
- Nothing can be done in a pack about names typed before the pack was installed: a save
  made without the pack keeps the kana the player typed (by design, docs/l10n.md).

Wave 7 list (superseded):

- **Pictures** for the 55 Japanese/mixed items (43 of them are Japanese lettering every
  pack must replace, docs/text-graphics.md), plus the highlighted forms of the 9 menu
  buttons that are not in the inventory (sample each with the cursor on it, as for
  `btn.story_lit`), and the English-only items for any language other than English.
  Set `min_tiles` below "all" on items a screen loads over several frames (place labels,
  backgrounds) or the original shows for a few frames. The town map's own signs are not
  in the inventory yet (cause 7): until they are surveyed, a pack cannot know their tiles.
- **Text**: every key in `work/l10n/template.json`; with long text, the layout fields
  (`menu.auto`, card fields) and short enough names (check.py lists what is cut).
- **A name entry grid** (`"name_entry"`) or players type kana.
- **Fonts** for every character used.
- Nothing can be done in a pack about names typed before the pack was installed: a save
  made without the pack keeps the kana the player typed (by design, docs/l10n.md).
