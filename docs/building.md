# Building on macOS, Linux and Windows

What each platform needs, the commands, and how to check a build. What has actually
been run where, with evidence: `docs/notes-platforms.md`. For players (running `cf2`,
its menu, settings and saves): `docs/playing.md`.

## Requirements

- CMake 3.20 or newer (3.24+ to let CMake download SDL3 when it is not installed).
- A C++20 compiler. Run so far: Apple clang 21, clang 18, GCC 13 and 15, mingw-w64
  GCC 13 and 16 (MSYS2), MSVC 2022 (17.14, in CI: everything that needs no ROM). Written
  for, not yet run: clang-cl.
- SDL3 for the windowed apps (`ngpc-play`, `cf2`). Optional: without it, and with
  `-DNGPC_FETCH_SDL3=OFF`, only the windowed apps are skipped. A downloaded SDL3 is
  built static, so the programs need no SDL library at run time; a Homebrew or
  distribution SDL3 is linked as a shared library.
- No ROM to build. `cf2` and the tools that run the game compile from the game's
  recompiled code committed in `src/recompiled/`; they need the ROM only to run. Your ROM
  (`-DCF2_ROM=...`) is needed only to regenerate that code (below).

## Options

| Option | Default | What it does |
|---|---|---|
| `CF2_BUILD_GAME` | ON | Build `cf2`, `cf2-verify` and the other tools that run the game, from `src/recompiled/`. OFF: only the tools, runtime and tests. |
| `CF2_ROM` | empty | Regenerate the game's C++ from this cartridge instead of using `src/recompiled/`, and check that the two match (ctest `recompiled_current`). |
| `NGPC_BUILD_PLAY` | ON | Build `ngpc-play` (needs SDL3). |
| `NGPC_FETCH_SDL3` | ON | If SDL3 is not installed, download SDL3 3.4.18 (SHA-256 pinned) and build it static. |
| `CF2_TAIL_CALLS` | AUTO | Tail jumps between generated routines: `AUTO` (musttail if the compiler guarantees it, else a trampoline), `MUSTTAIL` (fail without it), `TRAMPOLINE` (always). |
| `CF2_RECOMP_EXECUTABLE` | empty | Cross builds: a host `cf2-recomp` to run at build time instead of the one being built. |
| `CF2_GEN_UNITS`, `CF2_GEN_OPT`, `CF2_READABLE`, `CF2_EXTRA_FUNCTIONS` | 48, `-O1`, OFF, empty | Generated code; see `docs/notes-recomp.md`. |

Environment: `CF2_FIBER_STACK_STATS=1` makes the recompiled CPU's fiber report its
deepest stack use when it is destroyed (stderr; not measured on Windows).

## macOS (arm64)

```
brew install cmake sdl3
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew [-DCF2_ROM="rom/<your rom>.ngc"]
cmake --build build -j8
(cd build && ctest --output-on-failure)
```

## macOS (x86-64: Intel Macs, or an x86-64 build on Apple silicon run with Rosetta 2)

On an Intel Mac, the arm64 steps work as they are (Homebrew lives in `/usr/local`).
On Apple silicon, build for x86-64 and keep CMake away from Homebrew's arm64 SDL3; SDL3
is then fetched and built for x86-64:

```
cmake -S . -B work/build-mac-x64 -DCMAKE_OSX_ARCHITECTURES=x86_64 \
      -DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew [-DCF2_ROM=...]
cmake --build work/build-mac-x64 -j8
(cd work/build-mac-x64 && ctest --output-on-failure)   # x86-64 binaries run under Rosetta
```

## Linux (x86-64 or arm64)

Ubuntu 24.04 (no SDL3 package; CMake fetches it, and SDL needs the X11/Wayland/audio
headers to have those backends):

```
sudo apt-get install build-essential cmake ninja-build \
  libasound2-dev libpulse-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
  libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev libegl-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DCF2_ROM=...]
cmake --build build
(cd build && ctest --output-on-failure)
```

Distributions with an SDL3 package (`libsdl3-dev` or similar) need no download. Use
`CC=clang CXX=clang++` for clang.

## Windows (x86-64), MSVC

Visual Studio 2022 with "Desktop development with C++" and CMake (bundled with VS, or
cmake.org). From a Developer Command Prompt or any shell with `cmake` on the PATH:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 [-DCF2_ROM="rom/<your rom>.ngc"]
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
build\Release\cf2-verify.exe --rom "rom\<your rom>.ngc" --frames 47400 --input tests\inputs\story_duel.txt
```

SDL3 is fetched unless you point CMake at an installed one (`-DSDL3_DIR=...` or
vcpkg). MSVC has no guaranteed tail call, so the generated code uses the trampoline
(`CF2_TAIL_CALLS=AUTO`). clang-cl (`-T ClangCL`) gets musttail.

CI (`windows-x64-msvc`, VS 2022 17.14) builds and tests everything that needs no ROM
with MSVC on every push, including `recomp_synth` (generated code, trampoline, lockstep).
Not run yet: an MSVC build with your ROM (`cf2.exe`, `cf2-verify`) and clang-cl. One
MSVC quirk to know when writing tests: it decodes `\uXXXX` escapes even inside raw
string literals `R"(...)"`, so JSON input that must keep its escapes (a surrogate pair,
for instance) is written as an ordinary string literal.

## Windows (x86-64), MSYS2 UCRT64 (native GCC)

With MSYS2 installed (default `C:\msys64`; set `MSYS2_ROOT` otherwise), double-click
`tools\windows\build.cmd`. It installs `cmake` and `ninja` into UCRT64 with pacman if they
are missing, builds into `work\build-win`, installs to `work\cf2-windows`, then runs
`ctest`. With a ROM in `rom\` (the first `*.ngc`) it also regenerates the code from it,
checks `src/recompiled` (ctest `recompiled_current`) and runs both `cf2-verify` scripts. Log:
`work\build-win.log`. Game: `work\cf2-windows\bin\cf2.exe` (static; no DLLs needed). By
hand, from a UCRT64 shell: `tools/windows/build-msys2.sh`. First run: GCC 16.2, 2026-11-24.

## Windows (x86-64), mingw-w64 cross build from Linux or macOS

```
cmake -S . -B work/build-win -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake [-DCF2_ROM=...]
cmake --build work/build-win
```

With Wine installed, the toolchain file makes it the cross-compiling emulator: the
build runs `cf2-recomp.exe` through it and `ctest` runs the tests through it. Without
Wine, pass a host build of the tool, `-DCF2_RECOMP_EXECUTABLE=/path/to/cf2-recomp`
(its output is the same on every host), and copy the `.exe` files to Windows to run
them. The executables are linked statically and need no mingw DLLs.

## Installing (cf2 for players)

```
cmake --install build --prefix DIR            # add --config Release for Visual Studio builds
```

gives `DIR/bin/cf2` and `DIR/bin/ngpc-play` (`.exe` on Windows), `DIR/share/cf2/lang/`
(language files), `DIR/share/cf2/third_party/cf2mono8` and `cf2hi16` (fonts with their
licenses) and `DIR/share/doc/cf2/playing.md`. `cf2` finds `lang/` and the fonts in
`../share/cf2` next to itself, next to itself, or in the source tree (a build-folder
run), so a build folder works without installing. The installed `cf2` holds the game's
recompiled code but none of its assets: players add their own ROM. CI packages exactly
this install, without `ngpc-play` (`.github/workflows/build.yml`). On Windows, `cf2.exe` is a window program (no console window); its messages
go to `cf2.log` in the settings folder, and to the console when started from one.

## Regenerating src/recompiled

`src/recompiled/` is `cf2-recomp`'s output for your ROM with the default options (48
units, `CF2_READABLE` off, no `CF2_EXTRA_FUNCTIONS`). It changes when
`config/functions.txt`, `config/runtime_functions.txt`, `src/game/hooks.txt` or the
recompiler change. Then, with the ROM:

```
cmake -S . -B build -DCF2_ROM="rom/<your rom>.ngc"
cmake --build build --target update-recompiled
ctest --test-dir build -R recompiled_current
```

and commit the changed files with the change that caused them. Every build with
`CF2_ROM` and the default options has the ctest `recompiled_current`, which fails when
the committed copy differs from what the ROM gives (line ends are ignored, as a Windows
checkout has CRLF). The output does not depend on the host or compiler: Linux GCC and
Windows MinGW GCC wrote identical files (2026-11-30, `docs/notes-platforms.md`).

## Checking a build

- `ctest` (no ROM): the machine-model unit tests, `fiber` (the recompiled CPU's stack
  switching, exceptions and deep stacks on this platform; prints the fiber backend and
  the tail-call mode) and `recomp_synth` (the whole recompiler on a tiny cartridge of
  our own code, 600 frames of lockstep).
- With a ROM, lockstep against the interpreter on the recorded scripts. Both must print
  `LOCKSTEP OK`:

  ```
  ./build/cf2-verify --rom "rom/<your rom>.ngc" --frames 47400 --input tests/inputs/story_duel.txt
  ./build/cf2-verify --rom "rom/<your rom>.ngc" --frames 51040 --input tests/inputs/deck_save.txt
  ```

- The hi-res renderer's exactness (0 pixels may differ):

  ```
  ./build/cf2-hires-check --rom "rom/<your rom>.ngc" --input tests/inputs/story_duel.txt --check cycle --frames 3000
  ```

- `cf2` itself without a screen (SDL's dummy drivers): play the `deck_save` script as fast
  as possible with a throw-away settings folder; it must write a save identical to the
  one `ngpc-run --input tests/inputs/deck_save.txt --frames 51040 --save PATH` writes:

  ```
  SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy ./build/cf2 --home work/cf2-smoke \
      --rom "rom/<your rom>.ngc" --input tests/inputs/deck_save.txt --turbo --frames 51040
  ```

  `--ui "N:KEY,..."` presses keys at loop step N (`drop=PATH` drops a file on the window)
  and `--shot N:FILE.png` saves the window, to test the menu the same way (usage in
  `src/apps/cf2/main.cpp`).

## Linux and Windows builds on a Mac (how the results in notes-platforms.md were made)

Docker Desktop runs `linux/arm64` containers natively and `linux/amd64` through
Rosetta. Build only from a read-only mount of the project into a `work/` directory,
so no ROM data or generated code ends up in an image:

```
docker run --rm --platform linux/amd64 \
  -v "$PWD":/src:ro -v "$PWD/rom":/rom:ro -v "$PWD/work/build-linux-x64":/out \
  <image with cmake, ninja and a compiler> \
  sh -c 'cmake -S /src -B /out -G Ninja -DCMAKE_BUILD_TYPE=Release -DCF2_ROM="/rom/<your rom>.ngc" &&
         cmake --build /out && cd /out && ctest --output-on-failure'
```

For Windows, an `ubuntu:24.04` image with `g++-mingw-w64-x86-64-posix` and `wine`
runs the mingw build above, Wine included. Give the container a UTF-8 locale
(`-e LANG=C.UTF-8`): with the default C locale Wine cannot create files with non-ASCII
names, and the `app_config` test (which saves settings under a Korean file name) fails. Rosetta and Wine are not the real
platforms; see the untested list in `docs/notes-platforms.md`.
