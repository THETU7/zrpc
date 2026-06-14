#include <gtest/gtest.h>

#include "zrpc/rpc.h"

using zrpc::GroundPoint;
using zrpc::ImagePoint;
using zrpc::RpcInfo;
using zrpc::RpcTransformer;

namespace {

// A degenerate RPC that is exactly affine, so the forward map is closed-form:
//   col = (1 + lon) * samp_scale + samp_off
//   row = (1 + lat) * line_scale + line_off
// col != row by construction, which rules out swapped-coord false passes.
//
// GDAL evaluates RPC in pixel-center convention (pixels addressed at +0.5), so
// the forward map yields col/row offset by +0.5 and the inverse subtracts it.
// The +0.5 cancels in any ground->image->ground round trip.
RpcInfo MakeAffineInfo() {
  RpcInfo info;
  info.line_off = 200.0;
  info.samp_off = 100.0;
  info.line_scale = 1.0;
  info.samp_scale = 1.0;
  info.lat_off = 0.0;
  info.long_off = 0.0;
  info.height_off = 0.0;
  info.lat_scale = 1.0;
  info.long_scale = 1.0;
  info.height_scale = 1.0;
  info.line_num_coef[0] = 1.0;  // constant term
  info.line_num_coef[2] = 1.0;  // P (lat) term  -> line_num = 1 + lat
  info.line_den_coef[0] = 1.0;
  info.samp_num_coef[0] = 1.0;  // constant term
  info.samp_num_coef[1] = 1.0;  // L (lon) term  -> samp_num = 1 + lon
  info.samp_den_coef[0] = 1.0;
  return info;
}

}  // namespace

// Direction lock: ground (lon=5, lat=7) -> col = 1 + 5 + 100 + 0.5 = 106.5,
// row = 1 + 7 + 200 + 0.5 = 208.5 (the 0.5 is GDAL's pixel-center convention).
// If this fails, the bDstToSrc wiring in rpc.cpp is backwards.
TEST(RpcTransformer, GroundToImageDirection) {
  RpcTransformer t(MakeAffineInfo());
  ASSERT_TRUE(t.IsValid());
  ImagePoint img = ImagePoint::Zero();
  ASSERT_TRUE(t.GroundToImage(GroundPoint(5.0, 7.0, 0.0), img));
  EXPECT_NEAR(img.x(), 106.5, 1e-6);
  EXPECT_NEAR(img.y(), 208.5, 1e-6);
}

TEST(RpcTransformer, ImageToGroundRoundTrips) {
  RpcTransformer t(MakeAffineInfo());
  ASSERT_TRUE(t.IsValid());
  GroundPoint g = GroundPoint::Zero();
  ASSERT_TRUE(t.ImageToGround(ImagePoint(106.5, 208.5), 0.0, g));
  EXPECT_NEAR(g.x(), 5.0, 1e-6);
  EXPECT_NEAR(g.y(), 7.0, 1e-6);
}

TEST(RpcTransformer, RoundTripAtRealisticPoint) {
  RpcTransformer t(MakeAffineInfo());
  ASSERT_TRUE(t.IsValid());
  const GroundPoint src(116.4, 39.9, 50.0);
  ImagePoint img = ImagePoint::Zero();
  ASSERT_TRUE(t.GroundToImage(src, img));
  GroundPoint dst = GroundPoint::Zero();
  ASSERT_TRUE(t.ImageToGround(img, 50.0, dst));
  EXPECT_NEAR(dst.x(), src.x(), 1e-6);
  EXPECT_NEAR(dst.y(), src.y(), 1e-6);
}

TEST(RpcTransformer, MoveSemantics) {
  RpcTransformer a(MakeAffineInfo());
  ASSERT_TRUE(a.IsValid());
  RpcTransformer b(std::move(a));
  EXPECT_FALSE(
      a.IsValid());  // NOLINT(bugprone-use-after-move,clang-analyzer-cplusplus.Move) moved-from is invalid by contract
  ASSERT_TRUE(b.IsValid());
  GroundPoint g = GroundPoint::Zero();
  ASSERT_TRUE(b.ImageToGround(ImagePoint(106.5, 208.5), 0.0, g));
  EXPECT_NEAR(g.x(), 5.0, 1e-6);
}
