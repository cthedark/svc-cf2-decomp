# src/recompiled: the game's code as C++

Written by `cf2-recomp` from the game ROM (*SNK vs. Capcom: Card Fighters 2 Expand
Edition*, Japan, SHA-1 `2c4fc8594f8ba2bf39e62fe8bcb79fc2df5a83b6`): one C++ function per
routine of the game's TLCS-900/H machine code, 48 compile units plus `cf2_gen_table.cpp`
(entry points) and `cf2_gen.h`. `cf2` and the tools that run the game build from these
files, so no ROM is needed to build them.

The files hold the game's code only. Its graphics, text, card data, music and sound stay
in the ROM: `cf2` reads them from the player's own cartridge image at run time and
refuses one whose code bytes differ from the ones these files were made from.

Do not edit these files. They change when `config/functions.txt`,
`config/runtime_functions.txt`, `src/game/hooks.txt` or the recompiler change; then,
with the ROM:

```
cmake -S . -B build -DCF2_ROM="rom/<your rom>.ngc"
cmake --build build --target update-recompiled
(cd build && ctest -R recompiled_current)
```

The output is the same on every host and compiler (checked: Linux GCC, Windows MinGW
GCC). See `docs/building.md`.
