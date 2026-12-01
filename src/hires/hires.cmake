# High-resolution renderer (phase 7, docs/upscale.md). Included from the top-level
# CMakeLists.txt after tools/gfx/gfx.cmake.
#
#   cf2hires          the per-line record, filters, pack art and the renderer
#   cf2-hires-tests   ROM-free tests (synthetic VRAM)
#   cf2-hires-check   recompiled game, headless: exactness check, line-record
#                     measurements, timing and screenshots (needs the game code)

add_library(cf2hires STATIC src/hires/record.cpp src/hires/art.cpp src/hires/png.cpp src/hires/filter.cpp
            src/hires/render.cpp)
target_include_directories(cf2hires PUBLIC src)
# PNG art (stb_image, public domain / MIT): only src/hires/png.cpp includes it.
set_source_files_properties(src/hires/png.cpp PROPERTIES INCLUDE_DIRECTORIES
                            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb_image)
target_link_libraries(cf2hires PUBLIC ngpc cf2gfx)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(cf2hires PRIVATE -Wall -Wextra)
endif()

add_executable(cf2-hires-tests tests/test_main.cpp tests/test_hires.cpp tests/test_hires_polish.cpp)
target_link_libraries(cf2-hires-tests PRIVATE cf2hires)
foreach(_s hires_record hires_exact hires_exact_overrides hires_filter hires_netpbm hires_pack_v2 hires_pack_art
           hires_pack_nearest hires_png hires_pack_png hires_filter_odd hires_edges)
  add_test(NAME ${_s} COMMAND cf2-hires-tests ${_s})
endforeach()

if(TARGET cf2_gen)
  add_executable(cf2-hires-check src/apps/cf2-hires-check/main.cpp)
  target_link_libraries(cf2-hires-check PRIVATE cf2hires cf2gfx ngpc cf2_gen cf2_rt)
endif()

# cf2 (src/recomp/recomp.cmake): --scale N --filter F --hires PACK.
if(TARGET cf2)
  target_link_libraries(cf2 PRIVATE cf2hires)
endif()
