# Compiler warning flags shared by GCC and Clang.
#
# Applied per-target via zrpc_set_project_warnings(<target>). The base set is the
# "main" -Wall family requested for the project; -Werror is opt-in so that
# third-party headers never break a default build.
function(zrpc_set_project_warnings target_name)
  set(GCC_CLANG_WARNINGS
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Wcast-align
    -Wunused
    -Woverloaded-virtual
    -Wformat=2
  )

  if(ZRPC_WARNINGS_AS_ERRORS)
    list(APPEND GCC_CLANG_WARNINGS -Werror)
  endif()

  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(${target_name} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${target_name} PRIVATE ${GCC_CLANG_WARNINGS})
  endif()
endfunction()
