# Cross-compile for Windows x86-64 with mingw-w64 (GCC) from Linux or macOS.
#
#   cmake -S . -B work/build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake [-DCF2_ROM=...]
#
# Compilers: x86_64-w64-mingw32-{gcc,g++} (the -posix variants first, as Debian/Ubuntu
# name them; Homebrew's mingw-w64 has only the plain names). With -DCF2_ROM the
# build has to run the Windows cf2-recomp.exe: through Wine when it is installed
# (CMAKE_CROSSCOMPILING_EMULATOR), else pass a host build with
# -DCF2_RECOMP_EXECUTABLE=/path/to/cf2-recomp. ctest runs the tests through the
# same emulator. See docs/building.md.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(_cf2_triple x86_64-w64-mingw32)

find_program(CMAKE_C_COMPILER NAMES ${_cf2_triple}-gcc-posix ${_cf2_triple}-gcc REQUIRED)
find_program(CMAKE_CXX_COMPILER NAMES ${_cf2_triple}-g++-posix ${_cf2_triple}-g++ REQUIRED)
find_program(CMAKE_RC_COMPILER NAMES ${_cf2_triple}-windres)

# Search only the target's sysroot for libraries and packages (never the host's
# SDL3, for instance); programs come from the host.
foreach(_cf2_root /usr/${_cf2_triple} /opt/homebrew/opt/mingw-w64/toolchain-x86_64 /usr/local/opt/mingw-w64/toolchain-x86_64)
  if(EXISTS ${_cf2_root})
    list(APPEND CMAKE_FIND_ROOT_PATH ${_cf2_root})
  endif()
endforeach()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

if(NOT DEFINED CMAKE_CROSSCOMPILING_EMULATOR)
  find_program(_cf2_wine NAMES wine64 wine)
  if(_cf2_wine)
    set(CMAKE_CROSSCOMPILING_EMULATOR ${_cf2_wine})
  endif()
endif()
