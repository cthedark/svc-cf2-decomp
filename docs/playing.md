# Playing Card Fighters 2 with cf2

`cf2` runs *SNK vs. Capcom: Card Fighters 2 Expand Edition* (Neo Geo Pocket Color,
2001) as a native program on macOS, Linux and Windows. This page is for players. How to
build is in `docs/building.md`; translators read `docs/l10n.md`.

## What you need

- **Your own cartridge image** of *Card Fighters 2 Expand Edition* (Japan), a `.ngc` file.
  This project contains no game data. The image must be the one `cf2` is built from: the
  build turns the game's code into C++ (`-DCF2_ROM=...`), and at run time `cf2` reads the
  game's pictures, text and cards from the same file. `cf2` checks this and tells you
  when the file is a different one.
- A build of `cf2` made from that image (below). The built program contains code
  generated from your cartridge, so it is for your own use: do not share the binary.
- Optional: a gamepad (anything SDL3 knows: Xbox, PlayStation, Switch Pro, most USB pads).

## Build, install, run

Requirements per OS and the details are in `docs/building.md`. In short:

macOS (Homebrew):

```
brew install cmake sdl3
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew -DCF2_ROM="rom/<your rom>.ngc"
cmake --build build -j8
cmake --install build --prefix "$HOME/Games/cf2"
"$HOME/Games/cf2/bin/cf2"
```

Linux (Ubuntu 24.04; SDL3 is downloaded and built by CMake):

```
sudo apt-get install build-essential cmake ninja-build libasound2-dev libpulse-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev libegl-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCF2_ROM="rom/<your rom>.ngc"
cmake --build build
cmake --install build --prefix "$HOME/.local"
~/.local/bin/cf2
```

Windows (Visual Studio 2022, from a Developer Command Prompt):

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCF2_ROM="rom\<your rom>.ngc"
cmake --build build --config Release --parallel
cmake --install build --config Release --prefix "%USERPROFILE%\Games\cf2"
"%USERPROFILE%\Games\cf2\bin\cf2.exe"
```

Windows (MSYS2, GCC): with MSYS2 in `C:\msys64`, double-click `tools\windows\build.cmd`.
It installs CMake and Ninja into MSYS2 if needed, builds, runs the checks (log:
`work\build-win.log`) and installs to `work\cf2-windows`; run
`work\cf2-windows\bin\cf2.exe`.

Or cross-build `cf2.exe` with mingw-w64 from Linux or macOS (`docs/building.md`); it is
linked statically, so `cf2.exe` alone runs on Windows (plus `share\cf2\` for languages).

The install puts `bin/cf2` (and `bin/ngpc-play`, a developer tool), `share/cf2/lang/`
(language files), `share/cf2/third_party/` (fonts and their licenses) and
`share/doc/cf2/playing.md` under the prefix. `cf2` finds its languages and fonts in
`../share/cf2` next to the program, next to the program itself, or in the source tree
when run straight from a build folder (`build/cf2`), so running without installing works
too. `CF2_DATA_DIR=DIR` adds a folder to look in first.

## First launch

Start `cf2`. Then either drop your `.ngc` file on the window, or start it once with
`cf2 --rom "path/to/your rom.ngc"`. The ROM path is remembered, so next time `cf2` alone
starts the game. Dropping another file on the window switches to it.

## Controls

| Console | Keyboard (default) | Gamepad (default) |
|---|---|---|
| D-pad | arrow keys | d-pad or left stick |
| A | Z | A / bottom face button |
| B | X | B / right face button |
| Option | Enter | Start |
| (menu) | F1 or Esc | Back / Guide |
| (fast-forward, hold) | Tab | right shoulder |
| (fullscreen) | F11, Alt+Enter | - |

Gamepads can be plugged in and out while the game runs. The game reads the buttons once
per frame, as on the console, so the bindings never change how the game plays.

## The menu

F1 or Esc (Back on a gamepad) opens the menu and pauses the game. Up/Down choose,
Left/Right change, Enter (A) selects, Esc (B) goes back.

| Item | What it does | Applies |
|---|---|---|
| Apply changes | restarts the game with the changes marked `*` | - |
| Language * | the ROM's Japanese, or a language file from `lang/` | restart |
| Scale | window size (1x-8x of 160x152) and the hi-res render size | now |
| Filter | `none` = the console's picture, enlarged; `nearest` / `epx` = drawn by the hi-res renderer (epx smooths edges) | now |
| Fit to window | `integer` = whole multiples only (sharpest); `aspect` = as large as fits | now |
| Fullscreen, VSync | | now |
| Volume | 0-100% | now |
| Readable game code * | runs the project's readable C++ routines instead of the generated code (always on with a language) | restart |
| Hi-res text * | with a language and scale 2+, text from the language's hi-res fonts | restart |
| Packs * | turn each graphics / hi-res pack from the settings on or off | restart |
| Keyboard..., Gamepad... | pick a button, then press the key or gamepad button for it (Delete = none); "Reset to defaults" | now |
| Restart the game | like switching the console off and on (the save is kept) | - |
| Open the save folder | | - |
| Quit | saves first | - |

Changes are written to the settings file straight away. A restart keeps your save: the
game's save memory is written to the save file first.

## Settings file and command line

`cf2.ini` in the per-user folder (below) holds every setting as `key = value`; `cf2`
writes it when a setting changes in the menu. Edit it while `cf2` is not running.

```
rom = /Users/me/Games/cf2.ngc
lang = ja                # ja, a code (lang/<code>.json) or a .json path
gfx = /path/to/pack      # graphics packs (repeat the line); gfx_off = keeps one listed but off
hires = /path/to/pack    # hi-res packs; hires_off = ...
scale = 4                # 1-8
filter = none            # none | nearest | epx
fit = integer            # integer | aspect
fullscreen = off
vsync = on
volume = 100
readable_code = off
hires_text = on
bios_lang = ja           # the console's language setting (the game shows Japanese either way)
key.a = Z                # SDL key names, comma-separated for more than one
pad.a = a                # SDL gamepad button names
```

Command-line options override the file for one run (the ROM is remembered):
`--rom PATH`, `--lang ja|CODE|FILE.json`, `--gfx PACK`, `--hires PACK` (repeat; they
replace the file's list for this run), `--scale N`, `--filter none|nearest|epx`,
`--fit integer|aspect`, `--fullscreen`/`--windowed`, `--vsync`/`--no-vsync`,
`--volume N`, `--bios-lang ja|en`, `--readable`/`--original`,
`--hires-text`/`--no-hires-text`. Others: `--home DIR` (use DIR instead of the per-user
folder, for example a portable folder on a USB stick; also `CF2_HOME`), `--save PATH`
(use this save file), `--no-save`, `--paths` (print where things are), `--help`.

## Packs

- **Language files** (`lang/*.json`): choose one in the menu or with `--lang`. Dropping a
  language `.json` on the window also selects it. Included translations: `lang/en.json`
  (English) and `lang/ko.json` (Korean), each with its picture pack in `lang/gfx/<code>/`
  for the lettering drawn as pictures. The other files (`sample-en`, `sample-ko`,
  `names-*`) are layout samples with made-up text. How to make a language: `docs/l10n.md`.
- **Graphics packs** (`--gfx`, or a language's `"graphics"`): replace text drawn as
  pictures (title, signs, buttons); `docs/text-graphics.md`.
- **Hi-res packs** (`--hires`, or a language's `"hires"`): upscaled art for the hi-res
  renderer; `docs/upscale.md`. Packs are made from your own cartridge with the tools in
  `tools/hires/` and are not part of this project.

Packs never change the game itself, only what is drawn.

## Saves

The game's save memory (the cartridge's flash) is kept in one file per cartridge image,
named by the image's CRC-32, in the per-user folder:

| OS | Folder (settings `cf2.ini`, log `cf2.log`, saves in `saves/`) |
|---|---|
| macOS | `~/Library/Application Support/cvs-cf2-decomp/cf2/` |
| Linux | `$XDG_DATA_HOME/cvs-cf2-decomp/cf2/` (usually `~/.local/share/cvs-cf2-decomp/cf2/`) |
| Windows | `%APPDATA%\cvs-cf2-decomp\cf2\` |

`cf2 --paths` prints them. For Card Fighters 2 Expand Edition (Japan) the file is
`saves/CCBCFDA7.sav`.

- When the game saves (SAVE in its menu, or its own automatic saves), `cf2` writes the
  file about two seconds after the game has finished writing, and again when you quit
  or restart. A save is never written halfway: the new file is written next to the old
  one, flushed to disk and then renamed over it, so a crash or power cut leaves either
  the old save or the new one. The previous save is kept as `CCBCFDA7.sav.bak`; if the
  main file is ever damaged, `cf2` loads the `.bak` and says so in the log.
- Quitting while the game is in the middle of saving: `cf2` lets the game finish (up to
  five seconds, with no buttons pressed) before it writes the file.
- The format is the project's flash save format, the same as `ngpc-play --save`,
  `ngpc-run --save` and `cf2-verify --save` write, so those files can be copied into
  `saves/` (rename to `CCBCFDA7.sav`) or used with `cf2 --save PATH`.
- To start over, quit `cf2` and move the `.sav` (and `.sav.bak`) somewhere else.

## Timing and fast-forward

The game runs at the console's own speed, 59.95 frames per second, by the clock,
whatever your display does (60, 120 or 144 Hz, VSync on or off). On a 60 Hz display with
VSync one frame is shown twice about every 20 seconds; that is the 59.95/60 difference.
Sound stays in sync: `cf2` adjusts its playback speed by at most 0.5% (not audible)
instead of letting it drift. Hold Tab (right shoulder) to fast-forward; sound is off
while you do.

## Troubleshooting

- **"This ROM is not the one this cf2 was built from"**: `cf2` was built from another
  file (or another dump). Use the same file you gave `-DCF2_ROM` when building, or
  rebuild with yours. `--interpreter` runs any NGPC image slowly through the CPU
  interpreter (no languages).
- **"language ... not found"**: the language files are looked for in `lang/` under the
  folders `cf2 --paths` lists. Install with `cmake --install`, run from the build folder,
  or give a path: `--lang path/to/file.json`.
- **Nothing happens / it quits at once**: read `cf2.log` in the per-user folder; it holds
  every message of the last run. On Windows, messages also show in the console when you
  start `cf2.exe` from one.
- **No sound**: the log says `no audio: ...` when SDL found no output device. Check the
  volume in the menu.
- **Gamepad does nothing**: the log says `gamepad connected: NAME` when SDL sees it. A
  pad SDL does not know needs a mapping: set `SDL_GAMECONTROLLERCONFIG` (SDL's
  documentation), or rebind in Menu > Gamepad.
- **Blurry picture**: set Fit to `integer`, or pick a Scale that fits your window; the
  picture is drawn sharp when it covers whole screen pixels and smoothed otherwise.
- **Choppy on a slow machine**: set Filter to `none` (the hi-res renderer is off then).
- **Reset all settings**: quit and delete or rename `cf2.ini`; the save is not touched.

## Tested where

macOS on Apple silicon, Linux x86-64 and arm64, and Windows x86-64, all from one Mac:
Linux and Windows in containers (x86-64 under Rosetta, Windows under Wine), every run
scripted and without a screen (SDL's dummy video and audio drivers: the menu, key
rebinding, dropped files, saves and language restarts were driven by scripted key
presses and checked with screenshots). Since then, real Windows x86-64 with MSYS2 GCC
16.2: built, all checks passed, the first battle played by hand, with a gamepad. Not yet:
gamepads on macOS and Linux, Linux on a real desktop, the game built with MSVC. Every push
is also built and tested without the ROM on GitHub's runners: Linux x86-64 (GCC, clang) and
arm64, Windows (MSVC, and mingw-w64 under Wine) and macOS arm64. Details:
`docs/notes-platforms.md`.
