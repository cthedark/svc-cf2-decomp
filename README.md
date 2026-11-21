# cvs-cf2-decomp

A native port of *SNK vs. Capcom: Card Fighters 2 Expand Edition* (Neo Geo Pocket Color,
2001) for Windows, Linux and macOS, built from the user's own cartridge image. Korean and
English translations and optional upscaled art come after the game is playable.

This repository contains no ROM, BIOS, translation patch, extracted assets or generated
code. Put your own ROM in `rom/` (git-ignored).

## Build and run (current state: emulator stage)

Requires CMake 3.20+, a C++20 compiler and SDL3 (`brew install sdl3` on macOS).

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew
cmake --build build -j8
(cd build && ctest)
./build/ngpc-play --rom "rom/<your rom>.ngc" --save          # window: arrows, Z = A, X = B, Enter = Option
./build/ngpc-run  --rom "rom/<your rom>.ngc" --frames 600 --png-every 30 --out work/run1   # headless
```

Extraction tools (write only to `work/`): `tools/extract/{font,text,cards,tiles}.py`.
Disassembly: `tools/ghidra/run_analysis.sh` (setup in `docs/environment.md`).

## Docs

- `docs/plan.md`: approach, phases and decisions.
- `docs/research.md`: hardware, existing tools and their licenses.
- `docs/findings.md`: dated evidence log of what has been learned about the ROM.
- `docs/formats.md`: text encoding, card records, graphics formats.
- `docs/environment.md`: Ghidra setup.
- `docs/notes-data.md`, `docs/notes-disassembly.md`, `docs/notes-machine.md`: per-area evidence logs.
