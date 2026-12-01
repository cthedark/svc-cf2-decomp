# Keeps src/recompiled/ (the committed C++ of the game) equal to what cf2-recomp
# writes. Run by ctest "recompiled_current" (MODE=check) and the target
# "update-recompiled" (MODE=update) when CF2_ROM is set; see src/recomp/recomp.cmake.
#
#   cmake -DMODE=check|update -DFROM=<build>/generated -DTO=<source>/src/recompiled -P recompiled.cmake
#
# Line ends are ignored (a Windows checkout has CRLF). Only cf2-recomp's own files
# (cf2_gen*) are compared; other files in TO (its README) are left alone.

cmake_minimum_required(VERSION 3.20)

if(NOT MODE MATCHES "^(check|update)$" OR NOT IS_DIRECTORY "${FROM}" OR NOT TO)
  message(FATAL_ERROR "usage: cmake -DMODE=check|update -DFROM=DIR -DTO=DIR -P recompiled.cmake")
endif()

get_filename_component(FROM "${FROM}" ABSOLUTE)
get_filename_component(TO "${TO}" ABSOLUTE)
file(GLOB _new RELATIVE "${FROM}" "${FROM}/cf2_gen*")
file(GLOB _old RELATIVE "${TO}" "${TO}/cf2_gen*")
list(SORT _new)
set(_stale "")
set(_extra "")
foreach(_f IN LISTS _new)
  if(NOT EXISTS "${TO}/${_f}")
    list(APPEND _stale "${_f}")
  else()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${FROM}/${_f}" "${TO}/${_f}"
                    RESULT_VARIABLE _r OUTPUT_QUIET ERROR_QUIET)
    if(NOT _r EQUAL 0)
      list(APPEND _stale "${_f}")
    endif()
  endif()
endforeach()
foreach(_f IN LISTS _old)
  if(NOT _f IN_LIST _new)
    list(APPEND _extra "${_f}")
  endif()
endforeach()

list(LENGTH _new _n)
list(LENGTH _stale _ns)
list(LENGTH _extra _ne)
if(MODE STREQUAL "check")
  if(_ns OR _ne)
    message(FATAL_ERROR "src/recompiled is out of date (${_ns} of ${_n} files differ or are missing, "
                        "${_ne} extra: ${_stale} ${_extra}). Rebuild with CF2_ROM and run: "
                        "cmake --build <build dir> --target update-recompiled")
  endif()
  message(STATUS "src/recompiled matches the regenerated code (${_n} files)")
else()
  file(MAKE_DIRECTORY "${TO}")
  foreach(_f IN LISTS _extra)
    file(REMOVE "${TO}/${_f}")
  endforeach()
  foreach(_f IN LISTS _stale)
    configure_file("${FROM}/${_f}" "${TO}/${_f}" COPYONLY)  # by content, not timestamp
  endforeach()
  message(STATUS "src/recompiled: ${_ns} of ${_n} files updated, ${_ne} removed")
endif()
