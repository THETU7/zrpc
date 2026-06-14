#include <gtest/gtest.h>

#include <filesystem>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <vector>

#include "test_heightmap_helpers.h"  // zrpc::test::MakeAffineInfo, WriteFlatHeightmap
#include "zrpc/heightmap.h"

namespace {

using zrpc::test::MakeAffineInfo;
using zrpc::test::WriteFlatHeightmap;

zrpc::HeightmapFusion MakeFusion(const std::vector<float>& heights, double max_height_error_m) {
  const auto tmp = std::filesystem::temp_directory_path();
  // View 1 is shifted 5 px in sample so the two footprints overlap.
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(tmp / "zrpc_test_h0.tif", heights[0]), .rpc = MakeAffineInfo(100.0, 200.0)},
      {.heightmap_path = WriteFlatHeightmap(tmp / "zrpc_test_h1.tif", heights[1]), .rpc = MakeAffineInfo(105.0, 200.0)},
  };
  zrpc::HeightmapFusionOptions options;
  options.max_height_error_m = max_height_error_m;
  return {options, std::move(entries)};
}

void CleanupHeightmaps() {
  const auto tmp = std::filesystem::temp_directory_path();
  std::filesystem::remove(tmp / "zrpc_test_h0.tif");
  std::filesystem::remove(tmp / "zrpc_test_h1.tif");
}

}  // namespace

// Flat ground at altitude 50 in both views: every reference pixel whose ground
// point lands inside the other view fuses, and the fused altitude is exactly 50.
TEST(HeightmapFusion, ConsistentFlatGroundFuses) {
  auto fusion = MakeFusion({50.0F, 50.0F}, 2.0);
  ASSERT_TRUE(fusion.IsValid());
  const auto points = fusion.Run();
  ASSERT_FALSE(points.empty());
  for (const auto& point : points) {
    EXPECT_NEAR(point.position.z(), 50.0, 1e-3);
    ASSERT_EQ(point.visibility.size(), 2U);
    EXPECT_EQ(point.visibility[0], 0);
    EXPECT_EQ(point.visibility[1], 1);
  }
  CleanupHeightmaps();
}

// Disagreeing altitudes (50 vs 55) exceed the 2 m tolerance, so no view agrees
// with the reference and no fused point is emitted -- the height-consistency
// gate is doing real work.
TEST(HeightmapFusion, InconsistentHeightsProduceNoPoints) {
  auto fusion = MakeFusion({50.0F, 55.0F}, 2.0);
  ASSERT_TRUE(fusion.IsValid());
  const auto points = fusion.Run();
  EXPECT_TRUE(points.empty());
  CleanupHeightmaps();
}

// Disagreement that falls inside the tolerance still fuses (sanity for the
// threshold boundary): |55 - 50| = 5 <= 5.0 m.
TEST(HeightmapFusion, ToleranceBoundaryFuses) {
  auto fusion = MakeFusion({50.0F, 55.0F}, 5.0);
  ASSERT_TRUE(fusion.IsValid());
  const auto points = fusion.Run();
  EXPECT_FALSE(points.empty());
  CleanupHeightmaps();
}

// Round-trip reprojection gate. View 1 carries a fractional sample offset
// (105.4) so a reference point projects onto a subpixel location there; rounding
// that to a pixel and back-projecting lands ~0.4 px off the seed in the
// reference view (squared ~0.16) -- a drift the height check (flat at 50 in both
// views) cannot see. The gate must keep agreement when the threshold is loose
// (2 px) and drop it when tight (0.1 px).
TEST(HeightmapFusion, RoundTripReprojGatesByThreshold) {
  const auto tmp = std::filesystem::temp_directory_path();
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(tmp / "zrpc_test_rep0.tif", 50.0F), .rpc = MakeAffineInfo(100.0, 200.0)},
      {.heightmap_path = WriteFlatHeightmap(tmp / "zrpc_test_rep1.tif", 50.0F), .rpc = MakeAffineInfo(105.4, 200.0)},
  };

  // Loose threshold: ~0.16 px^2 drift passes, the two views fuse.
  {
    zrpc::HeightmapFusionOptions options;
    options.max_height_error_m = 2.0;
    options.max_reproj_error_px = 2.0;
    zrpc::HeightmapFusion fusion(options, entries);
    ASSERT_TRUE(fusion.IsValid());
    EXPECT_FALSE(fusion.Run().empty());
  }
  // Tight threshold: the ~0.16 px^2 drift exceeds 0.1 px, view 1 never agrees,
  // and no fused point is emitted.
  {
    zrpc::HeightmapFusionOptions options;
    options.max_height_error_m = 2.0;
    options.max_reproj_error_px = 0.1;
    zrpc::HeightmapFusion fusion(options, entries);
    ASSERT_TRUE(fusion.IsValid());
    EXPECT_TRUE(fusion.Run().empty());
  }

  std::filesystem::remove(tmp / "zrpc_test_rep0.tif");
  std::filesystem::remove(tmp / "zrpc_test_rep1.tif");
}
