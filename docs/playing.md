# Playing Card Fighters 2 with cf2

`cf2` runs *SNK vs. Capcom: Card Fighters 2 Expand Edition* (Neo Geo Pocket Color,
2001) as a native program on macOS, Linux and Windows. This page is for players. How to
build is in `docs/building.md`; translators read `docs/l10n.md`.

## What you need

- **Your own cartridge image** of *Card Fighters 2 Expand Edition* (Japan), a `.ngc` file
  of 2,097,152 bytes, CRC32 `CCBCFDA7`. This project contains no game assets: `cf2` reads
  the game's pictures, text, cards, music and sound from that file while it runs. `cf2`
  holds the game's code, recompiled to C++ (`src/recompiled/`), and checks that the file
  has the same code bytes; another dump, region or a patched image is refused.
- `cf2` itself: a download (below), or a build of your own.
- Optional: a gamepad (anything SDL3 knows: Xbox, PlayStation, Switch Pro, most USB pads).

## Download

Packages for Windows (x64), macOS (Apple silicon) and Linux (x64, arm64) are on the
[Releases](https://github.com/cthedark/svc-cf2-decomp/releases) page; every commit's builds are also attached to its run
on the Actions tab. Each holds `bin/cf2` (`bin\cf2.exe`), `share/cf2/` (languages,
picture packs, fonts), this guide and a `README.txt`. Unpack it anywhere and start
`bin/cf2`.

- Windows: a single static `.exe`, no installer and no DLLs.
- macOS: not signed or notarized. Before the first start, run
  `xattr -dr com.apple.quarantine .` in the unpacked folder.
- Linux: needs a distribution as new as Ubuntu 24.04 (glibc 2.39); X11 or Wayland and
  ALSA or PulseAudio are loaded at run time.

## Build, install, run

Requirements per OS and the details are in `docs/building.md`. In short:

macOS (Homebrew):

```
brew install cmake sdl3
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew
cmake --build build -j8
cmake --install build --prefix "$HOME/Games/cf2"
"$HOME/Games/cf2/bin/cf2"
```

Linux (Ubuntu 24.04; SDL3 is downloaded and built by CMake):

```
sudo apt-get install build-essential cmake ninja-build libasound2-dev libpulse-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev libegl-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix "$HOME/.local"
~/.local/bin/cf2
```

Windows (Visual Studio 2022, from a Developer Command Prompt):

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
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

Start `cf2`. Then either drop your `.ngc` file on the window, press O (or Enter, or
click) to choose it in a file dialog, or start it once with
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
| Shader | `none`, or a picture shader: CRT, LCD or scanlines (see [Shaders](#shaders)) | now |
| Shader settings... | the shader's own settings (scanline strength, mask, gamma...); "Reset to defaults" | now |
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
shader = none            # none | crt-hyllian | crt-lottes | lcd3x | dot | scanlines-sine-abs | NAME | a .glsl/.glslp path
shader_param.crt-hyllian.MASK_INTENSITY = 0.3   # a shader setting (Menu > Shader settings writes these)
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
`--shader none|NAME|FILE`,
`--fit integer|aspect`, `--fullscreen`/`--windowed`, `--vsync`/`--no-vsync`,
`--volume N`, `--bios-lang ja|en`, `--readable`/`--original`,
`--hires-text`/`--no-hires-text`. Others: `--home DIR` (use DIR instead of the per-user
folder, for example a portable folder on a USB stick; also `CF2_HOME`), `--save PATH`
(use this save file), `--no-save`, `--paths` (print where things are), `--help`.

## Shaders

A shader redraws the picture as it is enlarged to the window, to look like the
screens these games were made for. Choose one in Menu > Shader (or `--shader NAME`);
Menu > Shader settings changes its look while the game runs. Bundled
(third_party/shaders/, from RetroArch's
[glsl-shaders](https://github.com/libretro/glsl-shaders); MIT or public domain):

| Shader | Looks like |
|---|---|
| `crt-hyllian` | a CRT: scanlines that thicken in bright areas, a phosphor mask (Shader settings > PHOSPHOR LAYOUT picks the mask) |
| `crt-lottes` | an arcade CRT: curved glass, shadow mask, glow |
| `lcd3x` | an LCD: red/green/blue subpixels and the gaps between pixels |
| `dot` | a handheld LCD: round dots, softly lit |
| `scanlines-sine-abs` | dark lines between the picture's lines, nothing else |

Tips:

- Shaders look their best with a large picture: Fit `integer` at 4x or more, or
  fullscreen. They draw at the window's resolution, so they cost the graphics card,
  not the game.
- They work on the picture the game draws, so with Filter `none` they see the
  console's 160x152 lines. With the hi-res renderer on (Filter `nearest`/`epx`, hi-res
  packs, or a language's hi-res text) the picture has Scale x more lines, and a CRT's
  scanlines get that much finer; Scale 2 keeps them close to the console's.
- Shaders need OpenGL 2.1. Choosing one switches `cf2` to SDL's OpenGL renderer (on
  Windows SDL normally uses Direct3D); `none` keeps the current renderer until the
  next start. If OpenGL or the shader fails, a message says so, the log has the
  details, and the picture is drawn without the shader.
- More shaders: put single-pass RetroArch **GLSL** shaders (`.glsl`, or a `.glslp`
  preset with `shaders = 1`) in the `shaders` folder of the per-user folder
  (`cf2 --paths`); they appear in the menu by file name. Multi-pass presets and slang
  (`.slang`) shaders are not supported yet. Most of
  [glsl-shaders](https://github.com/libretro/glsl-shaders) `crt/`, `handheld/` and
  `scanlines/` single-pass shaders work, for example `zfast_crt`, `crt-pi`, `crt-geom`,
  `crt-easymode`, `lcd1x`, `zfast_lcd` (those are GPL, which is why they are not
  bundled).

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

- **"Not the ROM cf2 needs"**: the file is not the Japanese *Expand Edition* that
  `src/recompiled/` was made from (a different dump, region, or a patched or translated
  image). Check it with `tools/rominfo.py`: CRC32 `CCBCFDA7`. `--interpreter` runs any
  NGPC image through the CPU interpreter (no languages).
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
- **Choppy on a slow machine**: set Filter to `none` (the hi-res renderer is off then),
  and Shader to `none` or a light one (`scanlines-sine-abs`, `lcd3x`).
- **"shader ...: does not compile"**: the log has the GLSL compiler's message. Shaders
  written for OpenGL ES or GLSL 1.30+ may not compile on macOS, which only has OpenGL
  2.1 for SDL's renderer.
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
