cmake_minimum_required(VERSION 3.20)
project(cvs_cf2_decomp C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(NGPC_BUILD_PLAY "Build the SDL3 frontend (ngpc-play)" ON)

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

add_executable(ngpc-run src/apps/ngpc-run/main.cpp)
target_link_libraries(ngpc-run PRIVATE ngpc)

if(NGPC_BUILD_PLAY)
  find_package(SDL3 CONFIG QUIET)
  if(SDL3_FOUND)
    add_executable(ngpc-play src/apps/ngpc-play/main.cpp)
    target_link_libraries(ngpc-play PRIVATE ngpc SDL3::SDL3)
  else()
    message(STATUS "SDL3 not found: ngpc-play will not be built")
  endif()
endif()

enable_testing()
add_executable(ngpc-tests tests/test_main.cpp tests/test_k2ge.cpp tests/test_flash.cpp tests/test_input.cpp tests/test_coverage.cpp tests/test_machine.cpp)
target_link_libraries(ngpc-tests PRIVATE ngpc)
add_test(NAME k2ge COMMAND ngpc-tests k2ge)
add_test(NAME flash COMMAND ngpc-tests flash)
add_test(NAME input COMMAND ngpc-tests input)
add_test(NAME coverage COMMAND ngpc-tests coverage)
add_test(NAME coverage_repeat COMMAND ngpc-tests coverage_repeat)
add_test(NAME timer_mode COMMAND ngpc-tests timer_mode)

# Phase 4: static recompiler, runtime and the cf2 / cf2-verify apps (-DCF2_ROM=...).
include(src/recomp/recomp.cmake)
