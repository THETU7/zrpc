#include <iostream>

#include "zrpc/version.h"

// Placeholder entry point. Real subcommands (forward/inverse RPC transforms via
// GDALRPCInfo / GDALCreateRPCTransformer / GDALRPCTransform) will be wired in
// later; for now it confirms the library and its dependencies link correctly.
int main(int argc, char** argv) {
  std::cout << "zrpc " << zrpc::Version() << " - RPC tools for satellite imagery\n";

  if (argc < 2) {
    std::cout << "Usage: " << argv[0] << " <command> [args...]\n";
    std::cout << "Commands: (to be implemented)\n";
    return 0;
  }

  return 0;
}
