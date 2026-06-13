# clang-tidy integration.
#
# `zrpc_setup_clang_tidy()` sets CMAKE_CXX_CLANG_TIDY when the opt-in
# ZRPC_ENABLE_CLANG_TIDY is on, so every compiled translation unit is checked.
# Call it BEFORE defining targets.
#
# `zrpc_add_tidy_target(<target>)` registers a standalone `tidy` target that runs
# clang-tidy over the target's sources using the generated compile database, so
# `cmake --build build/<preset> --target tidy` works from any preset.
function(zrpc_setup_clang_tidy)
  find_program(ZRPC_CLANG_TIDY_EXE NAMES clang-tidy)
  if(NOT ZRPC_CLANG_TIDY_EXE)
    message(STATUS "zrpc: clang-tidy not found; static analyzer integration disabled")
    return()
  endif()

  if(NOT ZRPC_ENABLE_CLANG_TIDY)
    return()
  endif()

  message(STATUS "zrpc: clang-tidy runs on every compile (${ZRPC_CLANG_TIDY_EXE})")
  # -Wno-unknown-warning-option keeps clang-tidy from choking on GCC-only flags
  # that CMake forwards via the compile command.
  set(CMAKE_CXX_CLANG_TIDY
    "${ZRPC_CLANG_TIDY_EXE};--extra-arg=-Wno-unknown-warning-option"
    CACHE STRING "clang-tidy invocation" FORCE)
endfunction()

function(zrpc_add_tidy_target target_name)
  find_program(ZRPC_CLANG_TIDY_EXE NAMES clang-tidy)
  if(NOT ZRPC_CLANG_TIDY_EXE)
    return()
  endif()

  get_target_property(_sources ${target_name} SOURCES)
  if(NOT _sources)
    return()
  endif()

  add_custom_target(tidy
    COMMAND ${ZRPC_CLANG_TIDY_EXE} -p ${CMAKE_BINARY_DIR} ${_sources}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Running clang-tidy on '${target_name}' sources"
    VERBATIM
  )
endfunction()
