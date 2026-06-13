#include <gtest/gtest.h>

#include <filesystem>
#include <nlohmann/json.hpp>

#include "zrpc/heightmap.h"
#include "zrpc/json.h"
#include "zrpc/rpc.h"

namespace {

// A fully-populated RpcInfo (every field and all 80 coefficients non-default)
// so round-trip coverage is exhaustive.
zrpc::RpcInfo MakeSampleInfo() {
  zrpc::RpcInfo info;
  info.line_off = 1234.5;
  info.samp_off = 6789.0;
  info.line_scale = 100.0;
  info.samp_scale = 200.0;
  info.lat_off = 39.9;
  info.long_off = 116.4;
  info.height_off = 50.0;
  info.lat_scale = 0.01;
  info.long_scale = 0.02;
  info.height_scale = 500.0;
  for (int i = 0; i < zrpc::kRpcCoeffCount; ++i) {
    info.line_num_coef[i] = (i * 0.1) - 1.0;
    info.line_den_coef[i] = (i * 0.2) + 0.5;
    info.samp_num_coef[i] = (i * -0.3) + 2.0;
    info.samp_den_coef[i] = (i * 0.4) - 3.0;
  }
  info.min_long = 116.0;
  info.min_lat = 39.0;
  info.max_long = 117.0;
  info.max_lat = 40.0;
  info.err_bias = 1.25;
  info.err_rand = 0.75;
  return info;
}

void ExpectRpcEqual(const zrpc::RpcInfo& a, const zrpc::RpcInfo& b) {
  EXPECT_DOUBLE_EQ(a.line_off, b.line_off);
  EXPECT_DOUBLE_EQ(a.samp_off, b.samp_off);
  EXPECT_DOUBLE_EQ(a.line_scale, b.line_scale);
  EXPECT_DOUBLE_EQ(a.samp_scale, b.samp_scale);
  EXPECT_DOUBLE_EQ(a.lat_off, b.lat_off);
  EXPECT_DOUBLE_EQ(a.long_off, b.long_off);
  EXPECT_DOUBLE_EQ(a.height_off, b.height_off);
  EXPECT_DOUBLE_EQ(a.lat_scale, b.lat_scale);
  EXPECT_DOUBLE_EQ(a.long_scale, b.long_scale);
  EXPECT_DOUBLE_EQ(a.height_scale, b.height_scale);
  EXPECT_DOUBLE_EQ(a.min_long, b.min_long);
  EXPECT_DOUBLE_EQ(a.min_lat, b.min_lat);
  EXPECT_DOUBLE_EQ(a.max_long, b.max_long);
  EXPECT_DOUBLE_EQ(a.max_lat, b.max_lat);
  EXPECT_DOUBLE_EQ(a.err_bias, b.err_bias);
  EXPECT_DOUBLE_EQ(a.err_rand, b.err_rand);
  for (int i = 0; i < zrpc::kRpcCoeffCount; ++i) {
    EXPECT_DOUBLE_EQ(a.line_num_coef[i], b.line_num_coef[i]) << "line_num[" << i << "]";
    EXPECT_DOUBLE_EQ(a.line_den_coef[i], b.line_den_coef[i]) << "line_den[" << i << "]";
    EXPECT_DOUBLE_EQ(a.samp_num_coef[i], b.samp_num_coef[i]) << "samp_num[" << i << "]";
    EXPECT_DOUBLE_EQ(a.samp_den_coef[i], b.samp_den_coef[i]) << "samp_den[" << i << "]";
  }
}

}  // namespace

TEST(RpcInfoJson, RoundTripsThroughNlohmann) {
  const zrpc::RpcInfo original = MakeSampleInfo();

  nlohmann::json j = original;  // to_json via ADL
  const std::string text = j.dump();
  ASSERT_FALSE(text.empty());

  const nlohmann::json parsed = nlohmann::json::parse(text);
  zrpc::RpcInfo restored{};
  restored = parsed.get<zrpc::RpcInfo>();  // from_json via ADL
  ExpectRpcEqual(original, restored);
}

TEST(RpcInfoJson, CoefficientsSerializeAsArrays) {
  const zrpc::RpcInfo info = MakeSampleInfo();
  const nlohmann::json j = info;
  ASSERT_TRUE(j.contains("line_num_coef"));
  ASSERT_TRUE(j["line_num_coef"].is_array());
  EXPECT_EQ(j["line_num_coef"].size(), zrpc::kRpcCoeffCount);
  EXPECT_EQ(j["samp_den_coef"].size(), zrpc::kRpcCoeffCount);
}

TEST(HeightmapEntryJson, RoundTrips) {
  zrpc::HeightmapEntry entry;
  entry.heightmap_path = "/data/heights/foo.tif";
  entry.rpc = MakeSampleInfo();

  const nlohmann::json j = entry;
  EXPECT_EQ(j["path"], "/data/heights/foo.tif");
  EXPECT_TRUE(j.contains("rpc"));

  const zrpc::HeightmapEntry restored = j.get<zrpc::HeightmapEntry>();
  EXPECT_EQ(restored.heightmap_path, "/data/heights/foo.tif");
  ExpectRpcEqual(restored.rpc, entry.rpc);
}

TEST(HeightmapList, WriteReadRoundTrips) {
  const std::filesystem::path path = std::filesystem::temp_directory_path() / "zrpc_test_heightmap_list.json";

  std::vector<zrpc::HeightmapEntry> entries;
  for (int i = 0; i < 3; ++i) {
    zrpc::HeightmapEntry entry;
    entry.heightmap_path = std::filesystem::path("/data") / ("h" + std::to_string(i) + ".tif");
    entry.rpc = MakeSampleInfo();
    entry.rpc.height_off = static_cast<double>(i) * 10.0;
    entries.push_back(entry);
  }

  zrpc::WriteHeightmapList(path, entries);
  const std::vector<zrpc::HeightmapEntry> loaded = zrpc::ReadHeightmapList(path);

  ASSERT_EQ(loaded.size(), entries.size());
  for (size_t i = 0; i < entries.size(); ++i) {
    EXPECT_EQ(loaded[i].heightmap_path, entries[i].heightmap_path);
    ExpectRpcEqual(loaded[i].rpc, entries[i].rpc);
  }

  std::filesystem::remove(path);
}
