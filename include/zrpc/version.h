#pragma once

namespace zrpc {

// Returns the zrpc library version string ("major.minor.patch"). The value is
// injected from the CMake project() VERSION via the ZRPC_VERSION definition.
const char* Version();

}  // namespace zrpc
