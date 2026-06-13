# Address and undefined-behavior sanitizer support.
# Enabled when ZRPC_ENABLE_SANITIZERS is on (see the `sanitize` CMake preset).
function(zrpc_enable_sanitizers target_name)
  if(NOT ZRPC_ENABLE_SANITIZERS)
    return()
  endif()

  message(STATUS "zrpc: sanitizers enabled (Address, UndefinedBehavior) for ${target_name}")
  target_compile_options(${target_name} PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer -g)
  target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
endfunction()
