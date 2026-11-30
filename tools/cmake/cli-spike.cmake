# Malvado 2; project created by Jeremías Pérez and contributors.
# SPDX-License-Identifier: Apache-2.0

foreach(directory CMAKE_INSTALL_BINDIR CMAKE_INSTALL_LIBEXECDIR CMAKE_INSTALL_DATADIR)
  if(IS_ABSOLUTE "${${directory}}")
    message(FATAL_ERROR "The CLI spike requires a relative ${directory}")
  endif()
endforeach()

find_program(MALVADO_SPIKE_CARGO cargo REQUIRED)
set(spike_runner_name "malvado-run${CMAKE_EXECUTABLE_SUFFIX}")
file(RELATIVE_PATH spike_runner_rel "/sdk/${CMAKE_INSTALL_BINDIR}"
  "/sdk/${CMAKE_INSTALL_LIBEXECDIR}/malvado/${spike_runner_name}")
file(RELATIVE_PATH spike_metadata_rel "/sdk/${CMAKE_INSTALL_BINDIR}"
  "/sdk/${CMAKE_INSTALL_DATADIR}/malvado/malvado-sdk-info.txt")
file(RELATIVE_PATH spike_types_rel "/sdk/${CMAKE_INSTALL_BINDIR}"
  "/sdk/${CMAKE_INSTALL_DATADIR}/malvado/types")
set(spike_target_dir "${CMAKE_CURRENT_BINARY_DIR}/cli-spike-cargo")
set(spike_binary "${spike_target_dir}/release/malvado-cli-spike${CMAKE_EXECUTABLE_SUFFIX}")
add_custom_target(cli-spike ALL
  COMMAND "${CMAKE_COMMAND}" -E env
    "MALVADO_SPIKE_VERSION=${MALVADO_VERSION_STRING}"
    "MALVADO_SPIKE_RUNNER_REL=${spike_runner_rel}"
    "MALVADO_SPIKE_METADATA_REL=${spike_metadata_rel}"
    "MALVADO_SPIKE_TYPES_REL=${spike_types_rel}"
    "MALVADO_SPIKE_NATIVE_PROJECTS=$<BOOL:${MALVADO_CAN_EXPORT}>"
    "${MALVADO_SPIKE_CARGO}" build --release --locked --offline
    --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/tools/cli-spike/Cargo.toml"
    --target-dir "${spike_target_dir}"
  BYPRODUCTS "${spike_binary}" VERBATIM)
add_dependencies(cli-spike malvado-run)

target_sources(malvado-run PRIVATE src/runner/check_lua.c)
target_compile_definitions(malvado-run PRIVATE MALVADO_CLI_SPIKE)
install(TARGETS malvado-run RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/malvado")
install(PROGRAMS "${spike_binary}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
