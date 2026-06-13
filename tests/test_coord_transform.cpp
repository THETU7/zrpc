#include <gtest/gtest.h>

#include <array>

#include "zrpc/coord_transform.h"

using zrpc::KnownCrs;
using zrpc::MakeCoordTransform;

TEST(CoordTransform, IdentityIsNoOp) {
  auto ct = MakeCoordTransform(KnownCrs::kWgs84LonLat, KnownCrs::kWgs84LonLat);
  ASSERT_TRUE(ct.IsValid());
  double x = 116.4;
  double y = 39.9;
  ASSERT_TRUE(ct.Transform(x, y));
  EXPECT_NEAR(x, 116.4, 1e-9);
  EXPECT_NEAR(y, 39.9, 1e-9);
}

TEST(CoordTransform, Wgs84ToWebMercatorKnownPoints) {
  auto ct = MakeCoordTransform(KnownCrs::kWgs84LonLat, KnownCrs::kWebMercator);
  ASSERT_TRUE(ct.IsValid());
  {
    double x = 0.0;
    double y = 0.0;
    ASSERT_TRUE(ct.Transform(x, y));
    EXPECT_NEAR(x, 0.0, 1e-3);
    EXPECT_NEAR(y, 0.0, 1e-3);
  }
  {
    // 90 deg E in Web Mercator = R * pi/2 with R = 6378137 -> ~10018754.17 m.
    double x = 90.0;
    double y = 0.0;
    ASSERT_TRUE(ct.Transform(x, y));
    EXPECT_NEAR(x, 1.001875417e7, 1.0);
    EXPECT_NEAR(y, 0.0, 1e-3);
  }
}

TEST(CoordTransform, ThreeDimensionalTransform) {
  auto ct = MakeCoordTransform(KnownCrs::kWgs84LonLat, KnownCrs::kWebMercator);
  ASSERT_TRUE(ct.IsValid());
  double x = 116.0;
  double y = 39.0;
  double z = 100.0;
  EXPECT_TRUE(ct.Transform(x, y, z));
}

TEST(CoordTransform, InvalidSourceIsInvalid) {
  auto ct = MakeCoordTransform(zrpc::Epsg{9999999}, zrpc::Epsg{4326});
  EXPECT_FALSE(ct.IsValid());
  double x = 1.0;
  double y = 2.0;
  EXPECT_FALSE(ct.Transform(x, y));
}

TEST(CoordTransform, BatchTransformAllSucceed) {
  auto ct = MakeCoordTransform(KnownCrs::kWgs84LonLat, KnownCrs::kWebMercator);
  ASSERT_TRUE(ct.IsValid());
  std::array<double, 3> xs{0.0, 90.0, -90.0};
  std::array<double, 3> ys{0.0, 0.0, 0.0};
  std::array<double, 3> zs{0.0, 0.0, 0.0};
  std::array<int, 3> ok{0, 0, 0};
  EXPECT_TRUE(ct.Transform(3, xs.data(), ys.data(), zs.data(), ok.data()));
  EXPECT_EQ(ok[0], 1);
  EXPECT_EQ(ok[1], 1);
  EXPECT_EQ(ok[2], 1);
}

TEST(CoordTransform, WktFactoryMatchesEnumFactory) {
  auto a = MakeCoordTransform(KnownCrs::kWgs84LonLat, KnownCrs::kWebMercator);
  auto b = MakeCoordTransform(std::string_view{"EPSG:4326"}, std::string_view{"EPSG:3857"});
  ASSERT_TRUE(a.IsValid());
  ASSERT_TRUE(b.IsValid());
  double ax = 116.0;
  double ay = 39.0;
  double bx = 116.0;
  double by = 39.0;
  ASSERT_TRUE(a.Transform(ax, ay));
  ASSERT_TRUE(b.Transform(bx, by));
  EXPECT_NEAR(ax, bx, 1e-6);
  EXPECT_NEAR(ay, by, 1e-6);
}
