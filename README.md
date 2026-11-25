# cvs-cf2-decomp

A native port of *SNK vs. Capcom: Card Fighters 2 Expand Edition* (Neo Geo Pocket Color,
2001) for Windows, Linux and macOS, built from the user's own cartridge image. The game's
code is recompiled to C++ and is being rewritten as readable code; it can be translated to
any language with a language pack and shown at higher resolution with upscaled art.

This repository contains no ROM, BIOS, translation patch, extracted assets, generated code
or packs. Put your own ROM in `rom/` (git-ignored).

## Play

See `docs/playing.md` for players: what you need, building and installing `cf2`, the
in-game menu (F1 / Esc), controls, language and graphics packs, and where saves go. In
short (macOS):

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew -DCF2_ROM="rom/<your rom>.ngc"
cmake --build build -j8
./build/cf2                                   # the ROM path is remembered after the first run
./build/cf2 --scale 4 --filter epx --edges    # smoothed 4x picture
./build/cf2 --lang lang/en.json --scale 4     # English (lang/ko.json: Korean)
```

English and Korean translations are included (`lang/en.json`, `lang/ko.json`). The
lettering drawn as pictures needs a picture pack built from your ROM once; see
`docs/l10n.md`, "Included translations".

On Windows with MSYS2 (`C:\msys64`), double-click `tools\windows\build.cmd`: it builds,
runs the checks and puts the game in `work\cf2-windows\bin\cf2.exe`.

## Develop

Build details per OS: `docs/building.md`. Without `-DCF2_ROM` only the tools, emulator
and ROM-free tests are built. Checks:

```
(cd build && ctest)
./build/cf2-verify --rom "rom/<your rom>.ngc" --frames 47400 --input tests/inputs/story_duel.txt
./build/cf2-gamecheck --rom "rom/<your rom>.ngc" --input tests/inputs/story_duel.txt --game all --poison
./build/cf2-hires-check --rom "rom/<your rom>.ngc" --input tests/inputs/story_duel.txt --check cycle
```

Other tools write only to `work/`: extraction (`tools/extract/`), disassembly
(`tools/ghidra/`, setup in `docs/environment.md`), translation (`tools/l10n/`), picture
packs (`tools/gfx/`), hi-res packs (`tools/hires/`), the duel bot (`ngpc-run --bot`,
`tools/bot/`).

## Docs

- `docs/plan.md`: approach, phases, decisions and status.
- `docs/findings.md`: dated evidence log, the summary of everything learned.
- `docs/playing.md`, `docs/building.md`: for players and builders.
- `docs/l10n.md`, `docs/text-graphics.md`, `docs/done-test.md`: for translators.
- `docs/upscale.md`: the hi-res renderer and pack pipeline.
- `docs/formats.md`: text, cards, graphics and RAM formats.
- `docs/research.md`, `docs/environment.md`: sources, licenses, tool setup.
- `docs/notes-*.md`: per-area evidence logs.
