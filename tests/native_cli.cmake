# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0

set(exe_suffix "")
if(CMAKE_HOST_WIN32)
  set(exe_suffix ".exe")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/C game/assets" "${WORK}/elsewhere")
file(WRITE "${WORK}/C game/assets/value.txt" "asset")
file(MAKE_DIRECTORY "${WORK}/C game/assets/texture.h")
file(WRITE "${WORK}/C game/assets/texture.h/pixel.dat" "pixel")
file(WRITE "${WORK}/C game/assets/ignored.c" "source")
file(WRITE "${WORK}/C game/main.c" [=[
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malvado/malvado.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif
int main(int argc, char **argv) {
  if ((argc > 1 || getenv("EXPECT_NATIVE_ARGS")) &&
      (argc != 5 || strcmp(argv[1], "--help") != 0 ||
      strcmp(argv[2], "") != 0 || strcmp(argv[3], "two words") != 0 ||
      strcmp(argv[4], "a;$(x)") != 0)) return 3;
  char text[6] = {0};
  FILE *file = fopen("assets/value.txt", "rb");
  if (!file) return 1;
  size_t n = fread(text, 1, 5, file);
  fclose(file);
  if (n != 5 || strcmp(text, "asset") != 0) return 1;
  if (chdir("assets") != 0) return 1;
  MvContext *ctx = mv_context_create(60, 5);
  MvGameInfo info = {0};
  if (!ctx || mv_game_info(ctx, &info) != MV_OK) return 4;
  if (getenv("EXPECT_NATIVE_INFO")) {
    if (!info.name || strcmp(info.name, "Export café 🐈") ||
        !info.version || strcmp(info.version, "2 beta") ||
        !info.id || strcmp(info.id, "org.example.cafe")) return 5;
  } else if (info.name || info.version || info.id) return 6;
  if (mv_set_assets_dir(ctx, "assets") != MV_OK) return 1;
  char path[4096];
  if (mv_resolve_asset_path(ctx, "value.txt", path, sizeof(path), NULL) != MV_OK) return 1;
  file = fopen(path, "rb");
  if (!file) return 1;
  n = fread(text, 1, 5, file);
  fclose(file);
  if (n != 5 || strcmp(text, "asset") != 0) return 1;
  mv_context_destroy(ctx);
  puts("native game works");
  return 0;
}
]=])
file(WRITE "${WORK}/C game/malvado.toml" [=[
schema_version = 1
[project]
language = "c"
name = "Export café 🐈"
version = "2 beta"
id = "org.example.cafe"
]=])
file(WRITE "${WORK}/C game/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.20)
project(game C)
find_package(Malvado CONFIG REQUIRED COMPONENTS core)
add_executable(game main.c)
target_link_libraries(game PRIVATE Malvado::core)
add_custom_target(unrelated ALL COMMAND "${CMAKE_COMMAND}" -E false)
]=])
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "CFLAGS=${C_FLAGS}" "LDFLAGS=${EXE_LINKER_FLAGS}"
  "${CLI}" build "${WORK}/C game" WORKING_DIRECTORY "${WORK}/elsewhere" RESULT_VARIABLE result)
if(NOT result EQUAL 0 OR NOT EXISTS "${WORK}/C game/.malvado/build/game${exe_suffix}")
  message(FATAL_ERROR "Native build failed")
endif()
execute_process(COMMAND "${CLI}" check "${WORK}/C game" WORKING_DIRECTORY "${WORK}/elsewhere"
  RESULT_VARIABLE result OUTPUT_VARIABLE output)
if(NOT result EQUAL 0 OR output MATCHES "native game works")
  message(FATAL_ERROR "C check failed or executed the game: ${output}")
endif()
file(MAKE_DIRECTORY "${WORK}/invalid C game")
file(COPY "${WORK}/C game/CMakeLists.txt" DESTINATION "${WORK}/invalid C game")
file(WRITE "${WORK}/invalid C game/main.c" "#error invalid C check\n")
execute_process(COMMAND "${CLI}" check "${WORK}/invalid C game" RESULT_VARIABLE result)
if(result EQUAL 0)
  message(FATAL_ERROR "C check accepted invalid C source")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env EXPECT_NATIVE_ARGS=1 EXPECT_NATIVE_INFO=1
  "${CLI}" run "${WORK}/C game" -- "--help" "" "two words" "a;$(x)"
  WORKING_DIRECTORY "${WORK}/elsewhere"
  RESULT_VARIABLE result OUTPUT_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "native game works")
  message(FATAL_ERROR "Native run failed: ${output}")
endif()
execute_process(COMMAND "${CLI}" export WORKING_DIRECTORY "${WORK}/C game" RESULT_VARIABLE result)
if(NOT result EQUAL 0 OR NOT EXISTS "${WORK}/C game/dist/game/game-bin${exe_suffix}" OR
   NOT EXISTS "${WORK}/C game/dist/game/assets/texture.h/pixel.dat" OR
   EXISTS "${WORK}/C game/dist/game/assets/ignored.c" OR
   EXISTS "${WORK}/C game/dist/game/main.c" OR EXISTS "${WORK}/C game/dist/game/CMakeLists.txt")
  message(FATAL_ERROR "Native export failed or included source files")
endif()
foreach(notice LICENSE Lua-readme.html raylib-LICENSE raylib-NOTICES.txt)
  if(NOT EXISTS "${WORK}/C game/dist/game/licenses/${notice}")
    message(FATAL_ERROR "Native game license notice is missing: ${notice}")
  endif()
endforeach()
file(MAKE_DIRECTORY "${WORK}/moved C player")
file(COPY "${WORK}/C game/dist/game" DESTINATION "${WORK}/moved C player")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env EXPECT_NATIVE_INFO=1
  "${WORK}/moved C player/game/game${exe_suffix}" WORKING_DIRECTORY "${WORK}/elsewhere"
  RESULT_VARIABLE result OUTPUT_VARIABLE output)
if(NOT result EQUAL 0 OR NOT output MATCHES "native game works")
  message(FATAL_ERROR "Exported native game failed: ${output}")
endif()
file(READ "${WORK}/moved C player/game/.malvado-game-info" game_info_packet)
file(WRITE "${WORK}/moved C player/game/.malvado-game-info" "v1;n=80")
execute_process(COMMAND "${WORK}/moved C player/game/game${exe_suffix}" WORKING_DIRECTORY "${WORK}/elsewhere"
  RESULT_VARIABLE result)
if(result EQUAL 0)
  message(FATAL_ERROR "Exported native launcher accepted invalid UTF-8 metadata")
endif()
file(WRITE "${WORK}/moved C player/game/.malvado-game-info" "${game_info_packet}")
file(CREATE_LINK "${WORK}/C game/assets/value.txt" "${WORK}/C game/assets/link.h" SYMBOLIC RESULT link_result)
if(link_result STREQUAL "0")
  execute_process(COMMAND "${CLI}" export "${WORK}/native-link-export"
    WORKING_DIRECTORY "${WORK}/C game" RESULT_VARIABLE result)
  if(result EQUAL 0 OR EXISTS "${WORK}/native-link-export")
    message(FATAL_ERROR "A source-named symbolic link must be rejected")
  endif()
  file(REMOVE "${WORK}/C game/assets/link.h")
endif()
if(CMAKE_HOST_APPLE)
  execute_process(COMMAND "${CLI}" export --app WORKING_DIRECTORY "${WORK}/C game" RESULT_VARIABLE result)
  set(bundle "${WORK}/C game/dist/game.app")
  if(NOT result EQUAL 0 OR NOT EXISTS "${bundle}/Contents/MacOS/game-bin${exe_suffix}")
    message(FATAL_ERROR "Native app export failed")
  endif()
  execute_process(COMMAND plutil -lint "${bundle}/Contents/Info.plist" RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "Native app metadata is invalid")
  endif()
  execute_process(COMMAND plutil -extract CFBundleIdentifier raw -o - "${bundle}/Contents/Info.plist"
    RESULT_VARIABLE result OUTPUT_VARIABLE bundle_id OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT result EQUAL 0 OR NOT bundle_id STREQUAL "org.malvado.game")
    message(FATAL_ERROR "Native app default ID is incorrect: ${bundle_id}")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env EXPECT_NATIVE_INFO=1
    "${bundle}/Contents/MacOS/game${exe_suffix}" WORKING_DIRECTORY "${WORK}/elsewhere"
    RESULT_VARIABLE result OUTPUT_VARIABLE output)
  if(NOT result EQUAL 0 OR NOT output MATCHES "native game works")
    message(FATAL_ERROR "Exported native app failed: ${output}")
  endif()
endif()
find_program(ninja_program ninja)
if(ninja_program AND NOT CMAKE_HOST_WIN32)
  set(multi "${WORK}/multi config")
  file(MAKE_DIRECTORY "${multi}")
  file(COPY "${WORK}/C game/main.c" "${WORK}/C game/CMakeLists.txt" "${WORK}/C game/assets" DESTINATION "${multi}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "CMAKE_GENERATOR=Ninja Multi-Config" "CFLAGS=${C_FLAGS}" "LDFLAGS=${EXE_LINKER_FLAGS}"
    "${CLI}" run "${multi}" WORKING_DIRECTORY "${WORK}/elsewhere" RESULT_VARIABLE result OUTPUT_VARIABLE output)
  if(NOT result EQUAL 0 OR NOT output MATCHES "native game works")
    message(FATAL_ERROR "Multi-config native run failed: ${output}")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "CMAKE_GENERATOR=Ninja Multi-Config"
    "${CLI}" export WORKING_DIRECTORY "${multi}" RESULT_VARIABLE result)
  if(NOT result EQUAL 0 OR NOT EXISTS "${multi}/dist/game/game-bin${exe_suffix}")
    message(FATAL_ERROR "Multi-config native export failed")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env MALVADO_PROJECT_INFO=stale
    "${multi}/dist/game/game${exe_suffix}" WORKING_DIRECTORY "${WORK}/elsewhere"
    RESULT_VARIABLE result OUTPUT_VARIABLE output)
  if(NOT result EQUAL 0 OR NOT output MATCHES "native game works")
    message(FATAL_ERROR "Multi-config exported game failed: ${output}")
  endif()
endif()
execute_process(COMMAND "${CLI}" run --headless "${WORK}/C game" WORKING_DIRECTORY "${WORK}/elsewhere"
  RESULT_VARIABLE result)
if(NOT result EQUAL 2)
  message(FATAL_ERROR "Native headless mode must report invalid usage")
endif()
file(MAKE_DIRECTORY "${WORK}/other/.malvado/build")
file(WRITE "${WORK}/other/main.c" "int main(void) { return 0; }\n")
file(WRITE "${WORK}/other/CMakeLists.txt" "project(other C)\n")
file(WRITE "${WORK}/other/.malvado/build/user-file" "keep")
execute_process(COMMAND "${CLI}" build "${WORK}/other" RESULT_VARIABLE result)
file(READ "${WORK}/other/.malvado/build/user-file" content)
if(result EQUAL 0 OR NOT content STREQUAL "keep")
  message(FATAL_ERROR "An unmanaged build directory was not protected")
endif()
if(NOT KEEP_EXPORT)
  file(REMOVE_RECURSE "${WORK}")
endif()
