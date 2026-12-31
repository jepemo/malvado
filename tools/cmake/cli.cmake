# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0

find_program(MALVADO_CARGO cargo)
find_program(MALVADO_RUSTC rustc)
if(NOT MALVADO_CARGO OR NOT MALVADO_RUSTC)
  message(FATAL_ERROR "Building malvado requires Cargo and rustc. Install the repository Rust toolchain or configure -DMALVADO_BUILD_CLI=OFF for a runtime-only build.")
endif()
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env RUSTUP_AUTO_INSTALL=0 "${MALVADO_CARGO}" fetch --locked
    --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/Cargo.toml"
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  RESULT_VARIABLE cargo_fetch_result)
if(NOT cargo_fetch_result EQUAL 0)
  message(FATAL_ERROR "Cannot fetch the locked authoring CLI dependencies")
endif()
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env RUSTUP_AUTO_INSTALL=0 "${MALVADO_RUSTC}" --print host-tuple
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  RESULT_VARIABLE rustc_result OUTPUT_VARIABLE cli_host OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT rustc_result EQUAL 0 OR NOT cli_host MATCHES "^[A-Za-z0-9_-]+$")
  message(FATAL_ERROR "Cannot determine the Rust host target. Use the repository Rust toolchain.")
endif()
string(TOLOWER "${MALVADO_SDK_ARCH}" cli_arch)
if(cli_arch MATCHES "^(amd64|x64)$")
  set(cli_arch x86_64)
elseif(cli_arch STREQUAL "arm64")
  set(cli_arch aarch64)
endif()
if(NOT cli_host MATCHES "^${cli_arch}-")
  message(FATAL_ERROR "Rust host ${cli_host} does not match SDK architecture ${MALVADO_SDK_ARCH}. Configure -DMALVADO_BUILD_CLI=OFF to build a target runtime.")
endif()

# Read the same release components that LUA_RELEASE uses in the native runtime.
foreach(part MAJOR MINOR RELEASE)
  file(STRINGS "${lua_SOURCE_DIR}/src/lua.h" definition
    REGEX "^#define[ \t]+LUA_VERSION_${part}_N[ \t]+[0-9]+$")
  if(NOT definition MATCHES "([0-9]+)$")
    message(FATAL_ERROR "Cannot determine the Lua release for malvado")
  endif()
  set(cli_lua_${part} "${CMAKE_MATCH_1}")
endforeach()

file(RELATIVE_PATH cli_runner_rel "${CMAKE_INSTALL_FULL_BINDIR}"
  "${CMAKE_INSTALL_FULL_LIBEXECDIR}/malvado/malvado-run${CMAKE_EXECUTABLE_SUFFIX}")
file(RELATIVE_PATH cli_metadata_rel "${CMAKE_INSTALL_FULL_BINDIR}"
  "${CMAKE_INSTALL_FULL_DATADIR}/malvado/malvado-sdk-info.txt")
file(RELATIVE_PATH cli_types_rel "${CMAKE_INSTALL_FULL_BINDIR}"
  "${CMAKE_INSTALL_FULL_DATADIR}/malvado/types")
file(RELATIVE_PATH cli_prefix_rel "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_PREFIX}")
file(RELATIVE_PATH cli_launchers_rel "${CMAKE_INSTALL_FULL_BINDIR}"
  "${CMAKE_INSTALL_FULL_LIBEXECDIR}/malvado")
file(RELATIVE_PATH cli_notices_rel "${CMAKE_INSTALL_FULL_BINDIR}"
  "${CMAKE_INSTALL_FULL_DATADIR}/licenses/malvado")
file(RELATIVE_PATH cli_android_export_rel "${CMAKE_INSTALL_FULL_BINDIR}"
  "${CMAKE_INSTALL_FULL_DATADIR}/malvado/tools/android_export.py")

set(cli_target_dir "${CMAKE_CURRENT_BINARY_DIR}/cli-cargo")
set(cli_binary "${cli_target_dir}/${cli_host}/release/malvado${CMAKE_EXECUTABLE_SUFFIX}")
set(cli_manifest "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/Cargo.toml")
file(GLOB_RECURSE cli_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/src/*.rs")
list(APPEND cli_sources "${cli_manifest}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli/Cargo.lock")
set(MALVADO_CLI_FILE "$<TARGET_FILE_DIR:malvado-run>/malvado${CMAKE_EXECUTABLE_SUFFIX}")
set(cli_environment
  "RUSTUP_AUTO_INSTALL=0"
  "MALVADO_CLI_VERSION=${MALVADO_VERSION_STRING}"
  "MALVADO_CLI_LUA_VERSION=${cli_lua_MAJOR}.${cli_lua_MINOR}.${cli_lua_RELEASE}"
  "MALVADO_CLI_GRAPHICS=$<BOOL:${MALVADO_BUILD_RAYLIB}>"
  "MALVADO_CLI_DESKTOP_GLFW=$<BOOL:${MALVADO_DESKTOP_GLFW}>"
  "MALVADO_CLI_RUNNER_REL=${cli_runner_rel}"
  "MALVADO_CLI_METADATA_REL=${cli_metadata_rel}"
  "MALVADO_CLI_TYPES_REL=${cli_types_rel}"
  "MALVADO_CLI_NATIVE_PROJECTS=$<BOOL:${MALVADO_CAN_EXPORT}>"
  "MALVADO_CLI_HAS_ASSETS=$<BOOL:${MALVADO_BUILD_ASSETS}>"
  "MALVADO_CLI_RUST_CRATE_REL=${CMAKE_INSTALL_DATADIR}/malvado/rust/malvado"
  "MALVADO_CLI_PREFIX_REL=${cli_prefix_rel}"
  "MALVADO_CLI_CMAKE_PACKAGE_REL=${CMAKE_INSTALL_LIBDIR}/cmake/Malvado"
  "MALVADO_CLI_LAUNCHERS_REL=${cli_launchers_rel}"
  "MALVADO_CLI_NOTICES_REL=${cli_notices_rel}"
  "MALVADO_CLI_ANDROID_EXPORT_REL=${cli_android_export_rel}")

add_custom_target(malvado ALL
  COMMAND "${CMAKE_COMMAND}" -E env ${cli_environment}
    "${MALVADO_CARGO}" build --release --locked --offline --target "${cli_host}"
    --manifest-path "${cli_manifest}" --target-dir "${cli_target_dir}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${cli_binary}" "${MALVADO_CLI_FILE}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_BINARY_DIR}/malvado-sdk-info.txt"
    "$<TARGET_FILE_DIR:malvado-run>/malvado-build-info.txt"
  BYPRODUCTS "${cli_binary}" DEPENDS ${cli_sources}
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" VERBATIM)
add_dependencies(malvado malvado-run)

add_custom_target(malvado-cli-lint
  COMMAND "${CMAKE_COMMAND}" -E env ${cli_environment}
    "${MALVADO_CARGO}" clippy --locked --offline --target "${cli_host}" --manifest-path "${cli_manifest}"
    --target-dir "${cli_target_dir}" -- -D warnings
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" VERBATIM)

target_sources(malvado-run PRIVATE src/runner/check_lua.c)
target_compile_definitions(malvado-run PRIVATE MALVADO_CLI_COMPANION
  MALVADO_VERSION_STRING="${MALVADO_VERSION_STRING}")
if(MALVADO_DESKTOP_GLFW)
  target_sources(malvado-run PRIVATE src/runner/watch_host.c)
  target_compile_definitions(malvado-run PRIVATE MALVADO_CLI_WATCH_HOST)
endif()
if(MALVADO_BUILD_ASSETS)
  target_sources(malvado-run PRIVATE src/fpg_export.c)
  target_compile_definitions(malvado-run PRIVATE MALVADO_CLI_COMPANION_FPG)
endif()
install(TARGETS malvado-run RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/malvado")
install(PROGRAMS "${cli_binary}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
