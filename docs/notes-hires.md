# Hi-res evidence log (phase 7)

Claims carry their method and a confidence (confirmed / likely / guess). Corrections go
below the original claim. The renderer worker may add its own section.

## Asset pipeline (pipeline worker, 2026-11-23)

Tools: `tools/hires/` (docs/upscale.md, "Pipeline as built"). Python 3.9, Pillow 10.3.0,
numpy 1.26.4. Outputs under `work/hires/` (not committed).

### Export (`tools/hires/export.py`, run 2026-11-23)

- Pictures exported: 424 cards, 17 story backgrounds, 23 portraits, 22 faces, the card back
  (object 30), 186 inventory items (all of `tools/gfx/text_graphics.json`, none missing):
  673 pictures, 71,210 cells. Confirmed (summary.json).
- Check against the existing extractors: the 424 composed card pictures equal
  `tiles.render_card_color` pixel for pixel (0 differing pixels); story backgrounds 0-15
  equal `screens.background` (0 differing); background 16 differs by 2,421 pixels because
  the export resolves its tile numbers 364-410 from the 0x0AAA12 blob (as
  `export_text_graphics.py` does) and `screens.py` leaves them empty. Confirmed
  (work/hires/cmp_export.py, a one-off check). Viewed: work/hires/peek1.png (cards 1 and
  200, portrait 48, face 71, card back, title logo, town map). The town map still has
  empty cells for the other tile numbers past its set (the game fills them per screen,
  tools/gfx/town_map.py); they are marked `unresolved_tiles` in its picture.json.
- Keys: 51,801 distinct non-uniform keys in whole pictures; 3,470 in inventory items, 2,462
  of them in no whole picture; 1,470 keys are owned by more than one whole picture
  (identical 16 bytes in different pictures, e.g. card to card). Confirmed (summary.json).
- Screen samples: the 3,576 `.bin` samples already in `work/gfx/scan/` (scan_all.sh over the
  tests/inputs scripts, made in waves 5-8; the game is unchanged since, so they stand).
  18,481 unique (tile, palette number) pairs on screen, 482 of them one-colour tiles.
  Of the 17,999 others, 12,025 belong to a whole picture with the same palette number and
  14,783 to some picture with any palette. Distinct non-uniform tiles seen: 16,077:
  11,604 covered by a whole picture, 1,971 only by an inventory item, 2,502 only seen loose
  (no picture has them: UI frames, the text box, text drawn at run time, duel effects,
  objects of kinds not decoded). Confirmed (summary.json, loose.json).
- Placements: 875 (picture layer, plane, map origin) placements over 206 pictures (79 cards)
  found by voting each sample's plane cells against picture keys with the same palette
  number (accepted at half the layer's keys). Likely: a placement is the picture drawn at
  that origin; not checked one by one.

### Upscaling and conversion (`upscale.py`, `build_pack.py`)

Packs built for scale 2 and 4 with the built-in filters, and scale 4 with an external
command (FFmpeg 7's `xbr` filter, installed by the user via Homebrew; no ML upscaler is
installed on this machine). Numbers from each pack's stats.json (error in RGB units:
sqrt of the redmean-weighted squared distance / 9, over the opaque pixels of the result;
"changed" = indices that differ from the nearest upscale of the original tile):

| Pack | Items | Listings | Mean error | Error 0 | Changed vs nearest | Context variants: keyed / dropped |
|---|---|---|---|---|---|---|
| nearest2 | 636 | 54,325 | 0.000 | 100% | 0 | 0 / 0 |
| nearest4 | 636 | 54,325 | 0.000 | 100% | 0 | 0 / 0 |
| scalex2 | 671 | 57,455 | 0.012 | 99.98% | 4.3% | 389 / 523 |
| scalex4 | 672 | 57,857 | 0.015 | 99.98% | 5.3% | 490 / 591 |
| xbr4 | 672 | 58,543 | 2.84 | 93.2% (98.7% <= 64) | 5.5% | 524 / 630 |

- The nearest packs reproduce the native pixels exactly: 0 changed pixels over 16.9 M
  (scale 2), and `sheets.py` draws card.001, story_bg.01, portrait.48, inv.menu.main from
  nearest4 with 0 pixels differing from the nearest-scaled native picture. Confirmed.
- Scalex error is not 0 because Scale2x can move a neighbour cell's colour into a tile
  whose palette lacks it; those pixels are quantized to the nearest own colour and the
  tile gets detail art (432 items at scale 4). Confirmed (stats).
- "Context variants dropped": a key whose smoothed art differs between cells of one
  picture and that has no known map cells (placements) keeps only its most common
  variant. Likely harmless (a few edge pixels).
- Bug found and fixed while building: overlapping sprite cells of an inventory item
  (card.rarity_icon: 8 sprites on 4 positions) were drawn with colour 0 overwriting the
  sprite below; colour 0 now shows what is under it. After the fix nearest packs have 0
  changed pixels (was 1,160). Confirmed.
- Shared keys: the first xbr4 pack drew stray dark pixels on inv.menu.main where a key's art
  came from another picture whose palette used index 3; candidates for keys owned by
  several pictures were then limited to the tile's own indices. A few specks remain on
  that item (work/hires/shots/pipeline/xbr4_menu_crop.png); cause not found (guess: the
  same effect through keys first listed by a whole picture whose crop the inventory item
  reuses).

### Validation (`check_pack.py`)

All five packs: 0 errors. Every PGM P5 with values 0-3 and sides a multiple of 8S, details
P6 of the same size, every `at` inside its image, palettes 3 words < 0x1000, no key twice
with `data`, cells valid, one scale per pack. Keys: every key is a 16-byte run of the ROM,
except 171-173 keys of position-keyed items made at run time (highlighted menu buttons)
and 10 colour forms of font glyphs (inv.font.dash), both expected. Confirmed.

### In the renderer (`cf2-hires-check`, the renderer worker's binary in work/build-hires-recomp, run read-only)

- `tests/inputs/story_duel.txt`, shots at frames 1000, 2900, 4000, 4200, and
  `deck_save.txt` 47300/47440 with `--hires work/hires/packs/xbr4`: the pack loads and draws;
  viewed work/hires/shots/pipeline/renderer_xbr4.png (story background + portrait,
  frame 4200 = the duel VS intro with two portraits, main menu). Confirmed.
- Exactness with the nearest pack cannot be shown with this tool yet: `_hires.png` uses EPX
  for tiles without art (main.cpp: `k == 2` -> `Filter::Epx`). Pixels differing from
  `_nearest.png` at scale 2, frame 1000: 1,847 with a pack of one off-screen card, 146 with
  nearest2; the rest are tiles without art (text, text box, one-colour tiles) drawn by
  EPX. Likely (not checked tile by tile). Asked the renderer worker in docs/upscale.md.
- Upscaler licenses in docs/upscale.md are from memory of each project's published
  license, not re-checked this session. Guess-to-likely.

## Polish (polish worker, 2026-11-23, wave 10)

Design and results: docs/upscale.md ("Polish"). Packs rebuilt in `work/hires/packs/`
(PNG); the pipeline worker's PGM/PPM packs moved unchanged to `work/hires/packs_v1/`.
One-off debug scripts in `work/hires/dbg/` (not cited as tools); cited tools are in
`tools/hires/`.

### PNG

- Decoder: stb_image v2.34 from github.com/nothings/stb at commit 6b5799b (SHA-256 of the
  header in `third_party/stb_image/README.md`), PNG only. Tests `hires_png` (8-bit and
  2-bit grey, RGB, RGBA, palette refused, truncated file refused) and `hires_pack_png`
  (one pack with PGM/PPM and with PNG art: identical tiles and detail). Confirmed.
- Pillow 10.3 reads a 2-bit greyscale PNG as 0/85/170/255 (seen: stored 1 3 0 0 read as
  85 255 0 0); `hireslib.read_image` divides it back, the C++ reader does the same after
  stb_image. Confirmed (round trip of a random 53 x 37 index image).
- Sizes and load times: docs/upscale.md tables (`du -sh`; `/usr/bin/time -p` and
  `-l`, `cf2-hires-check --frames 2`). Confirmed; load times measured while the other
  workers' jobs ran (likely +-10 %).

### Dark specks

- Method: `tools/hires/foreign_art.py --first` (cells drawn with another picture's art
  that uses indices the tile does not), crops from `tools/hires/sheets.py --first`.
  Before: 4 cells of inv.menu.main, all key `d7e48fa625b9da15` (tile `5555...5595`,
  indices 1, 2) with art from card.105 holding index 0 (13 px xbr4, 11 px scalex4).
  Confirmed.
- First claim (same day): "in the game the specks show whenever both items are active;
  likely". Correction below.
  - Correction: a game frame was taken afterwards (reload frame 600, main menu, xbr4 v1
    and now, `--filter nearest`): the 4 cells of the key are identical in both and show
    no specks, because inv.menu.main's cells are position-keyed listings (its picture
    comes from a screen sample with known map cells). The specks are confirmed only in
    the first-listing view (sheets.py before this wave), which is what the renderer draws
    for a shared key without cell-keyed art; whether another screen hit that case was not
    checked. Confirmed for that frame.
- Fix history: (a) shared keys kept the native silhouette: specks gone, but the menu
  portrait's outline went blocky in the game (viewed `menu_xbr4_600.png` with that pack:
  portraits share body tiles between expressions, so most of their tiles were "shared").
  (b) Replaced by one consensus art per shared key over all owners: portrait smooth again
  (viewed), specks and drips gone in the first-listing view (viewed,
  `specks_crop_before_after.png`), the "0" of "010111" half smoothed. Confirmed by eye.
- All pictures, `foreign_art.py --first` (scalex4): 32 (v1) -> 11 now (inventory cells
  with `edit` false drawn with their owner's art, and shared keys where all owners' art
  agrees). xbr4 v1: 42. Confirmed.

### Loose tiles

- `tools/hires/export_screens.py` (36 s): 2,502 loose tiles, 185 of 3,579 samples chosen,
  all 2,502 covered; owned cells: p1 1,121, p2 986, sprites 1,412. Confirmed
  (`work/hires/export_screens/summary.json`). Viewed two composed screens (world map,
  bot_shop hand list): planes and sprites as on screen.
- Coverage before/after with `tools/hires/coverage.py`: 13,575 -> 16,077 of 16,077.
  Confirmed (counts keys with any listing; a position-keyed listing counts).
- Exactness with art, `cf2-hires-check --check cycle --check-art`: nearest4 (PNG, with
  screens) on story_duel 47,362 frames, deck_save 51,038 and bot_shop 100,060; nearest2 on
  story_duel: **0 frames differ** in all four. Negative control scalex4 on story_duel:
  47,045 of 47,362 frames differ (was 46,814 before the screens: loose tiles now have art
  from frame 9). Confirmed.
- xbr4 first rebuild with screens: white rims of the duel's mini card back transparent
  and green (key colour (0, 255, 0)) fringes on the katakana names (viewed, frame 8000).
  After `--silhouette scalex` and the detail fringe rule: rims and text clean (viewed,
  `loose_xbr4_008000_crop.png`). Confirmed by eye.

### Edges, EPX at 5/7, hi-res text

- `hires_edges` (hand-worked: plane pixel (48, 47) between two sprites gets 3 sprite
  pixels at its bottom-left corner at N = 4, nothing changes outside 38-58, nearest +
  edges == nearest) and `hires_filter_odd` (mirror/transpose symmetry, 40 random tiles x
  N 2-8). `hires_filter_odd` failed with the first attempt (sampling sub-pixel centres:
  70 failing tile/scale pairs); `hires_edges` failed while the pass read colours from the
  hi-res art (the sprite corner, already rounded by the filter, hid the corner pair) and
  passes since it reads the native tile pixels. Confirmed.
- Edge pass shots viewed: `edges_002400_zoom.png`, `edges_008000_cursor.png` (the cursor
  sprite's outline and the card corners under it rounded). Pixel counts: docs/upscale.md.
- Names hook: records on vs. off (`cf2-hires-text-shot --hash-out`, `--no-records`):
  name_entry_hangul with names-ko (48,310 frames, 335 runs) and name_entry_latin with
  names-latin (47,738 frames, 267 runs): identical per-frame hashes. Confirmed.
- Korean shots with packs + text: viewed `ko_xbr4/f_000480_hires.png` (dialogue) and
  `f_014840_hires.png` (name plate). Confirmed.

### Gates (tree with the app, bot and polish edits, 2026-11-23)

- ctest: `work/build-hp` (no ROM) 72/72 (`ctest2.log`; a first run had `bot_stall` fail
  with "no suite stall", a stale test binary from before the bot worker added the suite;
  passed after a full rebuild); `work/build-hp-recomp` 72/72.
- `cf2-verify` story_duel: LOCKSTEP OK 47,400 frames.
- `cf2-gamecheck --game all --poison`, no language pack: story_duel same game (47,353
  ticks, 0 differing), reload same game (3,259 ticks, 0 differing).
- `cf2-hires-check --check cycle` story_duel: 47,362 frames, 0 differ; state hash
  `9fd35f5fe0bed93c` (as before this wave).
- Logs: `work/hires/gates_polish/`. Confirmed.
- After the last pack rebuild (shared-key consensus), `--check-art` again
  (`work/hires/gates_polish/r5/`): nearest4 on story_duel (47,362 frames), deck_save
  (51,038) and bot_shop (100,060), nearest2 on story_duel: 0 frames differ. Records on vs.
  off on the name entry scripts: identical (above). Confirmed.
