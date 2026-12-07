# cf2, the player app (src/apps/cf2): settings file, input bindings and gamepads,
# crash-safe saves, the in-game menu and frame pacing; install rules for players.
# Included from the top-level CMakeLists.txt after the targets it extends (cf2 is
# created in src/recomp/recomp.cmake from the recompiled code). See docs/playing.md.

# The parts without SDL, and their ROM-free tests.
add_library(cf2app_core STATIC src/apps/cf2/config.cpp src/apps/cf2/fileutil.cpp src/apps/cf2/savefile.cpp
            src/apps/cf2/shader.cpp)
target_include_directories(cf2app_core PUBLIC src/apps/cf2 src)
target_link_libraries(cf2app_core PUBLIC ngpc)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(cf2app_core PRIVATE -Wall -Wextra)
endif()
add_executable(cf2-app-tests tests/test_main.cpp src/apps/cf2/app_tests.cpp)
target_include_directories(cf2-app-tests PRIVATE tests)
target_link_libraries(cf2-app-tests PRIVATE cf2app_core)
foreach(_s config save pacer crc shader)
  add_test(NAME app_${_s} COMMAND cf2-app-tests app_${_s})
endforeach()

if(TARGET ngpc-play)
  target_link_libraries(ngpc-play PRIVATE cf2app_core)  # pacing, crash-safe --save
endif()

if(TARGET cf2)
  target_sources(cf2 PRIVATE src/apps/cf2/input.cpp src/apps/cf2/overlay.cpp src/apps/cf2/postfx.cpp)
  target_link_libraries(cf2 PRIVATE cf2app_core)
  # lang/ and the fonts are found next to the program, in ../share/cf2, or here
  target_compile_definitions(cf2 PRIVATE CF2_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cf2 PRIVATE -Wall -Wextra)
  endif()
  if(WIN32)
    # a window program (no console window); SDL_main.h supplies WinMain, and the
    # messages still reach a console cf2 is started from (and <home>/cf2.log)
    set_target_properties(cf2 PROPERTIES WIN32_EXECUTABLE ON)
  endif()
endif()

# Install: cmake --install BUILD --prefix DIR gives
#   DIR/bin/cf2[.exe], DIR/bin/ngpc-play[.exe]
#   DIR/share/cf2/lang/*.json and lang/gfx/ (picture packs),
#   DIR/share/cf2/third_party/{cf2mono8,cf2hi16}/ (fonts + licenses)
#   DIR/share/cf2/third_party/shaders/ (picture shaders + their licenses)
#   DIR/share/doc/cf2/playing.md
# cf2 holds the recompiled game code but none of the game's assets: it reads
# graphics, text and sound from the player's own ROM.
foreach(_t cf2 ngpc-play)
  if(TARGET ${_t})
    install(TARGETS ${_t} RUNTIME DESTINATION bin)
  endif()
endforeach()
if(TARGET cf2)
  # language files and their picture packs (lang/gfx/<code>/: pack.json + PNG art)
  install(DIRECTORY lang/ DESTINATION share/cf2/lang FILES_MATCHING PATTERN "*.json" PATTERN "*.png")
  install(DIRECTORY third_party/cf2mono8 third_party/cf2hi16 third_party/shaders DESTINATION share/cf2/third_party)
  install(FILES docs/playing.md DESTINATION share/doc/cf2)
endif()
