#include "zrpc/version.h"

// Fallback when the translation unit is compiled outside the CMake build
// (e.g. by an IDE language server); the CMake target sets the real value.
#ifndef ZRPC_VERSION
#define ZRPC_VERSION "0.0.0"
#endif

namespace zrpc {

const char* Version() { return ZRPC_VERSION; }

}  // namespace zrpc
