#include <gtest/gtest.h>

#include <cstring>

#include "zrpc/version.h"

TEST(Version, IsPopulated) {
  const char* version = zrpc::Version();
  ASSERT_NE(version, nullptr);
  EXPECT_GT(std::strlen(version), 0);
}

TEST(Version, MatchesCMakeProjectVersion) { EXPECT_STREQ(zrpc::Version(), ZRPC_VERSION); }
