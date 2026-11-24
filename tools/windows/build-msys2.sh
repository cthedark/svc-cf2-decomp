#!/usr/bin/env bash
# Native Windows build of cf2 with MSYS2 UCRT64 (GCC), from the user's own ROM.
# Run tools/windows/build.cmd (double-click), or this script from an MSYS2 UCRT64 shell
# in the repository root. Output: work/cf2-windows/bin/cf2.exe (keep it to yourself:
# it contains code generated from your ROM). Log: work/build-win.log.
set -uo pipefail
cd "$(dirname "$0")/../.."
mkdir -p work
exec > >(tee work/build-win.log) 2>&1

if [ "${MSYSTEM:-}" != UCRT64 ]; then
  echo "Run this in MSYS2 UCRT64 (double-click tools/windows/build.cmd)."; exit 1
fi

need=()
command -v cmake >/dev/null || need+=(mingw-w64-ucrt-x86_64-cmake)
command -v ninja >/dev/null || need+=(mingw-w64-ucrt-x86_64-ninja)
if ((${#need[@]})); then
  echo "== Installing build tools: ${need[*]}"
  pacman -S --needed --noconfirm "${need[@]}" || { echo "pacman failed"; exit 1; }
fi

shopt -s nullglob
roms=(rom/*.ngc)
if ((${#roms[@]} == 0)); then echo "No .ngc ROM in rom/"; exit 1; fi
ROM="$(cygpath -m "$PWD/${roms[0]}")"
echo "== ROM: $ROM"
command -v python3 >/dev/null && python3 tools/rominfo.py "$ROM" | grep sha1

BUILD=work/build-win
STAGE=work/cf2-windows
echo "== Configure"
cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCF2_ROM="$ROM" || exit 1
echo "== Build (recompiles the ROM to C++, then compiles it; this takes a while)"
cmake --build "$BUILD" || exit 1
echo "== Install to $STAGE"
cmake --install "$BUILD" --prefix "$STAGE" || exit 1

echo "== Checks"
ok=1
ctest --test-dir "$BUILD" --output-on-failure || ok=0
"$BUILD/cf2-verify.exe" --rom "$ROM" --frames 47400 --input tests/inputs/story_duel.txt | grep -E "^LOCKSTEP|MISMATCH|mismatch" || ok=0
"$BUILD/cf2-verify.exe" --rom "$ROM" --frames 51040 --input tests/inputs/deck_save.txt | grep -E "^LOCKSTEP|MISMATCH|mismatch" || ok=0

echo
echo "Game: $(cygpath -w "$STAGE/bin/cf2.exe")"
if ((ok)); then echo "All checks passed."; else echo "Some checks FAILED; see work/build-win.log."; exit 2; fi
