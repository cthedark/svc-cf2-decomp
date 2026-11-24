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

## Exactness test (must always pass)

With the nearest filter and no art, the hi-res frame equals the native frame scaled by N
with nearest-neighbour, pixel for pixel, on every frame of the test scripts. A pack made of
nearest-neighbour upscales of every tile gives the same result.

## Asset pipeline (`tools/hires/`)

1. Export what needs art from the user's ROM into `work/hires/` (never committed): unique
   (tile, palette) pairs seen in runs, and whole pictures (424 card pictures, story
   backgrounds, portraits, faces, title, inventory items) with their palettes and cell maps.
2. Upscale with a built-in filter or an external upscaler the user installs themselves (the
   tool only calls a command; no models or binaries are bundled).
3. Convert back: quantize each upscaled picture to its 4-colour palette per tile into indexed
   hi-res tiles (keeping the RGBA result as detail art), slice whole pictures into cells, and
   build a pack. Packs are generated locally and never committed (docs/plan.md).

## Hi-res text

Language packs can draw text through a hi-res text layer: glyphs rendered from a larger
font (e.g. 16 px for N >= 2) instead of 8x8 tiles, placed at the same tile positions the
text engine uses, so the cramped 7x7 Hangul becomes readable. The native 8x8 path stays the
fallback and defines layout (a string that fits natively fits in hi-res).

## Contract changes

(none yet)
