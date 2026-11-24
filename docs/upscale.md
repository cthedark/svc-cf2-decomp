# Phase 7: upscaling (design contract)

Status: design, 2026-11-23. Workers extend this file's sections they own; changes to the
contract itself are noted under "Contract changes" with a date and reason.

## Goal

The game can be shown at N x native resolution (160x152 -> 160N x 152N) with smoother or
redrawn art, without changing the game. Rendering only: no change to emulated RAM, VRAM,
timing or game state. `cf2-gamecheck` and `cf2-verify` are unaffected by construction.

## Render model

- The emulated K2GE stays the source of truth and keeps drawing the native frame.
- A separate hi-res renderer (`src/hires/`) draws the same frame at scale N from the K2GE
  state. The K2GE changes state mid-frame (HBlank micro-DMA palette gradients, scroll
  splits, window changes), so the renderer reads a **per-line record** taken during the
  frame: for each of the 152 lines, the registers and palette entries in effect when that
  line was drawn, plus any character/map RAM writes made during the frame (measure how often
  this happens; if never on reached screens, a frame-end snapshot plus a dirty log is fine).
  Output line y uses source line floor(y / N).
- Each layer (back colour, plane 1, plane 2, sprites in their priority groups, window) is
  composed in the same order and with the same priority rules as the K2GE. Hi-res pixels
  within one source pixel belong to the same layer decision as the source pixel.

### Render model as built (renderer worker, 2026-11-23)

- **Hook** (`src/ngpc/k2ge.h`): `K2GE::line_tap` (a `LineTap *`, not owned, default
  null). `render_line(L)` calls `line_tap->on_line(L, k2ge)` right after the override
  hook's `before_line`, so the tap sees exactly what the native renderer is about to draw
  (including `render_hook->chars` / `cell_chars`). Nothing else in the K2GE changes; with
  the tap null the native path is the same code as before.
- **Per-line record** (`src/hires/record.*`, `FrameRecord : LineTap`): for every visible
  line a `LineState` copy of everything the line's pixels depend on except character and
  map RAM: registers 0x000-0x03F (window, scroll, priority, sprite offset, NEG/window
  colour), mono palettes 0x100-0x11F (incl. back colour control 0x118), palette RAM
  0x200-0x3FF, sprite table 0x800-0x8FF, sprite palette codes 0xC00-0xC3F and MODE 0x7E2
  (about 1 KB a line, 152 KB a frame). Character RAM (raw and as drawn, i.e. after
  override-pack substitution), map RAM and the per-cell override tiles are kept as a
  snapshot taken at line 0 plus a **change log**: at each later line the record compares
  them with its working copy and logs every changed tile slot, map entry or override cell
  with the line it first shows on. Comparing instead of hooking `K2GE::write` also catches
  writes that bypass it (HLE `SYSFONTSET` writes VRAM directly) and override-pack shadow
  changes. Measurements that chose this design: see "Render model measurements" below.
- **Renderer** (`src/hires/render.*`): replays the record line by line. For source line y
  it applies the log entries for y, then draws output rows yN..yN+N-1: window colour
  outside the window rows, else back colour, sprites priority 1, back plane, sprites 2,
  front plane, sprites 3, window colour left/right of the window, then NEG. Sprite chains
  and the 64-sprite order (lower number on top) are rebuilt per line from the line's sprite
  table, as the K2GE does. Window edges, line ranges and scroll are whole source pixels
  (multiples of N in the output). Transparency is decided **per hi-res pixel** by the art
  (index 0), so a smoothed or redrawn silhouette can cover a pixel that was transparent at
  native size; layer order is unchanged. With the nearest filter this is the native frame.
- **Art order per drawn tile**: art providers (below) first, then hi-res pack art for the
  tile's raw key (item active or `solo`; position-keyed tiles only in their cells), then
  the filter applied to the tile as drawn natively (an override pack's replacement is
  filtered too, so translated pictures upscale without hi-res art).
- **Art providers** (for the hi-res text layer): `cf2::hires::ArtProvider` with
  `const HiTile *cell_art(const CellQuery &q, int scale)` (plane, cell, map entry, slot,
  the 16 bytes drawn, the raw key, line) and `sprite_art(...)`. Return null to fall
  through. Results are cached for the frame per cell until character/map RAM changes; call
  `Renderer::invalidate()` if a provider's answer changes for another reason.
  `src/hires/text_source.h` (`TextSourceProvider`) adapts the text worker's
  `hires::text::TileSource` to it: `renderer.add_provider(&provider)`; it passes the
  slot and the 16 bytes as drawn (after override packs).
- **Filters** (`src/hires/filter.*`): `nearest`, and `epx` (EPX/Scale2x for N = 2,
  Scale3x for 3, cascades 2x2 for 4, 3x2 for 6, 2x2x2 for 8; 5 and 7 take the 6 and 8
  cascades resampled nearest). They run on colour indices of the tile as shown (flips
  applied) with a 2-pixel ring from the neighbouring map cells (wrapping at the 32-cell
  plane edge) or from sprites exactly 8 pixels away with the same priority, so a picture
  made of several tiles is smoothed across its tile edges. Neighbour pixels in another
  palette count as different colours (never copied into the tile); transparent counts as
  transparent. Results are cached by content (the 12x12 index grid, filter, N).
  Confidence: confirmed by tests (`hires_filter`, a hand-worked Scale2x edge case) and by
  viewing the shots below.
  - 2026-11-23 (polish worker): N = 5 and 7 now join each source pixel's two middle
    sub-pixels of the 6x / 8x cascade instead of resampling ("Polish", EPX at N = 5 and 7).

### Render model measurements (renderer worker, 2026-11-23)

Method: `tools/render/check_all.sh` (`cf2-hires-check --stats`, recompiled game) over all
28 `tests/inputs` scripts, 3,266,078 frames; a category counts on line L (1-151) when its
value differs from line L-1's; `tools/render/summarize.py work/hires/check/*.log`.
Confidence: confirmed (counted, not sampled).

| between two lines of a frame | lines with a change | % of lines | frames with one | % of frames | units changed |
|---|---:|---:|---:|---:|---:|
| palette RAM (bytes) | 37,654,934 | 7.635 | 2,226,297 | 68.16 | 41,533,748 |
| scroll registers 0x032-0x035 | 4,241,658 | 0.860 | 1,249,923 | 38.27 | 4,463,723 |
| window 0x002-0x005, 0x012 | 0 | 0 | 0 | 0 | 0 |
| other registers 0x000-0x03F | 0 | 0 | 0 | 0 | 0 |
| sprite table / sprite palettes (bytes) | 56,133 | 0.011 | 56,085 | 1.72 | 1,724,407 |
| mono palettes, 0x118, MODE | 95,354 | 0.019 | 37,666 | 1.15 | 95,354 |
| character RAM (tile slots) | 513,218 | 0.104 | 31,409 | 0.96 | 1,840,196 |
| tiles as drawn (after override packs) | 513,218 | 0.104 | 31,409 | 0.96 | 1,840,196 |
| map RAM (entries) | 76,330 | 0.015 | 8,559 | 0.26 | 1,108,018 |
| override cells | 0 | 0 | 0 | 0 | 0 |

- Per-line palette (HBlank micro-DMA gradients: 68 % of frames) and scroll splits (38 %)
  are common, so registers and palette RAM are copied for every line (~1 KB, no diffing
  needed to draw). Mid-frame character and map writes are rare (1 % and 0.26 % of
  frames) but real (in story_duel first on line 1 of frames 1 and 6, at boot, then
  during screen loads), so a frame-end snapshot would be wrong on those frames: hence the
  line-0 snapshot plus change log. The window registers never changed mid-frame in any
  script, nor did any override cell (the language packs of `name_entry_*` replace slots).
- First seen (story_duel): palette at frame 9 line 1, scroll at frame 324 line 115,
  sprites at frame 866 line 65, mono/0x118 at frame 4,223 (capcom_duel) line 67.

### Exactness results (renderer worker, 2026-11-23)

- All 28 scripts (`tools/render/check_all.sh`, `--check cycle`: every frame, scale
  1 + frame mod 8): **3,266,078 frames checked, 2,025,455,571,200 hi-res pixels, 0 frames
  differ**. Per-script lines: `work/hires/check/summary.txt`. Confidence: confirmed.
- ROM-free: `hires_exact` 192 renders (24 screens x 8 scales) 0 differences;
  `hires_exact_overrides`, `hires_pack_nearest` 0 differences.
- With pack art in the checked renders (`cf2-hires-check --check cycle --check-art
  --hires PACK`): the pipeline worker's `work/hires/packs/nearest4` (S = 4) on
  story_duel, deck_save and bot_shop (198,460 frames) and `nearest2` on story_duel
  (47,362 frames): **0 frames differ**. Negative controls on story_duel, which must
  differ and do: `scalex4` (smoothing art) 46,814 frames differ; our own test pack
  (`tools/render/make_test_pack.py`) 18,008 frames.
- Correction (same day, below the first run): the first `--check-art` runs of nearest4 and
  nearest2 had **18 frames differ** (first frame 6,665, 30,263 pixels). Cause: the eight
  per-scale renderers in `cf2-hires-check` share one `PackArt`, whose tile selection is
  updated in place on a mid-frame character write; the next renderer saw the same frame
  start as its own last update and kept the selection the other renderer left. Fix:
  `PackArt::version()`, checked by `Renderer::render` at frame start. `hires_pack_nearest`
  now covers it (fails without the fix: 41,940 pixels differ at scale 3; passes with it).
  The 28-script run above used no art and is unaffected. `cf2` uses one renderer per
  `PackArt`, so it never showed this. Confidence: confirmed.
- The renderer does not change the game: `cf2-hires-check` story_duel (47,362 frames)
  ends with the same hash of work RAM, VRAM and the last native frame
  (`9fd35f5fe0bed93c`) with `--no-tap` (no line record), with `--check 4`, and with
  `--check cycle` with each pack above. Confidence: confirmed.

### Performance (renderer worker, 2026-11-23, Apple silicon Mac, Release)

`cf2-hires-check --time N` over story_duel frames 0-19,999 (render only, recompiled game):

| scale | nearest | epx | nearest + pipeline xbr4 pack (58,543 art tiles) |
|---|---:|---:|---:|
| 4 (640x608) | 0.554 ms mean, 4.6 max | 0.680 ms mean, 2.2 max | 0.536 ms mean, 3.2 max |
| 8 (1280x1216) | 1.404 ms mean, 4.5 max | 1.572 ms mean, 7.0 max | 1.429 ms mean, 6.7 max |

`cf2 --perf` (windowed, 900 frames): N = 4 nearest 0.585 ms, epx 0.739 ms; N = 8 nearest
1.514 ms, epx 1.691 ms; every run kept real time (900 frames in 16-17 s wall including
start-up; 900 frames are 15.0 s at 59.95 fps). The 16.7 ms frame budget holds with room
at both scales. Confidence: confirmed (measured; other workers' jobs were running).

## Art: what a hi-res tile is

- A hi-res replacement is drawn in place of an 8x8 tile (map cell or sprite tile), at N x N
  times the size, or a whole picture (an inventory-style item: several cells) drawn as one
  image across its cells.
- Art is stored **indexed**: each hi-res pixel holds a colour index 0-3 of the tile's live
  palette (0 = transparent for planes/sprites), so palette effects (fades, gradients,
  flashes) still work. Optionally a pack item carries **RGBA detail** art that is used only
  while the live palette equals the palette it was authored for (palette hash); otherwise
  the indexed art is used.
- Keys are the same as override packs (`cf2-gfx/1`, `src/gfx/pack.*`): the FNV-1a 64 hash
  of the original 16 tile bytes, optional `cells`, `solo`, `require`/`min_tiles`. A hi-res
  pack is a cf2-gfx pack whose items have `"hires": {"scale": N, "image": ...}`; extend the
  format as `cf2-gfx/2` (keep reading /1) where needed.
- With no art for a tile, a built-in **filter** upscales it on the fly from its indices:
  nearest (exact) and at least one smoothing filter we write ourselves (e.g. Scale2x/EPX
  family, public algorithms). No GPL/LGPL filters (xBRZ is GPL, hqx is LGPL): this project's
  code stays MIT.

## Pack format cf2-gfx/2 (renderer worker, 2026-11-23)

`src/gfx/pack.*` reads `"format": "cf2-gfx/1"` (unchanged) and `"cf2-gfx/2"`. A /2 file is
a /1 file plus these keys (everything else, including the item rules `require`,
`min_tiles`, `solo`, `cells`, means the same):

```
{ "format": "cf2-gfx/2", "name": "...",
  "items": [
    { "id": "card.042",
      "hires": { "scale": 4,                       // S, 2-8: pixels per native pixel of this art
                 "image": "card042.pgm",            // indexed art (required)
                 "detail": "card042.ppm",           // optional RGB detail, same size as image
                 "palette": ["0fff", "0aaa", "0555"] },  // optional: colours 1-3 detail was made for
      "tiles": [
        { "key": "0123456789abcdef",                // FNV-1a 64 of the original 16 bytes (as /1)
          "data": "...32 hex...",                   // /2: OPTIONAL native replacement (see below)
          "at": [3, 1],                             // /2: tile column, row of its art in the image
          "palette": ["0fff", "0888", "0000"],      // /2: per-tile override of hires.palette
          "cells": [[1, 37]], "solo": false }       // as /1
      ] } ] }
```

- **image**: binary PGM (`P5`), maxval 3 or 255, every value 0-3: the colour index of each
  hi-res pixel in the tile's live palette; 0 = transparent (as native colour 0). Size: a
  multiple of 8S in both directions. Tile art for a tile is the 8S x 8S block at
  `at` (in tiles; default `[i, 0]` for the item's i-th tile, i.e. a horizontal strip). A
  whole picture is one image with each of its tiles' `at` set to its cell in the picture.
  Art is stored unflipped; the map entry's or sprite's flip bits flip it when drawn.
- **detail**: binary PPM (`P6`, maxval 255), same size as image. Used for a tile only while
  the tile's live colours 1-3 (12-bit `0BGR` words, read through the mono tables in K1GE
  mode) equal its `palette` (tile key, else the item's); otherwise the indexed image is
  drawn with the live palette. Transparency always comes from the indexed image (index 0),
  never from detail. Without `palette`, detail is never used.
- **palette** values: 3 strings of 1-4 hex digits (12-bit palette words, as in palette
  RAM: `0BGR`), for colour indices 1, 2, 3.
- **data** may be left out in /2 for a tile that only has hi-res art: natively the tile is
  then not replaced (its key still counts for `min_tiles`, like a `require` key). In /1
  `data` stays required.
- A key may be listed more than once in a /2 item only if none of those listings has
  `data` (a picture with two equal cells drawn differently). Position-keyed listings
  (`cells`) match only in their cells; otherwise the first listing wins.
- Scale: art made at S is drawn at any renderer scale N, resampled nearest S -> N. Best
  results with S = N; one S per pack is expected.
- Native packs (/1, or /2 items without `hires`) keep working; at scale N their tiles are
  upscaled by the filter.
- **PNG** (polish worker, 2026-11-23): `image` and `detail` may also be PNG files; the
  reader picks the format from the file's first bytes, not its name. `image`: a greyscale
  PNG (1, 2, 4, 8 or 16 bits; an alpha channel is ignored) whose stored values are the
  indices 0-3 (a 2-bit PNG's 0-3 are read as 0-3, not scaled to 0-255). `detail`: an RGB
  or RGBA PNG (alpha ignored). Palette PNGs are refused (the decoder expands them to RGB
  and would lose the indices). `tools/hires/build_pack.py` writes 2-bit greyscale
  `<id>.png` and RGB `<id>.d.png` by default (`--image-format netpbm` for PGM/PPM).
  Decoder: stb_image v2.34 (`third_party/stb_image/`, public domain / MIT) in
  `src/hires/png.cpp`, PNG only.

## Exactness test (must always pass)

With the nearest filter and no art, the hi-res frame equals the native frame scaled by N
with nearest-neighbour, pixel for pixel, on every frame of the test scripts. A pack made of
nearest-neighbour upscales of every tile gives the same result.

### How it is checked (renderer worker, 2026-11-23)

- ROM-free (`ctest`, `tests/test_hires.cpp`): `hires_exact` draws 24 seeded random
  screens (all tiles, maps, palettes, 64 sprites with chains, flips and all priorities,
  scroll, window, plane swap; K1GE mode on 5 of them, NEG on 6) through the K2GE with
  random mid-frame changes of palette, scroll, character, map, sprite, swap and window
  registers on ~20 % of lines, and compares the nearest render at every scale 1-8 with the
  native frame scaled. `hires_exact_overrides` does the same with an override pack
  (slot and position-keyed tiles) installed; `hires_pack_nearest` with a cf2-gfx/2 pack
  made of S = 3 nearest upscales of every tile, drawn at N = 3 and 6.
- On the game: `tools/render/check_all.sh` runs `cf2-hires-check --check cycle --stats`
  over every `tests/inputs` script (recompiled game; `--check cycle` renders frame f at
  N = 1 + f mod 8, so every scale is checked on every script). Results: see "Exactness
  results" below.

## Frontend (renderer worker, 2026-11-23)

```
cf2 --rom ROM [--scale N] [--filter nearest|epx] [--hires PACK]... [--perf] ...
```

- The hi-res renderer is on when `--filter` is given or any hi-res art is loaded:
  `--hires PACK` (cf2-gfx/2), a language file's new `"hires"` key (a path or an array of
  paths, relative to the language file, like `"graphics"`; those packs are drawn only by
  the hi-res renderer), or `hires` art inside its `"graphics"` packs or `--gfx` packs.
  Then the frame is drawn at `--scale N` (1-8, default 4) into a 160N x 152N SDL texture,
  shown with integer scaling (`SDL_LOGICAL_PRESENTATION_INTEGER_SCALE`, nearest).
- Off (the default): the native 160x152 path as before (the K2GE line tap stays null).
- `--perf` prints the mean and worst hi-res render time per frame at exit.
- Native override packs still apply at native size first; the hi-res renderer upscales
  what they draw (filter) unless hi-res art for the original tile is active.

### Tools (renderer worker)

- `cf2-hires-check` (needs `CF2_ROM`; usage in `src/apps/cf2-hires-check/main.cpp`):
  `--check N|cycle [--check-art]`, `--stats`, `--time N`, `--shots F,...`, `--no-tap`.
- `tools/render/check_all.sh` (all scripts), `tools/render/summarize.py` (totals),
  `tools/render/make_test_pack.py` (a tiny /2 pack of our own procedural art from a
  `cf2-gfx-shot --dump-at` file), `tools/render/sheet.py` (contact sheets, crops).

### Screenshots (viewed, work/hires/shots/renderer/, not committed)

`cf2-hires-check --shots 2400,8000,10000 --shot-scale 4` on story_duel:
`f_FFFFFF_native.png` (160x152), `_nearest.png`, `_epx.png`, `_hires.png` (test pack),
`crop_2400.png` (story portrait, nearest | epx: hair, hand and sleeve edges smoothed,
no seams at tile edges, the bookshelf left blocky where it is flat colour),
`crop_8000.png` (duel card, nearest | epx | test pack: the pack's ring picture with RGB
detail drawn across 7x8 cells of the card picture, the card frame and text still from the
game, the 2x2 cursor sprite replaced by four hi-res diamonds), `crop_8000_xbr4.png`
(epx | the pipeline worker's xbr4 pack). Frames listed in `work/hires/shots/probe/`
(`sheet.png`) were used to pick them.

### Open issues (renderer)

- Sprites have no neighbour ring from the planes, and smoothing never crosses palettes
  or layers, so a sprite drawn over a plane picture keeps a hard outline (by design for
  now).
  - 2026-11-23 (polish worker): optional cross-layer edge pass, `Renderer::set_edges`
    (`cf2-hires-check --edges`); see "Polish". Off by default; never with `nearest`.
- `epx` at N = 5 and 7 is the 6x / 8x cascade resampled nearest: slightly uneven.
  - 2026-11-23 (polish worker): fixed, the middle sub-pixels are merged instead; see
    "Polish".
- Hi-res art must be PGM/PPM; no PNG reader.
  - 2026-11-23 (polish worker): PNG is read (stb_image); see "Pack format", PNG.
- A mid-frame character/map write recomputes the pack selection for the whole of
  character RAM (hashes all 512 slots; not timed separately, inside the measured frame
  times above).
- Not run on Linux/Windows yet (only built and run on this Mac); the code is plain C++20.

## Asset pipeline (`tools/hires/`)

1. Export what needs art from the user's ROM into `work/hires/` (never committed): unique
   (tile, palette) pairs seen in runs, and whole pictures (424 card pictures, story
   backgrounds, portraits, faces, title, inventory items) with their palettes and cell maps.
2. Upscale with a built-in filter or an external upscaler the user installs themselves (the
   tool only calls a command; no models or binaries are bundled).
3. Convert back: quantize each upscaled picture to its 4-colour palette per tile into indexed
   hi-res tiles (keeping the RGBA result as detail art), slice whole pictures into cells, and
   build a pack. Packs are generated locally and never committed (docs/plan.md).

### Pipeline as built (pipeline worker, 2026-11-23)

Python 3 + Pillow + numpy. Everything is written under `work/hires/` (git-ignored).
Evidence and numbers: `docs/notes-hires.md`.

```
tools/hires/export.py                        # 1. pictures + loose pairs (needs work/gfx/scan, tools/gfx/scan_all.sh)
tools/hires/upscale.py --scale 4 --filter scalex            # 2. built-in filter, or:
tools/hires/upscale.py --scale 4 --name xbr4 --upscaler 'ffmpeg -loglevel error -y -i {in} -vf xbr={scale} {out}'
tools/hires/build_pack.py work/hires/up/xbr4                # 3. -> work/hires/packs/xbr4/ (runs check_pack.py)
tools/hires/check_pack.py work/hires/packs/xbr4             # validation alone
tools/hires/sheets.py --out work/hires/shots/x.png --ids card.001,story_bg.01 work/hires/packs/xbr4
```

- **Export** (`export.py`): pictures in `work/hires/export/pictures/<id>/` (`picture.json`
  with every cell's key, tile bytes, palette number and colours, flips; one RGBA PNG per
  layer; `composed.png`): `card.001-424` (front = plane 1, back = plane 2), `story_bg.00-16`,
  `portrait.48-70` (front = sprites, back = plane 1), `face.71-92`, `card_back`, and
  `inv.<id>` for every item of `tools/gfx/text_graphics.json` (via
  `tools/gfx/export_text_graphics.py`). `loose.json`: every (tile, palette number) pair on
  the screen samples, with the pictures it belongs to; `placements.json`: the plane map cells
  each picture was seen at (used for `cells` keys).
- **Upscale** (`upscale.py`): one image per picture layer. Built-in `nearest` and `scalex`
  (Scale2x = EPX, Scale3x, chains for 4/6/8; our code, compares the colours shown, so equal
  colours from different palettes match). `--upscaler` runs a user command with `{in}`
  `{out}` `{scale}` `{pct}` (`--batch`: directories). The command gets RGB with colour 0
  in a per-picture key colour (farthest of 8 candidates from the picture's colours).
- **Convert** (`build_pack.py`): per cell, nearest (redmean-weighted RGB) of the key colour
  (-> 0) and the palette's colours; candidates are the indices the palette is used with in
  the layer, or only the tile's own indices when another picture shares the key; ties go to
  the original index; `--dither` = ordered 4x4 Bayer between the two nearest (off by
  default). Art is un-flipped, laid out 16 tiles per row in one PGM per item (`at`), detail
  PPM with the cell's colours 1-3 as `palette` when the RGB is not exactly the indexed art
  (`--detail auto`). Keys come out once per pack with the same art; a key whose art differs
  between cells of a picture gets position-keyed listings (from `placements.json` or the
  town map's own cells) before the most common variant. `solo` when one picture owns the
  key; whole pictures get `min_tiles` = 60% of their keys. One-colour tiles and cells a
  picture does not own get no art (the renderer's filter draws them).
  - 2026-11-23 (polish worker): images are PNG by default (2-bit grey `<id>.png`, RGB
    `<id>.d.png`); shared keys keep the tile's silhouette; the fallback of context
    variants is their consensus; single-owner keys are `solo` in every listing; screens
    (`export_screens.py`) give the loose tiles art; external upscalers take transparency
    from scalex by default. See "Polish".

Known upscalers the template can call (the user installs them; we recommend none; licenses
as published by each project, check before use):

| Tool | Template | License (code; models separately) |
|---|---|---|
| FFmpeg `xbr` / `hqx` filters | `ffmpeg -loglevel error -y -i {in} -vf xbr={scale} {out}` (`hqx=` the same) | LGPL 2.1+ (FFmpeg; these filters are LGPL) |
| ImageMagick | `magick {in} -filter Lanczos -resize {pct}% {out}` | ImageMagick License (Apache 2.0 style) |
| Real-ESRGAN ncnn Vulkan | `realesrgan-ncnn-vulkan -i {in} -o {out} -s {scale} -n realesrgan-x4plus-anime` | BSD 3-Clause (tool); models have their own terms |
| waifu2x ncnn Vulkan | `waifu2x-ncnn-vulkan -i {in} -o {out} -s {scale}` | MIT (tool); models have their own terms |
| Upscayl (`upscayl-bin`) | per its CLI | AGPL 3.0 (app) |

Calling a GPL/LGPL/AGPL program as a separate command keeps this project's code MIT; the
generated pack is the user's own derived art and stays local.

Notes for the renderer worker (2026-11-23):
- `cf2-hires-check --shots` draws `_hires.png` with the EPX filter for tiles without art
  (main.cpp, `k == 2` uses `Filter::Epx`), so a nearest pack cannot show the exactness
  result there. Please honour `--filter` for `_hires` (or add `_hires_nearest`).
- The pipeline emits up to ~58,000 listings over ~670 items at scale 4 (largest pack
  255 MB with uncompressed PPM detail); load time and memory are worth a measurement.

## Hi-res text

Language packs can draw text through a hi-res text layer: glyphs rendered from a larger
font (e.g. 16 px for N >= 2) instead of 8x8 tiles, placed at the same tile positions the
text engine uses, so the cramped 7x7 Hangul becomes readable. The native 8x8 path stays the
fallback and defines layout (a string that fits natively fits in hi-res).

### As built (text worker, 2026-11-23)

The text layer is one more **source of indexed hi-res tiles**: an art provider of the
renderer core (`ArtProvider` in `src/hires/render.h`), asked before pack art and the
filter, for map cells and sprites alike. It never draws onto the frame itself, so the
renderer keeps all layer, priority, window, flip, scroll and palette rules in one place.

1. **Draw records** (`src/hires/text_records.h`, compiled into `cf2_game`). The text
   engine reports every tile it fills with pack text:
   - the pack path (`src/game/text_render.cpp`, `draw_pieces`/`put_tile`) reports each
     *run* it packs: the tiles written (tile number and the 16 bytes written, in order),
     the glyphs (code point, pen x in native pixels from the left of the run's first tile,
     native advance, bearing, width) and the colours (paper, ink: indices 0-3). A run ends
     where the strip is flushed (an insert, a ROM glyph, a {col}, the end of a row);
   - `draw_glyph` (`src/game/text.cpp`, l10n hook 3: a language's character code met
     outside the overlay) reports a one-glyph run in its own tile, and forgets a tile it
     draws a ROM glyph into.
   Records are pure observation: no bus access, no timing charge, off unless
   `records().on` (the frontend turns it on with the layer).
   - `records().find(tile, bytes16)` -> run and cell index of the last pack-text write to
     `tile` **or the write before it**, only if `bytes16` (the tile's 16 bytes as the
     renderer draws them) equal the bytes that write put there. A tile the game later
     clears, overwrites or reuses for anything else falls back by itself (no invalidation
     protocol). Keeping two writes covers a tile rewritten during a frame: lines drawn
     before the write still show the old bytes and still find the old run.
   - `records().frame_runs()`: the runs recorded since `start_frame()` (the per-frame list;
     tools and debugging, `cf2-hires-text-shot --runs-log`).
2. **Hi-res text layer** (`src/hires/text_layer.h`). `Layer` holds the pack's hi-res fonts
   and the native font chain. `Layer::tile(tile, bytes16, N, out)` fills `out` (8N x 8N
   colour indices 0-3, row-major, unflipped: the form of indexed art) or returns false (no
   record, bytes changed, N < 2, or a cell without ink of its run: a paper-only cell may
   be a tile the game cleared to the same bytes, so it is left to the filter).
   - Glyph placement: x = N * pen_x + (N * native advance - f * hi-res advance) / 2 +
     f * hi-res left (centred in the native advance box; a mark of advance 0 sits at the
     pen), rows from the font's own cell rows, f = N / S for a font of scale S. Paper
     fills the tile, ink where the glyph has ink, clipped to the tile, so a glyph spills
     only into the next tile **of its run** (the same area). Nothing reflows: pen
     positions are the native layout's.
   - A glyph no usable hi-res font has is drawn from its native glyph: Scale2x (EPX, our
     own code) of the 1-bit mask for N = 2, 4, 8, nearest otherwise.
   - Font choice for scale N: the fonts whose scale S divides N, largest S first, each in
     the pack's order; then the native glyph.
3. **Registration.** `hires::text::TextArt` (`src/hires/text_art.h`) wraps a layer as an
   `ArtProvider`, keyed on the query's slot and **drawn** bytes (so an override pack that
   replaced the tile wins over text). `cf2` (`src/apps/cf2/main.cpp`) adds it with a
   language at `--scale` >= 2, which turns the hi-res renderer on by itself;
   `--no-hires-text` keeps the native glyphs. TextArt keeps its tiles until `trim()`
   drops them (more than 8,192); the caller then calls `Renderer::invalidate()`.
   `src/hires/text_stub.*` is a second, independent hi-res compositor (written before the
   core existed, from `src/ngpc/k2ge.cpp`'s rules on per-line VRAM snapshots); it stays as
   a cross-check in tests and in `cf2-hires-text-shot`.
4. **Pack key** `"hires_fonts": ["cf2hi16", ...]`: hi-res font names, resolved like
   `"fonts"` (a path with `/` or ending in `.hexhi` is relative to the pack's folder, a
   bare name is `<pack dir>/../third_party/NAME/NAME.hexhi`, then `<pack dir>/NAME.hexhi`).
   Absent: `["cf2hi16"]` if that file is found (quietly none otherwise, so a pack outside
   `lang/` must name the font by path); `[]` turns hi-res text off for the pack.

### Hi-res fonts (`.hexhi`)

One glyph per line, `#` starts a comment:

```
# name: CF2 Hi 16
# scale: 2                       cell = 8S x 8S pixels per game tile
CODEPOINT:ADVANCE:LEFT:TOP:WIDTH:ROWS
0041:8:0:3:7:102828284444447C828282
```

ADVANCE (0-64) and LEFT (-32..32) are hi-res pixels from the pen, TOP the cell row of the
first bitmap row, WIDTH 0-32 columns; ROWS is the bitmap top to bottom, ceil(WIDTH / 8) * 2
hex digits per row, most significant bit leftmost (empty for a blank glyph). Made by:

```
tools/l10n/font.py --hires 2 FONT.bdf OUT.hexhi --name NAME [--baseline 13] [--ranges hires]
tools/l10n/font.py --hires S --ttf FONT.ttf --size PX OUT.hexhi --name NAME   (Pillow; PX ~ 8S)
tools/l10n/font.py --sheet OUT.hexhi sheet.png
```

The baseline defaults to row 7S - 1, where the native fonts' row 6 lands when scaled.
Default font: `third_party/cf2hi16/` ("CF2 Hi 16"), Galmuri11 v2.40.4 (16 px pixel font,
Lee Minseo) converted, SIL OFL 1.1, renamed as the project's font rules ask; 12,128 glyphs
(Latin, Latin-1, Latin Extended-A, Greek, Cyrillic, kana, CJK punctuation, jamo, all 11,172
Hangul syllables); U+00A1 and U+00BF do not fit 16 rows and are left out. Drawn 1:1 at N = 2
and 2x at N = 4.

### Tools and proof

```
cf2-hires-text-shot --rom ROM --input SCRIPT --lang PACK.json --pin --out DIR --png-at F,...
    [--scales 2,4] [--runs-log FILE] [--probe X,Y] [--no-records] [--hash-out FILE] [--stub]
tools/l10n/hires_text_sheet.py DIR --scale N [--crop X,Y,W,H]   (nearest | hi-res sheets)
tools/l10n/hires_text_gate.sh [OUT] [PACK...]                    (records on == records off)
```

For each shot, `cf2-hires-text-shot` writes `fF_native.png`, `fF_nearestN.png` and
`fF_hiresN.png` (the core with the layer) and checks, at every shot and scale: the core
with no text == nearest, the stub with no text == nearest, and core + text == stub + text
(pixel counts; all must be 0). Results 2026-11-23 (work/hires/shots/text/, viewed; method:
the tool's own counts, then the sheets by eye; confidence confirmed):

| run (pack, script) | frames | text tiles redrawn (x2) | core/stub/nearest differences |
|---|---|---|---|
| sample-en, story_duel | 360 dialogue, 480 lowercase, 850 yes/no, 3090 prompt + speaker name, 14840 duel name plate | 23, 27, 15, 6, 8 | 0 at x2 and x4 |
| sample-ko, story_duel | 460, 480 dialogue (Hangul + Latin + digits), 820 yes/no, 3050, 14840, 17030 opponent name in a ROM sentence | 7, 27, 13, 5, 3, 6 | 0 |
| stress pseudo, deck_save | 44700 card menu + choice window, 46360 deck-make card list (card names) | 75, 65 | 0 |
| stress pseudo, glossary_options | 3720, 5400 (speaker label + dialogue) | 25, 31 | 0 |
| stress pseudo, story_duel | 360, 700, 2000 (dialogue, accents, Hangul) | 30, 28, 42 | 0 |

Sheets: `work/hires/shots/text/<run>/sheet_x2.png` and `sheet_x4_bottom.png`. Text the
ROM code draws (Japanese sentences around an inserted name, the kana name grid, picture
text such as location labels) is unchanged in every shot. At the frame a string is drawn
the text often is not on screen yet (typewriter reveal), so shots are taken some frames
later.

Gates (2026-11-23, tree with the renderer and pipeline workers' changes): ctest 62/62 in
`work/build-htext` (no ROM) and `work/build-htext-recomp`; `cf2-verify` LOCKSTEP OK 47,400
frames on story_duel; `cf2-gamecheck --game all --poison` with no pack: story_duel same game
(47,353 ticks, 0 differing), reload same game (3,259 ticks, 0 differing);
`tools/l10n/hires_text_gate.sh`: records on and off give identical per-frame hashes of RAM,
VRAM and the frame on story_duel (47,302 frames) and deck_save (50,978) with sample-ko,
sample-en and the stress pseudo-locale (up to 2,754 runs recorded). `cf2 --lang sample-ko
--scale 2` (SDL dummy driver, 600 frames): 0.52 ms/frame mean render.

### Open issues (hi-res text)

- The name entry grid of a names pack (`src/game/names.cpp`) packs its own strip and is
  not recorded: it is drawn by the filter.
  - 2026-11-23 (polish worker): recorded now (grid cells and page labels); see "Polish".
- Hangul and Latin keep the native advances (8 and 4 px), so Galmuri11's 12-px Hangul sits
  in a 16-px box at N = 2 with visible gaps; a pack that wants tighter text needs a native
  font with those advances (layout is the native one by design).
- Text drawn by ROM code (no pack) and pictures of text are not touched; picture text is
  the hi-res art pipeline's job.
- A tile rewritten more than once in one frame keeps only the last two writes.

## Polish (polish worker, 2026-11-23, wave 10)

Closes the known limits of phase 7. Evidence, methods and confidence: docs/notes-hires.md
("Polish"). Screenshots (viewed): `work/hires/shots/polish/` (not committed). Packs are
rebuilt in `work/hires/packs/`; the first PGM/PPM packs are kept for comparison in
`work/hires/packs_v1/`.

### PNG art

- Renderer: `load_image()` (`src/hires/art.h`) reads PGM/PPM or PNG by content; PackArt
  uses it for `image` and `detail`. Format rules: "Pack format cf2-gfx/2", PNG.
- Tools: `tools/hires/hireslib.py` `write_index_png` (our own 2-bit greyscale writer:
  Pillow writes greyscale only at 8 bits), `write_rgb_png` (Pillow), `read_image` (both
  formats; undoes Pillow's scaling of low-depth grey). `build_pack.py --image-format
  png|netpbm` (default png); `check_pack.py` and `sheets.py` read both.
- Pack sizes. "Files": the summed sizes of the image files pack.json names;
`du -sh` (disk blocks, many small files) in brackets. The final packs also hold the
loose-tile screens below (about +4 % listings) and the other fixes of this wave:

| pack | PGM/PPM (packs_v1) | PNG, final |
|---|---:|---:|
| nearest2 | 17.7 MB (19 MB) | 3.7 MB (6.0 MB) |
| nearest4 | 62.5 MB (62 MB) | 3.8 MB (6.0 MB) |
| scalex2 | 57.4 MB (59 MB) | 4.8 MB (8.4 MB) |
| scalex4 | 225.1 MB (220 MB) | 6.9 MB (10 MB) |
| xbr4 | 262.2 MB (255 MB) | 19.1 MB (22 MB) |

- Loading `cf2-hires-check --frames 2 --hires xbr4`: 2.77 s wall with PGM/PPM, 2.57-2.68 s
  with PNG; both about 450 MB resident (the decoded tiles: ~58,900 tiles of 32 x 32
  indices plus RGB detail), so memory is set by the tiles in memory, not the files.
  nearest4: 0.64 s -> 0.55 s.

### Dark specks (inv.menu.main)

- Cause: key `d7e48fa625b9da15` (a tile of indices 1 and 2) is shared by `card.105`,
  `card.117`, `inv.menu.main`, `inv.menu.battle`, `inv.menu.deck_work` and
  `inv.rom.welcome`. Whole pictures are listed first, so card.105's art came first; in the
  card the upscaler's smoothing had turned 11 (scalex4) / 13 (xbr4) of its pixels into
  index 0, which is transparent wherever that listing is drawn. On the menu those holes
  show the back colour: the dark specks, in 4 cells (`tools/hires/foreign_art.py
  --first`). The other marks (drips of the darker index under the "CF2" bar) are the same
  effect through keys whose art differs between contexts: one context's edge smoothing
  drawn next to other neighbours.
- Where it shows: in `sheets.py`'s view (each cell took the first listing in the pack),
  and in the game wherever the renderer takes a shared key's art from another active item
  and no position-keyed listing of the picture applies. On the main menu itself the cells
  are position-keyed (the item comes from a screen sample with known map cells), so the
  game frame did not show these 4 specks: reload frame 600 with xbr4 v1 and now, the 4
  cells are identical (`menu_xbr4_600.png`; 0, 9, 0, 68 pixels differ from nearest in
  both). Confirmed for that frame; other screens not checked one by one.
- Fixes in `tools/hires/build_pack.py`: (1) a key owned by several pictures gets **one**
  art for all of them, the consensus of every art its cells got in any owner (pixels where
  all agree, else the nearest upscale of the tile); a cell whose own art differs is
  position-keyed where its map cells are known. Identical contexts keep their smoothing
  (a portrait's body shared by its expressions); disagreeing contexts leave the tile as
  it is there. (A first attempt kept the native silhouette of every shared tile; it made
  the menu portrait's outline blocky, viewed, and was replaced.) (2) The fallback of a key
  with context variants inside one picture is their consensus too (it was the most common
  variant). (3) A key owned by one picture is `solo` in all its listings. `sheets.py` now
  draws a picture as the renderer does while its item is active (its position-keyed
  listings for its known map cells, then its own listings; `--first` gives the old view).
- Result: `foreign_art.py --first` on inv.menu.main: 4 cells -> 0 (scalex4, xbr4); over
  all cards, backgrounds, portraits, faces and inventory items (scalex4): 32 (v1) -> 11,
  the 11 being cells an item does not own (drawn with their owner's art, as intended) or
  shared keys where every owner's art agrees. `specks_crop_before_after.png`: first-listing
  view, top v1, bottom now (native | scalex4 | xbr4): specks and drips gone; the first "0"
  of "010111" is half smoothed (its contexts disagree on the other half).
- Cost: shared keys that fall back to nearest where contexts disagree: 5,027 keys /
  75,775 pixels (scalex4), 5,736 / 90,338 (xbr4); scalex4 mean error 0.015 -> 0.022.

### Loose tiles

- `tools/hires/export_screens.py`: the 2,502 loose tiles (non-uniform, in no exported
  picture) exported in context as 185 screen pictures (`screen.<script>.<frame>`, picked
  greedily from 3,579 samples of `work/gfx/scan/` until all 2,502 are covered): both
  planes as whole 32 x 32 maps with their map cells (`vcell`) and the sprites. Every cell
  is exported as context; only the loose tiles are owned, each by exactly one screen, so
  they are listed once and `solo`. Then `upscale.py --in work/hires/export_screens/pictures
  ... --name NAME_screens` and `build_pack.py up/NAME up/NAME_screens --name NAME` (one pack
  from several upscaled directories; whole pictures, then inventory, then screens).
  `check_pack.py` accepts screen keys that are not in the ROM (68 tiles the game makes at
  run time).
- Coverage (`tools/hires/coverage.py`): tiles seen on screen with art **13,575 of 16,077
  (84.4 %) -> 16,077 of 16,077 (100 %)** in every pack (11,604 whole-picture, 1,971
  inventory-only, 2,502 loose). Listings: nearest +2,502; scalex4 +2,841; xbr4 +2,903
  (context variants position-keyed by map cell).
- External upscalers and transparency: with the screens, xbr's blend of thin 1-pixel lines
  with the key colour made white rims transparent (the duel's mini card back) and, through
  detail art, drew green key-colour fringes on text. `build_pack.py --silhouette scalex`
  (default for external upscalers) takes index 0 from our Scale2x/3x of the layer and the
  colours from the upscaler; detail pixels nearer the key colour than their own index's
  colour take that colour. xbr4: 1,226,766 pixels' transparency follows scalex, 541,146
  detail pixels fixed; transparent pixels where the native card is opaque now match
  scalex4 (1,305,403 vs. 1,304,893; xbr4 v1 1,183,962). `--silhouette upscaler` keeps the
  old behaviour.
- Shots: `loose_xbr4_008000_crop.png`, `loose_xbr4_014840_crop.png`,
  `loose_xbr4_002400_crop.png` (story_duel, xbr4 v1 vs. now, `--filter nearest`: duel name
  plates, slot frames, the dotted line, text box frame and the katakana names now have xbr
  art; before they were blocky), `loose_edges_*.png` (scalex4 with `--filter epx`: little
  visible change, the filter already smoothed these tiles in the same way).

### Edges across layers (`--edges`)

- `Renderer::set_edges(true)`: while drawing, the renderer keeps per native pixel the layer
  that drew it (back/window, back plane, front plane, sprites by priority) and its native
  colour (from the tile as the K2GE draws it, not the art). After the frame, EPX rules run
  on those composited colours: a native pixel E with neighbours B, D, F, H, B != H and
  D != F, and a corner pair equal and different from E (D == B: top left, ...) gets that
  colour over the pixels of its N x N block whose far corner is inside the triangle
  x + y <= N / 2 (1 pixel at N = 2 and 3, 3 at 4, 10 at 8), **only when E and that pair
  are not all of one layer** (inside a layer the per-tile filter and pack art decide).
  With `Filter::Nearest` (or N = 1) the pass does nothing, so exactness holds by
  construction; test `hires_edges` checks that and a hand-worked L of two sprites over a
  plane.
- Effect, story_duel x4 epx (`epx_edges/`): 371, 697 and 262 hi-res pixels change at
  frames 2400, 8000 and 14840 (portrait sprites over plane 1, duel cursor and cards).
  Crops: `edges_002400_zoom.png` (epx | epx + edges | changed pixels),
  `edges_002400_portrait.png`, `edges_008000_cursor.png`. A modest change: the per-tile
  filter already rounds sprite corners against transparency; the pass adds the rounding
  that needs the colour on the other layer (diagonal joins, steps where a sprite meets a
  plane picture).
- Cost: `--time 4 --filter epx` story_duel 20,000 frames: 2.77 -> 3.04 ms/frame mean
  (+10 %; the machine was busy with other workers, so absolute times are ~4x the
  renderer worker's idle numbers).
- Not in `cf2` yet: the app worker owns its options this wave; wiring is one line,
  `hires.set_edges(...)`, plus an option.

### Hi-res text gaps

- `src/game/names.cpp`: `record_run()` reports the name entry grid (one run per cell, the
  glyph at its centred pen) and the three page labels (one run each) to the draw records,
  only while records are on; no bus access, no timing change. name_entry_hangul with
  `lang/names-ko.json` up to frame 1100: 46 runs, 132 text tiles served
  (`names/names_grid_nearest_vs_hires.png`: the jamo grid and labels from CF2 Hi 16).
- `cf2-hires-check --lang FILE` now wires the language as `cf2` does: strings, override
  packs, its `"hires"` packs and the hi-res text layer as the first art provider of
  `_hires.png` and `--time` (`--no-hires-text` turns it off; checked renders never use it).
  `_hires.png` is written with packs, text or `--edges` and uses `--filter` when given
  (epx otherwise, as before).
- Korean sample with packs and hi-res text at x4 (`ko_xbr4/`, `ko_scalex4/`, story_duel
  frames 480 and 14840, `--lang lang/sample-ko.json --hires work/hires/packs/xbr4`):
  dialogue in Hangul + Latin + digits in the hi-res font inside the pack-smoothed text box;
  the duel name plate with the Korean name over the xbr face. 78 runs, 33 tiles served.

### EPX at N = 5 and 7

- Before: the 6x / 8x cascade was resampled from each output pixel's left/top edge, which
  drops the last sub-pixel of every source pixel: right and bottom corners lost part of
  their rounding. Sampling pixel centres was tried and is not enough (it drops a middle
  sub-pixel of an even count, still not mirror-symmetric: `hires_filter_odd` failed in 40
  of 40 random tiles at N = 5 and 30 of 40 at N = 7).
- Now (`src/hires/filter.cpp`): each source pixel's N + 1 sub-pixels become N by joining
  the two middle ones; a joined pair (or 2 x 2 block) keeps E (the source pixel's index)
  if any of them is E, else the smallest index. Mirror- and transpose-symmetric like the
  rules, and every edge sub-pixel survives. `hires_filter_odd`: 0 differences under
  mirroring and transposition at every N = 2-8 over 40 random tiles (with transparent and
  other-palette rings). `epx_5678_crop.png`: x5 to x8 side by side.

### Gates (2026-11-23, tree with all three workers' edits)

See docs/notes-hires.md ("Polish", Gates) for the numbers.

## Contract changes

- 2026-11-23 (renderer worker): "Hi-res pixels within one source pixel belong to the same
  layer decision" is kept for layer **order**, window and line ranges; transparency is
  decided per hi-res pixel by the art (index 0), otherwise smoothing and redrawn art could
  never change a silhouette. With nearest/exact art both readings give the same frame.
- 2026-11-23 (renderer worker): "RGBA detail" is RGB detail (PPM); transparency always
  comes from the indexed art, so detail and indexed art make the same layer decisions.
  Image files are binary PGM/PPM (netpbm), not PNG: the renderer has no PNG decoder and
  the project bundles no zlib; the pipeline converts with any image library.
- 2026-11-23 (polish worker): images may also be PNG (greyscale indices, RGB detail),
  detected by content; netpbm keeps working. The decoder is vendored stb_image (public
  domain / MIT, `third_party/stb_image/`), so the project still bundles no zlib of its
  own. Reason: the PGM/PPM packs were 19-255 MB; as PNG 6-22 MB.
- 2026-11-23 (polish worker): an optional cross-layer edge pass (`Renderer::set_edges`)
  is the one place smoothing crosses layers: it works on composited native colours after
  the frame is composed and never changes layer order, windows or line ranges; with the
  nearest filter it is off, so the exactness test is unchanged.
