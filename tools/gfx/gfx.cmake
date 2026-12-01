# Text drawn as pictures, asset override packs and name entry (gfx worker;
# docs/text-graphics.md, docs/notes-gfx.md). Included from the top-level
# CMakeLists.txt after tools/l10n/l10n.cmake.
#
#   cf2gfx         override packs: reader and renderer-side tile substitution
#   cf2-gfx-tests  ROM-free tests of cf2gfx and the name entry model
#   cf2-gfx-scan   interpreter run: screen samples for the inventory, pack shots
#   cf2-gfx-shot   the same on the recompiled game, with --lang (needs the game code)

add_library(cf2gfx STATIC src/gfx/pack.cpp src/gfx/override.cpp)
target_include_directories(cf2gfx PUBLIC src)
target_link_libraries(cf2gfx PUBLIC ngpc cf2_game)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(cf2gfx PRIVATE -Wall -Wextra)
endif()

# Name entry model for language packs (readable game code, no CPU dependency).
target_sources(cf2_game PRIVATE src/game/name_entry.cpp)

add_executable(cf2-gfx-tests tests/test_main.cpp tests/test_gfx.cpp tests/test_name_entry.cpp)
target_link_libraries(cf2-gfx-tests PRIVATE cf2gfx)
foreach(_s gfx_pack gfx_override gfx_override_cells name_entry_latin name_entry_hangul name_entry_screen name_entry_pack)
  add_test(NAME ${_s} COMMAND cf2-gfx-tests ${_s})
endforeach()

add_executable(cf2-gfx-scan tools/gfx/shot/main.cpp)
target_link_libraries(cf2-gfx-scan PRIVATE cf2gfx ngpc)

if(TARGET cf2_gen)
  add_executable(cf2-gfx-shot tools/gfx/shot/main.cpp)
  target_compile_definitions(cf2-gfx-shot PRIVATE CF2_GFX_RECOMP)
  target_link_libraries(cf2-gfx-shot PRIVATE cf2gfx ngpc cf2_gen cf2_rt)
endif()

# cf2 (src/recomp/recomp.cmake) loads override packs with --gfx / a language's "graphics".
if(TARGET cf2)
  target_link_libraries(cf2 PRIVATE cf2gfx)
endif()
