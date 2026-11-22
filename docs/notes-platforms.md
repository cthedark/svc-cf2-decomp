# Platform notes (portability of the build, the runtime and the generated code)

A dated evidence log for building and running on macOS, Linux and Windows. Each claim
gives the method and a confidence: **confirmed** (checked by running it), **likely**
(follows from reading the code or the documentation, not separately tested), **guess**
(chosen, not checked). Corrections go below the original entry; nothing is deleted.
How to build: `docs/building.md`.

## 2026-11-21

### What was run, and how

Host: Apple M3 Pro, macOS 26.7.3, CMake 4.4.4, Apple clang 21.0.0. No x86-64 or
Windows hardware was available. Other platforms ran as follows (method; confidence of
"this platform was exercised" in brackets):

| Platform | Compiler | How it ran | |
|---|---|---|---|
| macOS arm64 | Apple clang 21.0.0 | natively | confirmed |
| macOS x86-64 | Apple clang 21.0.0, `-DCMAKE_OSX_ARCHITECTURES=x86_64` | Rosetta 2 (binaries checked with `file`: `Mach-O 64-bit executable x86_64`; build-time `cf2-recomp` also ran translated) | confirmed under Rosetta |
| Linux arm64 | GCC 13.3.0, GCC 15.3.0 | Docker Desktop 29.2 (Linux 6.12 VM), `ubuntu:24.04` and `gcc:15` images | confirmed |
| Linux x86-64 | GCC 13.3.0, clang 18.1.3 (libstdc++ 14) | Docker `--platform linux/amd64`; the VM runs x86-64 code through Rosetta for Linux (`/proc/cpuinfo`: "VirtualApple") | confirmed under Rosetta, not on real x86-64 |
| Windows x86-64 | mingw-w64 GCC 13 (posix threads) | cross-compiled in a linux/amd64 container; every `.exe` (the build-time `cf2-recomp.exe`, ctest, `cf2-verify.exe`) ran under Wine 9.0 | confirmed under Wine, not on Windows |
| Windows x86-64 | MSVC 2022 | not run: no MSVC on this machine (installing it needs a GUI installer; the scripted MSVC download needs accepting Microsoft's license) | CI only (`.github/workflows/build.yml`), not run yet |

The images hold only toolchains (`work/plat/docker/Dockerfile.*`, not committed). The
project was mounted read-only, the ROM directory read-only, and each build wrote to
its own `work/build-*` directory on the host. No ROM data or generated code went into
an image.

Test builds used a snapshot of `git HEAD` plus this worker's changes
(`work/plat/make_snapshot.py`, which reads the tree with `git archive` and leaves the
index alone), because other workers were editing `src/` at the same time.

### Lockstep and ctest results

All rows: `cf2-verify --frames 47400 --input tests/inputs/story_duel.txt` (full script)
and `--frames 51040 --input tests/inputs/deck_save.txt` (full script, no save file),
default build (`-DCF2_ROM=...`, no extra function lists, `-O1` generated code).
Confidence: confirmed (each line read from the run's log, `work/plat/*.log`).

| Platform / compiler | Tail calls | Fiber | ctest | story_duel 47,400 | deck_save 51,040 |
|---|---|---|---|---|---|
| macOS arm64, Apple clang | musttail | aarch64 asm | 7/7 (before the synthetic test existed); 8/8 in the ROM-less build | LOCKSTEP OK | LOCKSTEP OK |
| macOS arm64, Apple clang, `CF2_TAIL_CALLS=TRAMPOLINE` | trampoline | aarch64 asm | 8/8 | LOCKSTEP OK | LOCKSTEP OK |
| macOS x86-64 (Rosetta), Apple clang | musttail | x86-64 System V asm | 8/8 | LOCKSTEP OK | LOCKSTEP OK |
| Linux arm64, GCC 13.3 | trampoline | aarch64 asm | 8/8 | LOCKSTEP OK | LOCKSTEP OK |
| Linux arm64, GCC 15.3 | musttail | aarch64 asm | 8/8 | LOCKSTEP OK | LOCKSTEP OK |
| Linux x86-64 (Rosetta), GCC 13.3 | trampoline | x86-64 System V asm | 7/7; 8/8 after a rebuild that added `recomp_synth` | LOCKSTEP OK | LOCKSTEP OK |
| Linux x86-64 (Rosetta), clang 18.1 | musttail | x86-64 System V asm | 8/8 | LOCKSTEP OK | LOCKSTEP OK |
| Windows x86-64 (Wine), mingw-w64 GCC 13 | trampoline | Windows Fibers | 7/7; 8/8 after a rebuild that added `recomp_synth` | LOCKSTEP OK | LOCKSTEP OK |

The rows above were built from `git HEAD` plus this worker's changes. The live tree
(with other workers' unfinished `src/game/` overrides, timing changes and new tests)
was checked at the end; see "Live tree check" below.

- Every platform that ran it executed exactly the same game: story_duel native
  821,610,057 instructions (99.597%), fallback 3,322,089, interrupts 149,189, calls
  3,177,131; deck_save native 883,986,839 (99.598%). Same numbers in all eight rows
  of the table (both tail-call modes, all four fiber setups). So the interpreter and
  the machine model are deterministic across these compilers and CPUs for these
  scripts. Confidence: confirmed.
- One earlier Linux x86-64 run showed different counts (818,768,885). Cause: that build
  directory had first been built from the live tree (another worker's newer
  `src/ngpc/machine.cpp`); `git archive` gives files their commit time, so Ninja kept
  the newer objects. A fresh directory gave the numbers above. The snapshot script now
  sets every file's time to "now". Confidence: confirmed (RAM dumps of
  `ngpc-run --oracle-dump` first differed at 0x4FFC, written from the raster register
  0x8008, which the live tree computes differently; the live tree check below gives
  the same 818,768,885 on all three platforms).
- Generated code is byte-identical on every host: `diff -r` of `<build>/generated/`
  (48 units, 26 MB) between macOS arm64 and macOS x86-64, Linux arm64 GCC 15, Linux
  x86-64 GCC 13 and clang 18, and the Windows `cf2-recomp.exe` under Wine: no
  differences. So a host build of `cf2-recomp` can generate code for a cross build
  (`CF2_RECOMP_EXECUTABLE`). Confidence: confirmed.
- Timings (story_duel, interpreter / recompiled): macOS arm64 46.4 s / 22.7 s; macOS
  x86-64 under Rosetta 75.8 s / 45.5 s; Linux x86-64 GCC 13 under Rosetta 84.2 s /
  50.3 s. Rosetta numbers say nothing about native x86-64 speed.
- Deepest fiber stack use in the full story_duel run (`CF2_FIBER_STACK_STATS=1`):
  3,464 bytes (macOS arm64, musttail), 3,560-3,720 bytes (arm64 trampoline, macOS and
  Linux), 3,304 bytes (Linux x86-64 GCC 13, trampoline), 3,112 bytes (Linux x86-64
  clang 18), of 64 MiB. Confidence: confirmed.
- `cf2` (SDL3 window) smoke test, `--frames 300` with SDL's dummy video and audio
  drivers: macOS x86-64 and Windows (Wine) both exit 0 after the same 5,172,298 native
  instructions. Interactive play was not tested on any non-macOS-arm64 platform.

### Tail calls between generated routines

Generated code jumps from one routine to another's entry (`jp` to a routine entry, and
the re-dispatch at the end of each routine's entry `switch`). It used to emit
`CF2_MUSTTAIL return f(c, pc);`, which on a compiler without a guaranteed tail call is
an ordinary call: every such jump would leave a C++ frame behind.

- Now the generator emits `CF2_TAIL(f, pc);` and `src/recomp_rt/rt.h` picks one of:
  - **musttail**: `[[clang::musttail]] return f(c, pc)` (or `[[gnu::musttail]]`), when
    `__has_cpp_attribute` reports it: clang, Apple clang, clang-cl, GCC 15+.
  - **trampoline**: `return R::tail(c, &f, pc)` records the target in the `Runtime`
    and returns; every non-tail call of a generated routine goes through
    `R::invoke()`, which runs recorded targets until none is left. MSVC, GCC <= 14,
    anything else.
  The order of execution is the same: nothing runs between the routine's return and
  the next routine, and every place that calls a generated routine (`R::call`,
  `R::run_at`, the interpreter fallback's hand-over in `run_frames`) uses `invoke`.
  `-DCF2_TAIL_CALLS=TRAMPOLINE` forces the trampoline on clang (to test it);
  `MUSTTAIL` makes a compiler without it an error. Method: code. Confidence: confirmed
  by lockstep in both modes (table above).
- Which mode a compiler got (printed by `cf2-fiber-test`): Apple clang 21 musttail,
  clang 18 musttail, GCC 15.3 musttail, GCC 13.3 trampoline, mingw-w64 GCC 13
  trampoline. Confidence: confirmed. MSVC: trampoline (likely: it has neither
  attribute).
- The risk is real. A demonstration build (scratch copy only) with plain
  `return f(c, pc)` tail jumps and the generated code at `-O0` (no sibling-call
  optimisation, like a compiler that does not guarantee it) crashed with SIGSEGV
  (exit 139) within 600 frames of the synthetic test below; after 20 frames it already
  used 3,914,872 bytes of fiber stack. The same test used 664 bytes with musttail and
  872 bytes with the trampoline (generated code also at `-O0`). Confidence: confirmed.
- Cost: lockstep results are identical; on macOS arm64 the trampoline build ran the
  recompiled side of story_duel in 23.60 s against 22.66 s with musttail (one run
  each, same sources; not a benchmark). Confidence: likely.

### Fiber (src/recomp_rt/fiber.cpp)

- Backends: Windows (MSVC, clang-cl, mingw-w64) use the Fibers API; aarch64 and x86-64
  elsewhere use the assembly switch (AAPCS64 / System V); other targets or
  `-DCF2_FIBER_UCONTEXT=1` use ucontext. The x86-64 assembly is System V only: Win64
  also needs rdi, rsi, xmm6-xmm15 and the TIB stack fields saved, which is why Windows
  never uses it. Method: code. Confidence: confirmed for the four backends that ran
  (aarch64 on macOS and Linux, x86-64 on macOS and Linux, Windows Fibers under Wine);
  ucontext was confirmed on macOS earlier (`docs/notes-recomp.md`).
- Windows: `CreateFiberEx(64 KiB commit, 64 MiB reserve, FIBER_FLAG_FLOAT_SWITCH)`.
  `CreateFiber(n)` treats n as the commit size, so it committed all 64 MiB up front.
  Method: Microsoft's documentation of `CreateFiber`/`CreateFiberEx`. Confidence: likely
  (Wine ran it; Wine's memory accounting is not Windows').
- x86-64 entry alignment: the fiber starts by `ret` into `cf2_fiber_start` with RSP
  16-byte aligned, and `call *%rbx` gives the entry function RSP+8 = 0 mod 16 as the
  ABI requires. `cf2-fiber-test` checks a 16-aligned local on the fiber. Confidence:
  confirmed (macOS and Linux x86-64).
- `CF2_FIBER_STACK_STATS=1` pre-fills the stack (assembly and ucontext backends) and
  the destructor prints the deepest use. macOS `makecontext()` clears the whole stack
  (a probe found every byte 0 right after it), so the ucontext backend fills after
  `makecontext()` and leaves the top 4 KiB alone. Windows: not measured. A first
  version read the committed pages with `VirtualQuery`; under Wine it reported
  67,100,672 bytes after a 16 MB recursion (Wine commits the whole reservation), so
  it was removed. Confidence: confirmed.
- `cf2-fiber-test` (ctest `fiber`, no ROM): 200,001 switches with live integer and
  floating-point values on both sides, 100 C++ exceptions thrown and caught on the
  fiber across switches, a 16,000-frame (about 16 MB) recursion on the fiber.
  Passed on every platform in the table, and also for ucontext
  (`-DCF2_FIBER_UCONTEXT=1`) on macOS arm64, macOS x86-64, Linux arm64 and Linux
  x86-64 (16.4-16.6 MB deepest use reported). ucontext has not run a lockstep on
  Linux. Confidence: confirmed.
- Linux x86-64 and CET: Ubuntu's GCC defaults to `-fcf-protection=full` (`__CET__` = 3),
  which marks objects shadow-stack compatible; the assembly switch changes RSP without
  touching the shadow stack, so a process with shadow stacks enabled would fault on
  the first switch. `cmake/portability.cmake` builds `fiber.cpp` with
  `-fcf-protection=branch`; the linker ANDs the marks, so `cf2-verify` is marked IBT
  only (`readelf -n`: runtime.cpp.o "IBT, SHSTK", fiber.cpp.o "IBT", cf2-verify "IBT").
  Confidence: confirmed (marks); that glibc then leaves shadow stacks off: likely.

### Synthetic cartridge test (ctest `recomp_synth`, no ROM)

`cf2-synth-rom` (src/recomp_rt/synth_rom.cpp) writes a 4 KiB cartridge of our own
code: init (`ei 0`, `jp A`); A (`inc 1,WA`, `ld (0x4000),WA`, `call B`, `jp C`); B
(`ld B,3`, a `djnz` loop, `inc 1,BC`, `ret`); C (`inc 1,XDE`, `jp A`). The build runs
`cf2-recomp` on it, compiles the generated code and links `cf2-verify-synth` (the
same `cf2-verify` source); ctest runs 600 frames of lockstep. VBlank interrupts run
through the HLE BIOS stubs, so the interpreter fallback and interrupt entry are
exercised too. Encodings were checked with the project's own decoder (the
`// text` comments `cf2-recomp` writes: `ei 0x00`, `jp 0x200050`, `djnz B,0x200072`,
...). Result: LOCKSTEP OK, 13,761,539 native instructions, 917,436 calls, 600
interrupts, on macOS arm64 (musttail; 664 bytes of fiber stack), Linux x86-64 GCC 13
(trampoline; 1,960 bytes) and Windows/Wine mingw-w64 (trampoline, Windows Fibers),
and in every build that ran ctest after it was added. Confidence: confirmed. This is
what lets CI (no ROM) compile and run generated code with MSVC.

### Compiler fixes and workarounds

- libstdc++ 13/14 (GCC, and clang on Linux): `src/cpu/tlcs900/tlcs900.cpp` uses
  `std::begin`/`std::end` without `<iterator>`, and `dasm900.cpp` the comparator form
  of `std::lower_bound` without `<algorithm>`; libc++ and (likely) MSVC's STL include
  them indirectly. GCC 13: "no matching function for call to 'begin(PAIR [4])'";
  clang 18 with libstdc++ 14: "no matching function for call to 'lower_bound'".
  `src/cpu/` belongs to another worker, so `cmake/portability.cmake` force-includes
  both headers for the `tlcs900` target (GCC/clang only). The real fix is two
  `#include` lines in those files; then the workaround can go. Confidence: confirmed.
- MSVC / clang-cl: `/bigobj` (the generated units hold up to 1,000 functions and
  1.8 MB of source; C1128 otherwise), `/utf-8`, `_CRT_SECURE_NO_WARNINGS`, `NOMINMAX`,
  `/wd4102` (unreferenced labels) for generated code. Confidence: likely (not run).
- mingw-w64: `-Wa,-mbig-obj` (PE/COFF section limit, the GNU spelling of `/bigobj`)
  and `-static` for executables so they run without the mingw DLLs. Confidence:
  confirmed (built and ran under Wine).
- Largest generated function (story build): `f_21F6A8`, 989 `case` labels, 10,616
  lines. MSVC documents its switch-label limit as bounded by memory. Whether MSVC
  compiles 26 MB of this in reasonable time is unknown. Confidence: guess.
- Warnings seen and left alone (not in owned files): `src/ngpc/t6w28.cpp:206`
  signed/unsigned comparison (clang and mingw GCC); mingw's own `intrin-impl.h`
  `-Warray-bounds` through `windows.h`. No warnings from the runtime or generated code
  with GCC 13/15 or clang 18.

### SDL3

`cmake/sdl3.cmake`: an installed SDL3 config package is used when found; otherwise
(CMake 3.24+, `NGPC_FETCH_SDL3=ON`, the default) SDL3 3.4.18 is downloaded from the
libsdl-org release (SHA-256 pinned) and built static, and `OVERRIDE_FIND_PACKAGE`
makes the later `find_package(SDL3)` in `src/recomp/recomp.cmake` find it too.
Confirmed on Linux arm64 GCC 13 (ngpc-play and cf2 linked), macOS x86-64 (Homebrew's
arm64 SDL3 ignored with `-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew`) and mingw-w64.

### Cross builds

`cmake/toolchains/mingw-w64-x86_64.cmake` sets Wine as `CMAKE_CROSSCOMPILING_EMULATOR`
when it is installed; CMake then runs `cf2-recomp.exe`, `cf2-synth-rom.exe` and the
tests through it. Without an emulator, `-DCF2_RECOMP_EXECUTABLE=<host cf2-recomp>`
generates the code (confirmed: Linux x86-64 `cf2-recomp` into a mingw build; output
identical) and the `recomp_synth` test is skipped with a message.

### Live tree check

At the end, the working tree as it was then (other workers' `src/game/` overrides,
`override.cpp`, timing changes in `src/cpu/` and `src/ngpc/`, new tests) was built
with `-DCF2_ROM` and checked on three platforms. macOS arm64 used the tree in place;
the containers used a copy (`work/plat/copy_live.py`). Confidence: confirmed.

| Platform | Tail calls | ctest | story_duel 47,400 | deck_save 51,040 |
|---|---|---|---|---|
| macOS arm64, Apple clang | musttail | 12/12 | LOCKSTEP OK | LOCKSTEP OK |
| Linux x86-64 (Rosetta), GCC 13.3 | trampoline | 12/12 | LOCKSTEP OK | LOCKSTEP OK |
| Windows x86-64 (Wine), mingw-w64 GCC 13 | trampoline | 12/12 | LOCKSTEP OK | LOCKSTEP OK |

All three again executed the same game: story_duel native 818,768,885 (99.594%),
deck_save native 881,145,668 (99.595%). The numbers differ from the HEAD rows above
because the live tree changed the machine's timing. Generated code was again
byte-identical across the three hosts.

### Untested

- MSVC (cl.exe) and clang-cl: nothing compiled or ran. The CI workflow builds with
  MSVC but has not been run (nothing was pushed). Its first run is the first MSVC
  compile of this code.
- Real Windows (Wine is not Windows), real x86-64 CPUs (Rosetta translated all x86-64
  runs), Linux on real hardware, Windows on arm64, Linux distributions other than
  Ubuntu 24.04 and Debian (gcc:15 image).
- Interactive play (window, input, audio) anywhere except macOS arm64.
- Lockstep with the ucontext backend on Linux (only `cf2-fiber-test` ran there).
- The `rosetta error: invalid gdt selector index 5` line that Rosetta printed once
  while Wine ran `cf2-recomp.exe` during a build: the tool finished and its output was
  identical to the macOS one, so it was harmless there; cause not investigated.
