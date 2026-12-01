# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20)

# Check both scheduler/context sources and the full project-header closure.
set(core_headers context_internal.h process_manager.h clock.h game_path.h entropy.h schedule.h)
foreach(file IN ITEMS context.c process.c ${core_headers} ../include/malvado/malvado.h)
  file(STRINGS "${SOURCE_DIR}/src/core/${file}" includes REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"]")
  foreach(include IN LISTS includes)
    string(REGEX REPLACE "^[^<\"]*[<\"]([^>\"]+)[>\"].*$" "\\1" header "${include}")
    if(NOT header IN_LIST core_headers AND NOT header MATCHES
        "^(malvado/malvado|limits|math|stdatomic|stddef|stdint|stdlib|string)\\.h$")
      message(FATAL_ERROR "Non-core include in ${file}: ${include}")
    endif()
  endforeach()
endforeach()

# Inspect every member, not only objects pulled into the executable by the linker.
if(DEFINED ARCHIVER)
  execute_process(COMMAND "${ARCHIVER}" t "${ARCHIVE}"
    OUTPUT_VARIABLE members OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "\n" ";" members "${members}")
  list(FILTER members EXCLUDE REGEX "^__\\.SYMDEF(_64)?( SORTED)?$")
  list(SORT members)
  set(expected clock.c.o context.c.o entropy.c.o game_path.c.o process.c.o schedule.c.o version.c.o)
  if(NOT members STREQUAL expected)
    message(FATAL_ERROR "Unexpected process-only archive members: ${members}")
  endif()
endif()
