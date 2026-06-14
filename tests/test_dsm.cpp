#include <gtest/gtest.h>

#include <filesystem>
#include <limits>
#include <vector>

#include "test_heightmap_helpers.h"  // zrpc::test::MakeAffineInfo, Write{Flat,}Heightmap
#include "zrpc/dsm.h"

namespace {

using zrpc::test::MakeAffineInfo;
using zrpc::test::WriteFlatHeightmap;
using zrpc::test::WriteHeightmap;

// Grid (EPSG:4326 identity, unit pixels) whose 12x12 cells receive a bijection
// of a 12x12 affine heightmap with MakeAffineInfo(0, 0): pixel (col, row) ->
// cell (col, 11 - row). Valid lon/lat keeps the 4326->4326 transform happy.
zrpc::OutputGrid IdentityGrid() {
  return {.crs = "EPSG:4326", .min_x = -2.0, .max_x = 10.0, .min_y = -2.0, .max_y = 10.0,
          .pixel_size_x = 1.0, .pixel_size_y = 1.0};
}

// (HalfWidthGrid removed: a grid narrower than the footprint still gets fully
// covered, so it cannot demonstrate pixel dropping via empty cells.)

// 12x12 flat heightmap with a single pixel overridden. Pixel (col,row) is at
// row-major index row*12 + col.
std::vector<float> FlatWithOverride(float base, int override_idx, float override_val) {
  std::vector<float> v(static_cast<std::size_t>(12 * 12), base);
  v[static_cast<std::size_t>(override_idx)] = override_val;
  return v;
}

// Count output cells with the given contributor count.
int CellsWithCount(const zrpc::DsmGrid& dsm, int want) {
  int n = 0;
  for (std::uint8_t c : dsm.count) {
    if (c == want) {
      ++n;
    }
  }
  return n;
}

// Min/max fused height over cells with at least one contributor.
void FusedRange(const zrpc::DsmGrid& dsm, double& out_min, double& out_max) {
  out_min = std::numeric_limits<double>::infinity();
  out_max = -std::numeric_limits<double>::infinity();
  for (std::size_t i = 0; i < dsm.height.size(); ++i) {
    if (dsm.count[i] == 0) {
      continue;
    }
    const double h = dsm.height[i];
    if (h < out_min) {
      out_min = h;
    }
    if (h > out_max) {
      out_max = h;
    }
  }
}

// temp_directory_path() may throw; return it from a function so the test TU has
// no throwing namespace-scope initializer (bugprone-exception-escape).
std::filesystem::path TmpDir() { return std::filesystem::temp_directory_path(); }

}  // namespace

// Two identical flat-50 sources: every cell fuses to 50 with two contributors.
TEST(DsmFusion, FlatIdenticalSourcesFuseExactly) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_flat0.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_flat1.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  zrpc::DsmFusion fusion(IdentityGrid(), {}, entries);
  ASSERT_TRUE(fusion.IsValid());
  const auto dsm = fusion.Run();
  ASSERT_EQ(dsm.rows, 12);
  ASSERT_EQ(dsm.cols, 12);
  EXPECT_EQ(CellsWithCount(dsm, 2), 144);  // bijection fills the whole grid
  double lo = 0.0;
  double hi = 0.0;
  FusedRange(dsm, lo, hi);
  EXPECT_NEAR(lo, 50.0, 1e-3);
  EXPECT_NEAR(hi, 50.0, 1e-3);
  std::filesystem::remove(TmpDir() / "zrpc_dsm_flat0.tif");
  std::filesystem::remove(TmpDir() / "zrpc_dsm_flat1.tif");
}

// A +10 m vertical offset on source 1 is recovered as dz and cancelled, so the
// fused height tracks the reference (50 with ref 0).
TEST(DsmFusion, VerticalBiasCorrectedToReference0) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_v00.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_v01.tif", 60.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  zrpc::DsmFusionOptions opts;
  opts.reference_index = 0;
  zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
  ASSERT_TRUE(fusion.IsValid());
  const auto dsm = fusion.Run();
  EXPECT_EQ(CellsWithCount(dsm, 2), 144);
  double lo = 0.0;
  double hi = 0.0;
  FusedRange(dsm, lo, hi);
  EXPECT_NEAR(lo, 50.0, 1e-3);  // not 55: the bias was removed
  EXPECT_NEAR(hi, 50.0, 1e-3);
  std::filesystem::remove(TmpDir() / "zrpc_dsm_v00.tif");
  std::filesystem::remove(TmpDir() / "zrpc_dsm_v01.tif");
}

// Symmetric case: with reference 1, both sources align to 60.
TEST(DsmFusion, VerticalBiasCorrectedToReference1) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_v10.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_v11.tif", 60.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  zrpc::DsmFusionOptions opts;
  opts.reference_index = 1;
  zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
  ASSERT_TRUE(fusion.IsValid());
  const auto dsm = fusion.Run();
  double lo = 0.0;
  double hi = 0.0;
  FusedRange(dsm, lo, hi);
  EXPECT_NEAR(lo, 60.0, 1e-3);
  EXPECT_NEAR(hi, 60.0, 1e-3);
  std::filesystem::remove(TmpDir() / "zrpc_dsm_v10.tif");
  std::filesystem::remove(TmpDir() / "zrpc_dsm_v11.tif");
}

// A footprint shifted half-off the grid (samp_off 6) drops half the source
// pixels (those projecting left of min_x) and leaves half the grid empty.
TEST(DsmFusion, OutOfExtentPixelsDropped) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_shift.tif", 50.0F),
       .rpc = MakeAffineInfo(6.0, 0.0)},
  };
  zrpc::DsmFusion fusion(IdentityGrid(), {}, entries);
  ASSERT_TRUE(fusion.IsValid());
  const auto dsm = fusion.Run();
  ASSERT_EQ(dsm.rows * dsm.cols, 12 * 12);
  EXPECT_EQ(CellsWithCount(dsm, 1), 72);  // in-extent half of the footprint
  EXPECT_EQ(CellsWithCount(dsm, 0), 72);  // the other half of the grid, uncovered
  std::filesystem::remove(TmpDir() / "zrpc_dsm_shift.tif");
}

// min_contributors gates emission: a single source never reaches 2 contributors,
// so the grid is all no-data; lowering the threshold fills it.
TEST(DsmFusion, MinContributorsGating) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_gate.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  {
    zrpc::DsmFusionOptions opts;
    opts.min_contributors = 2;
    zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
    ASSERT_TRUE(fusion.IsValid());
    const auto dsm = fusion.Run();
    EXPECT_EQ(CellsWithCount(dsm, 0), 144);  // nothing emitted
    EXPECT_EQ(CellsWithCount(dsm, 1), 0);
  }
  {
    zrpc::DsmFusionOptions opts;  // min_contributors defaults to 1
    zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
    ASSERT_TRUE(fusion.IsValid());
    const auto dsm = fusion.Run();
    EXPECT_EQ(CellsWithCount(dsm, 1), 144);
  }
  std::filesystem::remove(TmpDir() / "zrpc_dsm_gate.tif");
}

// A bogus CRS yields an invalid transform -> IsValid() false, Run() empty.
TEST(DsmFusion, InvalidOutputCrsIsInvalid) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_badcrs.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  zrpc::OutputGrid grid = IdentityGrid();
  grid.crs = "not-a-real-crs";
  zrpc::DsmFusion fusion(grid, {}, entries);
  EXPECT_FALSE(fusion.IsValid());
  EXPECT_EQ(fusion.Run().rows, 0);
  std::filesystem::remove(TmpDir() / "zrpc_dsm_badcrs.tif");
}

// A non-positive extent/pixel size yields IsValid() false.
TEST(DsmFusion, InvalidGridExtentIsInvalid) {
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_badext.tif", 50.0F),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  zrpc::OutputGrid grid = IdentityGrid();
  grid.max_x = grid.min_x;  // zero width
  zrpc::DsmFusion fusion(grid, {}, entries);
  EXPECT_FALSE(fusion.IsValid());
  EXPECT_EQ(fusion.Run().rows, 0);
  std::filesystem::remove(TmpDir() / "zrpc_dsm_badext.tif");
}

// Inverse-variance weighting: the high-error source's disagreement (one cell at
// 55 vs 50) barely moves the fuse (~50.02), whereas equal weights give 52.5.
TEST(DsmFusion, WeightingFavorsLowErrorSource) {
  auto rpc0 = MakeAffineInfo(0.0, 0.0);
  rpc0.err_bias = 0.1;  // reliable -> large weight
  auto rpc1 = MakeAffineInfo(0.0, 0.0);
  rpc1.err_bias = 5.0;  // unreliable -> tiny weight
  // Source 1 disagrees with source 0 only at pixel (0,0), height 55 vs 50.
  const auto perturbed = FlatWithOverride(50.0F, 0, 55.0F);
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_w0.tif", 50.0F), .rpc = rpc0},
      {.heightmap_path = WriteHeightmap(TmpDir() / "zrpc_dsm_w1.tif", 12, 12, perturbed), .rpc = rpc1},
  };
  // Weighted: the 55 is nearly ignored, so no cell rises far above 50.
  {
    zrpc::DsmFusionOptions opts;
    opts.reference_index = 0;
    opts.outlier_mad_threshold = 0.0;  // isolate weighting from the gate
    zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
    ASSERT_TRUE(fusion.IsValid());
    const auto dsm = fusion.Run();
    double lo = 0.0;
    double hi = 0.0;
    FusedRange(dsm, lo, hi);
    EXPECT_LT(hi, 51.0);  // ~50.02, well under the equal-weight 52.5
  }
  // Control (both unreliable -> equal weight): the 55 pulls the cell to 52.5.
  {
    auto r0 = MakeAffineInfo(0.0, 0.0);
    auto r1 = MakeAffineInfo(0.0, 0.0);
    std::vector<zrpc::HeightmapEntry> equal = {
        {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_wc0.tif", 50.0F), .rpc = r0},
        {.heightmap_path = WriteHeightmap(TmpDir() / "zrpc_dsm_wc1.tif", 12, 12, perturbed), .rpc = r1},
    };
    zrpc::DsmFusionOptions opts;
    opts.reference_index = 0;
    opts.outlier_mad_threshold = 0.0;
    zrpc::DsmFusion fusion(IdentityGrid(), opts, equal);
    const auto dsm = fusion.Run();
    double lo = 0.0;
    double hi = 0.0;
    FusedRange(dsm, lo, hi);
    EXPECT_GT(hi, 52.0);  // ~52.5
    std::filesystem::remove(TmpDir() / "zrpc_dsm_wc0.tif");
    std::filesystem::remove(TmpDir() / "zrpc_dsm_wc1.tif");
  }
  std::filesystem::remove(TmpDir() / "zrpc_dsm_w0.tif");
  std::filesystem::remove(TmpDir() / "zrpc_dsm_w1.tif");
}

// MAD outlier gate: with three sources {48, 50, 200} in one cell, the 200 is an
// outlier (|200-50| >> 3*MAD) and is rejected -> fuse ~49. With the gate off,
// the 200 dominates -> fuse ~99.
TEST(DsmFusion, MadOutlierGateRejects) {
  const auto v0 = FlatWithOverride(50.0F, 0, 48.0F);   // perturbed cell = 48
  const auto v2 = FlatWithOverride(50.0F, 0, 200.0F);  // perturbed cell = 200 (outlier)
  std::vector<zrpc::HeightmapEntry> entries = {
      {.heightmap_path = WriteHeightmap(TmpDir() / "zrpc_dsm_m0.tif", 12, 12, v0),
       .rpc = MakeAffineInfo(0.0, 0.0)},
      {.heightmap_path = WriteFlatHeightmap(TmpDir() / "zrpc_dsm_m1.tif", 50.0F),  // flat 50
       .rpc = MakeAffineInfo(0.0, 0.0)},
      {.heightmap_path = WriteHeightmap(TmpDir() / "zrpc_dsm_m2.tif", 12, 12, v2),
       .rpc = MakeAffineInfo(0.0, 0.0)},
  };
  // Gate on: 200 rejected, perturbed cell ~ mean(48, 50) = 49; other cells 50.
  {
    zrpc::DsmFusionOptions opts;
    opts.reference_index = 0;
    opts.outlier_mad_threshold = 3.0;
    zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
    ASSERT_TRUE(fusion.IsValid());
    const auto dsm = fusion.Run();
    double lo = 0.0;
    double hi = 0.0;
    FusedRange(dsm, lo, hi);
    EXPECT_LT(hi, 55.0);  // outlier suppressed (otherwise ~99)
    EXPECT_GT(lo, 47.5);  // the 48/50 cell stays near 49
  }
  // Gate off: 200 kept, perturbed cell ~ (48+50+200)/3 ~ 99.
  {
    zrpc::DsmFusionOptions opts;
    opts.reference_index = 0;
    opts.outlier_mad_threshold = 0.0;
    zrpc::DsmFusion fusion(IdentityGrid(), opts, entries);
    const auto dsm = fusion.Run();
    double lo = 0.0;
    double hi = 0.0;
    FusedRange(dsm, lo, hi);
    EXPECT_GT(hi, 90.0);  // outlier dominates
  }
  std::filesystem::remove(TmpDir() / "zrpc_dsm_m0.tif");
  std::filesystem::remove(TmpDir() / "zrpc_dsm_m1.tif");
  std::filesystem::remove(TmpDir() / "zrpc_dsm_m2.tif");
}
