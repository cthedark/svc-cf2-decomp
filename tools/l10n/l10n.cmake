# Phase 6: localisation (docs/l10n.md, docs/notes-l10n.md). Included from the
# top-level CMakeLists.txt after src/recomp/recomp.cmake (it adds to cf2_game).
#
#   cf2-l10n-probe   records where the game draws text (interpreter, no generated code)
#   cf2-l10n-tests   ROM-free tests: JSON reader, tag parser, font, layout, loader, hooks
#   cf2-l10n-shot    headless run of the recompiled game with a language, PNG frames (needs the game code)

# The loader is part of the readable game code: src/game/text*.cpp call its hooks.
target_sources(cf2_game PRIVATE src/game/l10n.cpp src/game/l10n_json.cpp src/game/l10n_tags.cpp
  src/game/l10n_layout.cpp src/game/font.cpp)

add_executable(cf2-l10n-probe tools/l10n/probe/main.cpp)
target_link_libraries(cf2-l10n-probe PRIVATE ngpc)

add_executable(cf2-l10n-ramwatch tools/l10n/ramwatch/main.cpp)
target_link_libraries(cf2-l10n-ramwatch PRIVATE ngpc)

add_executable(cf2-l10n-tests tests/test_main.cpp tools/l10n/tests/test_l10n.cpp)
target_link_libraries(cf2-l10n-tests PRIVATE cf2_game)
target_compile_definitions(cf2-l10n-tests PRIVATE CF2_L10N_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/tools/l10n/testdata")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(cf2-l10n-tests PRIVATE -Wall -Wextra)
endif()
foreach(_s json tags font fit encode loader hooks area ram)
  add_test(NAME l10n_${_s} COMMAND cf2-l10n-tests ${_s})
endforeach()

# The Python side (export/check codec and validator) on the same cases, ROM-free.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
  add_test(NAME l10n_python COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/l10n/test_l10n.py)
  add_test(NAME l10n_merge_py COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/l10n/test_merge_packs.py)
endif()

if(TARGET cf2_gen)
  add_executable(cf2-l10n-shot tools/l10n/shot/main.cpp)
  target_link_libraries(cf2-l10n-shot PRIVATE ngpc cf2_gen cf2_rt)
  # done-test worker: leftover-Japanese detector (docs/done-test.md); cf2gfx is defined in gfx.cmake
  add_executable(cf2-l10n-leftover tools/l10n/leftover/main.cpp)
  target_link_libraries(cf2-l10n-leftover PRIVATE cf2gfx cf2bot ngpc cf2_gen cf2_rt)
endif()
