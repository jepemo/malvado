# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20)

# Check both scheduler/context sources and the full project-header closure.
set(core_headers context_internal.h process_manager.h clock.h game_path.h entropy.h schedule.h game_info_packet.h game_info_text.h)
foreach(file IN ITEMS context.c context_process.c process.c diagnostic.c timer.c ${core_headers}
    ../include/malvado/malvado.h ../include/malvado/process.h ../include/malvado/timing.h
    ../core/color.c ../core/palette.c ../include/malvado/color.h ../include/malvado/palette.h)
  file(STRINGS "${SOURCE_DIR}/src/core/${file}" includes REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"]")
  foreach(include IN LISTS includes)
    string(REGEX REPLACE "^[^<\"]*[<\"]([^>\"]+)[>\"].*$" "\\1" header "${include}")
    if(NOT header IN_LIST core_headers AND NOT header MATCHES
        "^(malvado/(malvado|process|timing|color|palette)|float|limits|math|stdatomic|stddef|stdint|stdlib|string|stdio|time|windows)\\.h$")
      message(FATAL_ERROR "Non-core include in ${file}: ${include}")
    endif()
  endforeach()
endforeach()

# Inspect every member, not only objects pulled into the executable by the linker.
function(check_archive archive)
  execute_process(COMMAND "${ARCHIVER}" t "${archive}"
    OUTPUT_VARIABLE members OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "\n" ";" members "${members}")
  list(FILTER members EXCLUDE REGEX "^__\\.SYMDEF(_64)?( SORTED)?$")
  list(SORT members)
  set(expected ${ARGN})
  if(NOT members STREQUAL expected)
    message(FATAL_ERROR "Unexpected archive members in ${archive}: ${members}")
  endif()
endfunction()

if(DEFINED ARCHIVER)
  check_archive("${ARCHIVE}" clock.c.o color.c.o context.c.o context_process.c.o diagnostic.c.o entropy.c.o game_path.c.o gameplay_math.c.o palette.c.o process.c.o schedule.c.o timer.c.o version.c.o)
  check_archive("${GRAPHICS_ARCHIVE}" animation.c.o collision.c.o context_process_graphics.c.o graphic.c.o process_graphics.c.o)
endif()
