# SDL3 discovery for the frontends (ngpc-play, cf2). Included from the top-level
# CMakeLists.txt before anything calls find_package(SDL3).
#
# An installed SDL3 (CMake config package) is used when there is one: Homebrew,
# vcpkg, a distribution package, or -DSDL3_DIR / -DCMAKE_PREFIX_PATH. Otherwise,
# with NGPC_FETCH_SDL3=ON (the default) and CMake 3.24+, a pinned SDL3 release is
# downloaded and built as a static library; every later find_package(SDL3) is
# redirected to it. -DNGPC_FETCH_SDL3=OFF keeps the old behaviour (frontends are
# skipped). See docs/building.md.

option(NGPC_FETCH_SDL3 "Download and build SDL3 when it is not installed" ON)
set(NGPC_SDL3_VERSION 3.4.18)
set(NGPC_SDL3_SHA256 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3)

if(NGPC_BUILD_PLAY OR CF2_ROM OR CF2_BUILD_GAME)
  find_package(SDL3 CONFIG QUIET)
  if(NOT SDL3_FOUND AND NGPC_FETCH_SDL3 AND NOT CMAKE_DISABLE_FIND_PACKAGE_SDL3)
    if(CMAKE_VERSION VERSION_LESS 3.24)
      message(STATUS "SDL3 not found and CMake < 3.24 cannot fetch it: frontends will not be built")
    else()
      message(STATUS "SDL3 not found: fetching SDL3 ${NGPC_SDL3_VERSION} (static); -DNGPC_FETCH_SDL3=OFF to skip")
      include(FetchContent)
      FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/releases/download/release-${NGPC_SDL3_VERSION}/SDL3-${NGPC_SDL3_VERSION}.tar.gz
        URL_HASH SHA256=${NGPC_SDL3_SHA256}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        OVERRIDE_FIND_PACKAGE)
      set(SDL_SHARED OFF CACHE BOOL "" FORCE)
      set(SDL_STATIC ON CACHE BOOL "" FORCE)
      set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
      set(SDL_TESTS OFF CACHE BOOL "" FORCE)
      set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
      set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
      FetchContent_MakeAvailable(SDL3)
      find_package(SDL3 CONFIG QUIET)
    endif()
  endif()
endif()
