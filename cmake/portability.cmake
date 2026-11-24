# Per-compiler and per-platform settings for this project's own targets, plus two
# ROM-free tests of the recompiler runtime. Included at the end of the top-level
# CMakeLists.txt, after every other target exists. See docs/building.md and
# docs/notes-platforms.md.

include(CheckCXXCompilerFlag)

# Tail jumps between generated routines (src/recomp_rt/rt.h, CF2_TAIL):
#   AUTO        musttail where the compiler guarantees it (clang, GCC 15+), else trampoline
#   MUSTTAIL    require musttail (error on compilers without it)
#   TRAMPOLINE  always use the trampoline (to test it with clang)
set(CF2_TAIL_CALLS AUTO CACHE STRING "Tail jumps between generated routines: AUTO, MUSTTAIL or TRAMPOLINE")
set_property(CACHE CF2_TAIL_CALLS PROPERTY STRINGS AUTO MUSTTAIL TRAMPOLINE)
if(TARGET cf2_rt)
  if(CF2_TAIL_CALLS STREQUAL "TRAMPOLINE")
    target_compile_definitions(cf2_rt PUBLIC CF2_FORCE_TRAMPOLINE=1)
  elseif(CF2_TAIL_CALLS STREQUAL "MUSTTAIL")
    target_compile_definitions(cf2_rt PUBLIC CF2_REQUIRE_MUSTTAIL=1)
  elseif(NOT CF2_TAIL_CALLS STREQUAL "AUTO")
    message(FATAL_ERROR "CF2_TAIL_CALLS must be AUTO, MUSTTAIL or TRAMPOLINE (got '${CF2_TAIL_CALLS}')")
  endif()
endif()

if(TARGET cf2_rt)
  # 1. The fiber the recompiled CPU runs on: switches, exceptions, alignment, deep
  #    stacks; also prints the backend and the tail-call mode this compiler gets.
  add_executable(cf2-fiber-test src/recomp_rt/fiber_test.cpp)
  target_link_libraries(cf2-fiber-test PRIVATE cf2_rt)
  add_test(NAME fiber COMMAND cf2-fiber-test)

  # 2. The whole pipeline on a synthetic cartridge of our own code (no game data):
  #    cf2-synth-rom -> cf2-recomp -> generated C++ -> cf2-verify lockstep. Its
  #    routines tail-jump to each other a few thousand times per frame, so a
  #    compiler without musttail and without the trampoline overflows the stack.
  #    Needs to run the tools at build time: skipped when cross-compiling without
  #    an emulator.
  if(CMAKE_CROSSCOMPILING AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    message(STATUS "cross-compiling without CMAKE_CROSSCOMPILING_EMULATOR: test recomp_synth skipped")
  else()
    set(_cf2_synth ${CMAKE_CURRENT_BINARY_DIR}/synth)
    add_executable(cf2-synth-rom src/recomp_rt/synth_rom.cpp)
    add_custom_command(
      OUTPUT ${_cf2_synth}/synth.ngc ${_cf2_synth}/functions.txt
      COMMAND ${CMAKE_COMMAND} -E make_directory ${_cf2_synth}
      COMMAND cf2-synth-rom ${_cf2_synth}/synth.ngc ${_cf2_synth}/functions.txt
      DEPENDS cf2-synth-rom
      COMMENT "cf2-synth-rom: synthetic test cartridge"
      VERBATIM)
    set(_cf2_synth_srcs ${_cf2_synth}/generated/cf2_gen_00.cpp ${_cf2_synth}/generated/cf2_gen_01.cpp
                        ${_cf2_synth}/generated/cf2_gen_table.cpp)
    add_custom_command(
      OUTPUT ${_cf2_synth_srcs} ${_cf2_synth}/generated/cf2_gen.h
      COMMAND cf2-recomp --rom ${_cf2_synth}/synth.ngc --functions ${_cf2_synth}/functions.txt
              --out ${_cf2_synth}/generated --units 2 --quiet
      DEPENDS cf2-recomp ${_cf2_synth}/synth.ngc ${_cf2_synth}/functions.txt
      COMMENT "cf2-recomp: generating C++ from the synthetic cartridge"
      VERBATIM)
    add_library(cf2_gen_synth STATIC ${_cf2_synth_srcs})
    target_include_directories(cf2_gen_synth PUBLIC ${_cf2_synth}/generated)
    target_link_libraries(cf2_gen_synth PUBLIC cf2_rt)
    separate_arguments(_cf2_synth_opt UNIX_COMMAND "${CF2_GEN_OPT}")
    target_compile_options(cf2_gen_synth PRIVATE ${_cf2_synth_opt})
    add_executable(cf2-verify-synth src/apps/cf2-verify/main.cpp)
    target_link_libraries(cf2-verify-synth PRIVATE ngpc cf2_gen_synth cf2_rt)
    add_test(NAME recomp_synth COMMAND cf2-verify-synth --rom ${_cf2_synth}/synth.ngc --frames 600 --quiet)
    set_tests_properties(recomp_synth PROPERTIES PASS_REGULAR_EXPRESSION "LOCKSTEP OK")
  endif()
endif()

get_property(_cf2_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(_cf2_built_targets "")
foreach(_t IN LISTS _cf2_targets)
  get_target_property(_type ${_t} TYPE)
  if(_type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|EXECUTABLE)$")
    list(APPEND _cf2_built_targets ${_t})
  endif()
endforeach()

if(MSVC)
  # MSVC and clang-cl. The generated units hold thousands of functions (C1128
  # without /bigobj); sources are UTF-8; the CRT's "use *_s" warnings are noise.
  foreach(_t IN LISTS _cf2_built_targets)
    target_compile_options(${_t} PRIVATE /bigobj /utf-8)
    target_compile_definitions(${_t} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  endforeach()
  if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    # Labels that are never jumped to (C4102) are normal in generated code.
    foreach(_t cf2_gen cf2_gen_synth)
      if(TARGET ${_t})
        target_compile_options(${_t} PRIVATE /wd4102)
      endif()
    endforeach()
  endif()
elseif(MINGW)
  # PE/COFF section limit for the big generated units (the GNU spelling of /bigobj),
  # and static runtime libraries so the .exe files run without mingw DLLs (Wine, CI).
  foreach(_t IN LISTS _cf2_built_targets)
    target_compile_options(${_t} PRIVATE $<$<COMPILE_LANGUAGE:CXX,C>:-Wa,-mbig-obj>)
    get_target_property(_type ${_t} TYPE)
    if(_type STREQUAL "EXECUTABLE")
      target_link_options(${_t} PRIVATE -static)
    endif()
  endforeach()
endif()
# Main-thread stack: 8 MiB on Windows too, as on Linux and macOS. The default there
# (1 MiB MSVC, 2 MiB mingw) is too small for tools that keep the hi-res renderer's
# frame buffers on the stack (cf2-hires-check: 11 Renderers of 233 KB and a 268 KB
# FrameRecord); they crashed at start under Wine.
if(WIN32)
  foreach(_t IN LISTS _cf2_built_targets)
    get_target_property(_type ${_t} TYPE)
    if(_type STREQUAL "EXECUTABLE")
      if(MSVC)
        target_link_options(${_t} PRIVATE /STACK:8388608)
      else()
        target_link_options(${_t} PRIVATE -Wl,--stack,8388608)
      endif()
    endif()
  endforeach()
endif()
if(TARGET cf2_gen_synth AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND NOT MSVC)
  target_compile_options(cf2_gen_synth PRIVATE -Wno-unused-label)
endif()

# Linux x86-64 toolchains that default to -fcf-protection=full (Ubuntu GCC) would
# mark the binaries shadow-stack compatible, but the fiber's assembly switch moves
# the stack pointer behind the shadow stack's back. Keep indirect-branch tracking
# and drop the shadow-stack mark for fiber.cpp (the linker ANDs the marks).
if(TARGET cf2_rt AND NOT WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"
   AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  check_cxx_compiler_flag(-fcf-protection=branch CF2_HAVE_CF_PROTECTION_BRANCH)
  if(CF2_HAVE_CF_PROTECTION_BRANCH)
    set_source_files_properties(src/recomp_rt/fiber.cpp PROPERTIES COMPILE_OPTIONS -fcf-protection=branch)
  endif()
endif()
