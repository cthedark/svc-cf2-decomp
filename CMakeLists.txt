cmake_minimum_required(VERSION 3.20)
project(cvs_cf2_decomp C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Each static library once per link line. CMake repeats a library to satisfy link
# order (ngpc before cf2_gen, which needs it again), and Apple's linker then warns
# "ignoring duplicate libraries". CMake 3.31+ can order them by their dependencies
# instead; older CMake on Apple only silences the warning.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.31)
  set(CMAKE_LINK_LIBRARIES_STRATEGY REORDER_FREELY)
elseif(APPLE)
  include(CheckLinkerFlag)
  check_linker_flag(CXX "LINKER:-no_warn_duplicate_libraries" CF2_HAVE_NO_WARN_DUP_LIBS)
  if(CF2_HAVE_NO_WARN_DUP_LIBS)
    add_link_options(LINKER:-no_warn_duplicate_libraries)
  endif()
endif()

option(NGPC_BUILD_PLAY "Build the SDL3 frontend (ngpc-play)" ON)
option(CF2_BUILD_GAME "Build cf2 and the tools that run the game, from the recompiled code in src/recompiled (regenerated instead when CF2_ROM is set)" ON)

# Third-party: superzazu/z80 (MIT), unmodified.
add_library(z80 STATIC third_party/z80/z80.c)
target_include_directories(z80 PUBLIC third_party/z80)

# TLCS-900/H + TMP95C061 from MAME (BSD-3), adapted to run standalone.
add_library(tlcs900 STATIC
  src/cpu/tlcs900/dasm900.cpp
  src/cpu/tlcs900/tlcs900.cpp
  src/cpu/tlcs900/tmp95c061.cpp)
target_include_directories(tlcs900 PUBLIC src/cpu/tlcs900)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  # Upstream style; keep the vendored files close to MAME rather than silence-edit them.
  target_compile_options(tlcs900 PRIVATE -Wno-unused-parameter)
endif()

# NGPC machine model.
add_library(ngpc STATIC
  src/ngpc/coverage.cpp
  src/ngpc/flash.cpp
  src/ngpc/hle_bios.cpp
  src/ngpc/image.cpp
  src/ngpc/input_script.cpp
  src/ngpc/k2ge.cpp
  src/ngpc/machine.cpp
  src/ngpc/sysfont.cpp
  src/ngpc/t6w28.cpp)
target_include_directories(ngpc PUBLIC src)
target_link_libraries(ngpc PUBLIC tlcs900 z80)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(ngpc PRIVATE -Wall -Wextra)
endif()

# Duel/story bot behind ngpc-run --bot (cf2bot library and its tests).
include(src/bot/bot.cmake)

add_executable(ngpc-run src/apps/ngpc-run/main.cpp)
target_link_libraries(ngpc-run PRIVATE ngpc cf2bot)

include(cmake/sdl3.cmake)  # installed SDL3, else fetched (NGPC_FETCH_SDL3)
if(NGPC_BUILD_PLAY)
  if(SDL3_FOUND)
    add_executable(ngpc-play src/apps/ngpc-play/main.cpp)
    target_link_libraries(ngpc-play PRIVATE ngpc SDL3::SDL3)
  else()
    message(STATUS "SDL3 not found: ngpc-play will not be built")
  endif()
endif()

enable_testing()
add_executable(ngpc-tests tests/test_main.cpp tests/test_k2ge.cpp tests/test_flash.cpp tests/test_input.cpp tests/test_coverage.cpp tests/test_machine.cpp tests/test_timing.cpp)
target_link_libraries(ngpc-tests PRIVATE ngpc)
add_test(NAME k2ge COMMAND ngpc-tests k2ge)
add_test(NAME flash COMMAND ngpc-tests flash)
add_test(NAME input COMMAND ngpc-tests input)
add_test(NAME coverage COMMAND ngpc-tests coverage)
add_test(NAME coverage_repeat COMMAND ngpc-tests coverage_repeat)
add_test(NAME timer_mode COMMAND ngpc-tests timer_mode)
add_test(NAME timer_mode_readback COMMAND ngpc-tests timer_mode_readback)
add_test(NAME dma_clocks_prescaler COMMAND ngpc-tests dma_clocks_prescaler)
add_test(NAME dma_latched_request COMMAND ngpc-tests dma_latched_request)
add_test(NAME raster_hpos COMMAND ngpc-tests raster_hpos)

# Phase 4: static recompiler, runtime and the cf2 / cf2-verify apps (from src/recompiled,
# or regenerated with -DCF2_ROM=...).
include(src/recomp/recomp.cmake)

# Phase 6: localisation tools, loader and tests (l10n worker).
include(tools/l10n/l10n.cmake)

# Phase 6a/7: text drawn as pictures, override packs, name entry (gfx worker).
include(tools/gfx/gfx.cmake)

# Phase 7: the high-resolution renderer (renderer worker; docs/upscale.md).
include(src/hires/hires.cmake)

# Phase 7: the hi-res text layer (text worker; docs/upscale.md "Hi-res text").
include(src/hires/text.cmake)

# The player app cf2: settings, input, saves, menu, pacing, install rules (app worker).
include(src/apps/cf2/cf2.cmake)

# Compiler/platform settings for the targets above, and the fiber test.
include(cmake/portability.cmake)
