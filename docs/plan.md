# Plan

Goal: a native build of Card Fighters 2 for Windows, Linux and macOS that plays like the
original. Then Korean and English translations, then optional upscaled art.

Non-goals for the first playable build: a byte-identical rebuild of the ROM, changing the
game, or shipping any ROM-derived data.

## Approach: recompile first, then make it readable

Hand-porting a 2 MB ROM routine by routine is slow and drifts from the original. Instead:

1. Build an NGPC machine model that can run the ROM with an interpreter. This becomes the
   reference everything else is checked against.
2. Translate the ROM's code ahead of time into C++, one function per routine. It plays
   correctly early on, even though the generated code is still machine-shaped.
3. Rewrite systems (card database, duel rules, AI, menus, story, text) as readable code,
   one at a time. Each rewrite must keep the game in lockstep with the interpreter before
   the generated version is retired.

A card game suits this well: little timing-sensitive code, and most of the logic is rules
and menus.

## Phases

| # | Phase | Output | Done when |
|---|---|---|---|
| 0 | Setup | git repo, ROM hash check, header facts, IPS diff map | ROM matches the known SHA-1; the patched ranges are listed in `docs/findings.md` |
| 1 | Machine + interpreter | `src/ngpc/` (CPU, K2GE, timers, interrupts, Z80/T6W28/DAC, flash, HLE BIOS), headless runner with RAM/VRAM dumps | Boots to the title screen; RAM matches an ares or Mednafen capture frame by frame |
| 2 | Disassembly | Ghidra project, function list, memory map, named RAM | Every routine the game reaches is in the function list (static analysis + runtime coverage) |
| 3 | Asset and data extraction | `tools/` scripts that write to `work/` (git-ignored): tiles, palettes, tilemaps, card art, fonts, text tables, card stats, music/sound data | Each format is documented and round-trips (extract, re-insert, game unchanged) |
| 4 | Static recompiler | `src/recomp/` and generated C++ (built from the user's ROM, never committed), SDL3 frontend | Playable on all three OSes; lockstep checker passes on recorded play sessions |
| 5 | Readable game code | Systems rewritten as structured C++ with typed RAM structs | Each system passes lockstep; generated version removed |
| 6a | Translatability | Any language can be added by a language pack alone (text, font, text drawn as pictures, layout) with no code change; tools tell translators what fits | A test language pack with long strings and a non-Latin script plays end to end with nothing left in Japanese |
| 6b | Translations (later) | Korean and English language packs | Korean and English builds playable end to end, including card text |
| 7 | Upscaling | Native renderer that can swap tiles/sprites for high-res replacements keyed by a hash of the original pixels | Replacement packs load; packs are generated locally and not committed |

## Repository policy

- Committed translations: `lang/en.json`, `lang/ko.json` and their picture packs
  `lang/gfx/en/`, `lang/gfx/ko/` (see Decisions, 2026-11-24).
- Never committed: the ROM, BIOS, IPS patch, extracted assets, traces, upscaled art (see
  `.gitignore`).
- Committed: original code, third-party code with compatible licenses and their notices,
  facts about the ROM (addresses, formats, function names, hashes), and the game's code
  recompiled to C++ (`src/recompiled/`, since 2026-11-30; see Decisions).
- Players supply their own ROM: `cf2` reads the game's assets from it at run time and
  checks its code bytes. The asset tools (extraction, hi-res packs) read it too.

## Decisions (defaults; can be changed)

- Distribution (2026-11-30, user decision): the game's recompiled C++ is committed in
  `src/recompiled/`, and CI publishes ready-to-play `cf2` packages (GitHub Releases on
  `v*` tags, workflow artifacts on every push). Neither holds the game's assets: `cf2`
  reads them from the player's own ROM. This follows the established practice of
  decompilation and recompilation projects. Before it, the generated code was never
  committed and each user built `cf2` from their own ROM.
- Phase 6a status (2026-11-23): done for every screen the scripts and the bot reach. The
  done test (`docs/done-test.md`, 28 scripts + bot runs, 3.8 M frames) finds no Japanese
  under the pseudo-locale and pseudo picture pack except kana names in saves made without
  a pack (by design) and the ROM name grid when a pack defines none. Accepted limits: story
  text past the bot's furthest point keeps a guessed room; screens never reached (link
  play, endings, credits, three town places) are inventoried from the ROM only; the card
  data panel name (7 tiles) and the deck list top row cannot move (no free cells).
- Phase 7 status (2026-11-23): first version done. `cf2 --scale N --filter nearest|epx
  --hires PACK` renders at N x from a per-line record of the video chip, exact with the
  nearest filter; `tools/hires/` builds packs from the user's ROM with a built-in or
  user-installed upscaler; language packs get a 16 px hi-res text layer. Packs stay local.
- Translation source (2026-11-22, user decision): translations are made from the Japanese
  text only. The fan English IPS is never used as a source of translation text, locally or
  committed. Phase 6a makes the game translatable to any language; the translations
  themselves come later.
- Translations committed (2026-11-24, user decision): our English and Korean translations
  are committed as `lang/en.json` and `lang/ko.json`, with glossaries and notes in
  `translations/`, and the picture-pack generators in `tools/gfx/lang/`. The Japanese source
  text (`work/l10n/ja.json`) still stays in `work/` and is never committed.
- Translated picture packs committed (2026-11-24, user decision): `lang/gfx/en/` and
  `lang/gfx/ko/` (the lettering redrawn in English / Korean, native and scale-4 art), so
  users do not have to rebuild them. Other ROM-derived assets (exports, screen samples,
  upscaled art packs from `tools/hires/`) stay in `work/`.

- Language: C++20 with CMake and SDL3. The best-licensed CPU and sound cores (MAME, ares)
  are C++.
- CPU core: MAME `tlcs900` (BSD-3). Its opcode tables can drive both the interpreter and
  the recompiler, which is the approach Sonic-Pocket proved.
- Reference emulator: ares (ISC). Mednafen is used only as a second opinion and is never
  linked in.
- BIOS: high-level emulation. No real BIOS image is needed or stored.
- Project license: permissive (MIT) for our own code, unless a GPL component is adopted
  later.

## Open questions

- Does the game use the "Vs. Net" link cable for anything needed in single player (card
  trading unlocks, for example)? If so, link play needs a design (local two-instance or
  network).
- Does the IPS patch grow the ROM beyond 16 Mbit? This affects how the patch's text was
  placed.
