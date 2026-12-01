# Hi-res text layer (text worker, phase 7; docs/upscale.md "Hi-res text").
# Included from the top-level CMakeLists.txt after tools/gfx/gfx.cmake.
#
#   cf2_game (+= text_records)  draw records the text engine's pack path fills
#   cf2_hires_text              hi-res fonts, the text layer, the stub compositor
#   cf2-hires-text-tests        ROM-free tests (records, font, rasteriser, stub)
#   cf2-hires-text-shot         native / nearest / hi-res text frames (needs the game code)

target_sources(cf2_game PRIVATE src/hires/text_records.cpp)

add_library(cf2_hires_text STATIC src/hires/text_font.cpp src/hires/text_layer.cpp src/hires/text_stub.cpp)
target_include_directories(cf2_hires_text PUBLIC src)
target_link_libraries(cf2_hires_text PUBLIC cf2_game ngpc)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(cf2_hires_text PRIVATE -Wall -Wextra)
endif()

add_executable(cf2-hires-text-tests tests/test_main.cpp src/hires/text_tests.cpp)
target_include_directories(cf2-hires-text-tests PRIVATE tests)
target_link_libraries(cf2-hires-text-tests PRIVATE cf2_hires_text)
target_compile_definitions(cf2-hires-text-tests PRIVATE CF2_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
foreach(_s records hook font raster layer stub)
  add_test(NAME hires_text_${_s} COMMAND cf2-hires-text-tests hires_text_${_s})
endforeach()
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
  add_test(NAME hires_text_font_py COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/l10n/test_hires_font.py)
endif()

# The layer as an art provider of the renderer core (src/hires/hires.cmake, renderer worker).
if(TARGET cf2hires)
  add_library(cf2_hires_text_art STATIC src/hires/text_art.cpp)
  target_link_libraries(cf2_hires_text_art PUBLIC cf2_hires_text cf2hires)
  target_link_libraries(cf2-hires-text-tests PRIVATE cf2_hires_text_art)
  target_compile_definitions(cf2-hires-text-tests PRIVATE CF2_HIRES_CORE)
endif()

# cf2 (src/recomp/recomp.cmake): hi-res text with --lang at --scale >= 2.
if(TARGET cf2 AND TARGET cf2hires)
  target_link_libraries(cf2 PRIVATE cf2_hires_text_art)
endif()
# cf2-hires-check (src/hires/hires.cmake): --lang wires the layer as cf2 does.
if(TARGET cf2-hires-check)
  target_link_libraries(cf2-hires-check PRIVATE cf2_hires_text_art)
endif()

if(TARGET cf2_gen)
  add_executable(cf2-hires-text-shot src/hires/text_shot.cpp)
  target_link_libraries(cf2-hires-text-shot PRIVATE cf2_hires_text ngpc cf2_gen cf2_rt)
  if(TARGET cf2hires)
    target_link_libraries(cf2-hires-text-shot PRIVATE cf2_hires_text_art)
    target_compile_definitions(cf2-hires-text-shot PRIVATE CF2_HIRES_CORE)
  endif()
endif()
